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

// 比较开工与完工边界时允许的小时数误差。
constexpr double kEpsilon = 1e-9;

// 按上一版执行记录区分未分线的新单和已排队的旧单，供 run 决定哪些订单可以重排。
OrderStatus statusAt(const OrderTiming& timing, const double time) {
    if (timing.productionLine == -1) {
        return OrderStatus::Pending;
    }
    if (timing.completionTime <= time + kEpsilon) {
        return OrderStatus::Completed;
    }
    // 08:00 先确认完工，再重排，最后开工。因此恰在这一刻开工的旧单仍为 Scheduled。
    return timing.startTime < time - kEpsilon ? OrderStatus::Processing : OrderStatus::Scheduled;
}

// 求解一次 08:00 的生产计划。输入仅含本轮可调度订单，已锁定任务的占用通过 state 传入。
NPSAResult solveDay(
    const Config& config, const SchedulingState& state, const std::vector<Order>& orders,
    const Strategy strategy, const std::uint32_t seed, DailyPlan& day, bool traceGa) {
    using Clock = std::chrono::steady_clock;
    using Milliseconds = std::chrono::duration<double, std::milli>;
    // 1. 固定本轮现场。初始化和局部搜索都从同一批已锁定的任务之后排产。
    const ScheduleEvaluator evaluator(config, state);
    const auto start = Clock::now();
    Schedule initial;
    // 2. 按策略选择初始排程。GA 每轮重新建群，只有开启追踪才写入逐代适应度。
    if (strategy == Strategy::Greedy || strategy == Strategy::GreedyNpsa) {
        initial = GreedyInitializer(evaluator).generate(orders);
    } else if (strategy == Strategy::RandomNpsa) {
        initial = generateRandomSchedule(orders.size(), seed);
    } else {
        initial = GAInitializer(config, evaluator).generate(orders, seed, traceGa ? &day.gaHistory : nullptr);
    }
    day.initializationMs = Milliseconds(Clock::now() - start).count();
    // 3. 纯贪心和纯 GA 直接评价初始队列，收敛记录只有一个利润值。
    if (strategy == Strategy::Greedy || strategy == Strategy::Ga) {
        NPSAResult result;
        result.evaluation = evaluator.evaluate(initial, orders);
        result.convergence.push_back(result.evaluation.profit);
        result.schedule = std::move(initial);
        return result;
    }
    // 4. 混合策略从刚生成的初始排程开始搜索，单独记录耗时和邻域比较次数。
    const auto searchStart = Clock::now();
    auto result = NPSA(evaluator, config.npsaMaxIterations).optimize(initial, orders);
    day.npsaMs = Milliseconds(Clock::now() - searchStart).count();
    day.neighborEvaluations = result.neighborEvaluations;
    day.stages = result.stages;
    return result;
}

}  // namespace

// 按计划日推进仿真。每轮只改写允许重排的订单，返回历次快照和全周期结算。
RollingResult RollingScheduler::run(
    std::vector<Order> events, const Strategy strategy, const std::uint32_t seed,
    const PlanPolicy policy, const bool traceGa) const {
    // 1. 校验时钟步长与订单时间，避免时间无法推进或加工区间无效。
    if (!std::isfinite(config_.hoursPerDay) || config_.hoursPerDay <= 0.0) {
        throw std::invalid_argument("Planning day must be positive");
    }
    for (const auto& event : events) {
        if (!std::isfinite(event.arrivalTime) || !std::isfinite(event.dueTime)
            || !std::isfinite(event.processingTime) || event.processingTime <= 0.0) {
            throw std::invalid_argument("Invalid arrival, deadline or processing time");
        }
    }
    // 同一时刻到达的订单保留输入次序，后续按入池顺序关联执行记录。
    std::ranges::stable_sort(events, {}, &Order::arrivalTime);
    RollingResult result;
    OrderManager pool;
    std::vector<OrderTiming> timings;
    std::size_t next = 0;
    bool unfinished = false;
    // 2. 有未来到达事件或尚未完工的订单就继续推进，最后一次调度点用于确认完工。
    for (double time = 0; next < events.size() || unfinished; time += config_.hoursPerDay) {
        // 接收截至本轮时刻的全部订单。next 始终指向第一笔尚未入池的事件。
        while (next < events.size() && events[next].arrivalTime <= time) {
            pool.addOrder(events[next++], config_.hoursPerDay);
            // 新单的 productionLine 默认为 -1，首次判断状态时归为 Pending。
            timings.emplace_back();
        }
        DailyPlan day;
        day.time = time;
        SchedulingState state;
        state.currentTime = time;
        // 3. 建立本轮订单到订单池的映射。例如 poolIndices = [2, 5] 表示局部 0、1 对应池中 2、5。
        std::vector<Order> local;
        std::vector<std::size_t> poolIndices;
        unfinished = false;
        for (std::size_t i = 0; i < timings.size(); ++i) {
            const auto& timing = timings[i];
            const auto& order = pool.orders()[i];
            const auto status = statusAt(timing, time);
            // 先保存旧状态，再决定能否重排。即使接下来改派了产线，快照也能还原当时的决策。
            day.before.push_back(status);
            if (status != OrderStatus::Completed) {
                unfinished = true;
            }
            // 两种策略都接收新单。滚动调度还会把已排队但未开工的旧单交回求解器。
            if (status == OrderStatus::Pending ||
                (policy == PlanPolicy::Rolling && status == OrderStatus::Scheduled)) {
                poolIndices.push_back(i);
                local.push_back(order);
                // 只改副本的编号，保证 GA 分配层和评价器都可以直接用下标访问订单。
                local.back().id = static_cast<int>(local.size() - 1);
                continue;
            }
            // 4. 继承未交回求解器的订单。固定计划只带入从当前时刻起的实际加工段，跳过空闲时间。
            if (policy == PlanPolicy::Fixed && status != OrderStatus::Completed) {
                state.committed.push_back({timing.productionLine, std::max(time, timing.startTime),
                                           timing.completionTime});
            }
            // 滚动重排继承最近的已开工任务，固定计划继承整条已发布队列的末项。
            // 已完成订单也提供前序产品。每条线只保留完工最晚的一单，避免按入池顺序覆盖。
            auto& line = state.lines[timing.productionLine];
            if (timing.completionTime > line.availableTime) {
                line.availableTime = timing.completionTime;
                line.previousProduct = order.productType;
                line.processingOrderId = status == OrderStatus::Processing ? order.id : -1;
            }
        }
        // 5. 有待排任务才启动求解器。滚动模式即使没有新单，也可能需要重新安排积压订单。
        if (!local.empty()) {
            // 同一次仿真的各调度点复用传入的种子，变化来自本轮订单集合与现场状态。
            auto optimized = solveDay(config_, state, local, strategy, seed, day, traceGa);
            day.convergence = std::move(optimized.convergence);
            // 按映射把本轮开工、完工时间写回原订单。没参与本次求解的在制单和已完成订单保持原记录。
            for (std::size_t i = 0; i < local.size(); ++i) {
                timings[poolIndices[i]] = optimized.evaluation.orderTimings[i];
            }
        }
        // 6. 保存本轮发布后的整份时间表。后续重排只改 timings，不会回写历史快照。
        day.timings = timings;
        result.days.push_back(std::move(day));
    }
    result.orders = pool.orders();
    // 7. 同一订单可能出现在多轮预测中。只用最终执行记录结算一次，不能累加各轮预测利润。
    result.actual = ScheduleEvaluator(config_).settle(result.orders, timings);
    return result;
}

}  // namespace npsa
