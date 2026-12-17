#include "scheduler/RollingScheduler.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <utility>

#include "algorithm/NPSA.h"
#include "initializer/GAInitializer.h"
#include "initializer/GreedyInitializer.h"
#include "initializer/RandomInitializer.h"
#include "model/OrderManager.h"

namespace npsa {
namespace {

constexpr double kEpsilon = 1e-9;

OrderStatus statusAt(const OrderTiming& timing, const double time) {
    if (timing.productionLine == -1) {
        return OrderStatus::Pending;
    }
    if (timing.completionTime <= time + kEpsilon) {
        return OrderStatus::Completed;
    }
    // 08:00 先重排，再执行该时刻的开工事件。
    return timing.startTime < time - kEpsilon ? OrderStatus::Processing : OrderStatus::Scheduled;
}

// 求解一次 08:00 的生产计划。输入仅含本轮可调度订单，已锁定任务的占用通过 state 传入。
NPSAResult solveDay(
    const Config& config, const SchedulingState& state, const std::vector<Order>& orders,
    const Strategy strategy, const std::uint32_t seed, DailyPlan& day, bool traceGa) {
    using Clock = std::chrono::steady_clock;
    using Milliseconds = std::chrono::duration<double, std::milli>;
    const ScheduleEvaluator evaluator(config, state);
    const auto start = Clock::now();
    Schedule initial;
    if (strategy == Strategy::Greedy || strategy == Strategy::GreedyNpsa) {
        initial = GreedyInitializer(evaluator).generate(orders);
    } else if (strategy == Strategy::RandomNpsa) {
        initial = generateRandomSchedule(orders.size(), seed);
    } else {
        initial = GAInitializer(config, evaluator).generate(orders, seed, traceGa ? &day.gaHistory : nullptr);
    }
    day.initializationMs = Milliseconds(Clock::now() - start).count();
    // 纯贪心和纯 GA 在此返回。其余策略把刚得到的排程交给 N-PSA 继续优化。
    if (strategy == Strategy::Greedy || strategy == Strategy::Ga) {
        NPSAResult result;
        result.evaluation = evaluator.evaluate(initial, orders);
        result.convergence.push_back(result.evaluation.profit);
        result.schedule = std::move(initial);
        return result;
    }
    const auto searchStart = Clock::now();
    auto result = NPSA(evaluator, config.npsaMaxIterations).optimize(initial, orders);
    day.npsaMs = Milliseconds(Clock::now() - searchStart).count();
    day.neighborEvaluations = result.neighborEvaluations;
    day.stages = result.stages;
    return result;
}

}  // namespace

RollingResult RollingScheduler::run(
    std::vector<Order> events, const Strategy strategy, const std::uint32_t seed,
    const PlanPolicy policy, const bool traceGa) const {
    if (!std::isfinite(config_.hoursPerDay) || config_.hoursPerDay <= 0.0) {
        throw std::invalid_argument("Planning day must be positive");
    }
    for (const auto& event : events) {
        if (!std::isfinite(event.arrivalTime) || !std::isfinite(event.dueTime)
            || !std::isfinite(event.processingTime) || event.processingTime <= 0.0) {
            throw std::invalid_argument("Invalid arrival, deadline or processing time");
        }
    }
    std::ranges::stable_sort(events, {}, &Order::arrivalTime);
    RollingResult result;
    OrderManager pool;
    std::vector<OrderTiming> timings;
    std::size_t next = 0;
    bool unfinished = false;
    // 仿真时钟每轮前进一个计划日。即使新单已全部到达，也要继续推进到最后一单完工。
    for (double time = 0; next < events.size() || unfinished; time += config_.hoursPerDay) {
        // 仿真按日归集到达事件，求解器只能看到已入池订单。
        while (next < events.size() && events[next].arrivalTime <= time) {
            pool.addOrder(events[next++], config_.hoursPerDay);
            timings.emplace_back();
        }
        DailyPlan day;
        day.time = time;
        SchedulingState state;
        state.currentTime = time;
        // local 只装本轮要优化的订单。例：订单池下标 2、5 对应本轮编号 0、1，poolIndices 保存 [2, 5]。
        std::vector<Order> local;
        std::vector<std::size_t> poolIndices;
        unfinished = false;
        for (std::size_t i = 0; i < timings.size(); ++i) {
            const auto& timing = timings[i];
            const auto& order = pool.orders()[i];
            const auto status = statusAt(timing, time);
            day.before.push_back(status);
            if (status != OrderStatus::Completed) {
                unfinished = true;
            }
            // 两种策略都接收新单。滚动调度还会把已排队但未开工的旧单交回求解器。
            if (status == OrderStatus::Pending ||
                (policy == PlanPolicy::Rolling && status == OrderStatus::Scheduled)) {
                poolIndices.push_back(i);
                local.push_back(order);
                local.back().id = static_cast<int>(local.size() - 1);
                continue;
            }
            // 固定计划逐单保留本轮起仍需加工的区间，避免把两单之间的空闲时间算进工资。
            if (policy == PlanPolicy::Fixed && status != OrderStatus::Completed) {
                state.committed.push_back({timing.productionLine, std::max(time, timing.startTime),
                                           timing.completionTime});
            }
            // 滚动重排继承最近的已开工任务，固定计划继承整条已发布队列的末项。
            auto& line = state.lines[timing.productionLine];
            if (timing.completionTime > line.availableTime) {
                line.availableTime = timing.completionTime;
                line.previousProduct = order.productType;
                line.processingOrderId = status == OrderStatus::Processing ? order.id : -1;
            }
        }
        if (!local.empty()) {
            auto optimized = solveDay(config_, state, local, strategy, seed, day, traceGa);
            day.convergence = std::move(optimized.convergence);
            // 按映射把本轮开工、完工时间写回原订单。没参与本次求解的在制单和已完成订单保持原记录。
            for (std::size_t i = 0; i < local.size(); ++i) {
                timings[poolIndices[i]] = optimized.evaluation.orderTimings[i];
            }
        }
        day.timings = timings;
        result.days.push_back(std::move(day));
    }
    result.orders = pool.orders();
    // 同一笔订单可能出现在多天的预测中。只用最终执行记录结算一次，不能累加各轮预测利润。
    result.actual = ScheduleEvaluator(config_).settle(result.orders, timings);
    return result;
}

}  // namespace npsa
