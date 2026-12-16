#include "scheduler/RollingScheduler.h"

#include <algorithm>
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

NPSAResult solveDay(
    const Config& config, const SchedulingState& state, const std::vector<Order>& orders,
    const Strategy strategy, const std::uint32_t seed) {
    const ScheduleEvaluator evaluator(config, state);
    Schedule initial;
    if (strategy == Strategy::Greedy || strategy == Strategy::GreedyNpsa) {
        initial = GreedyInitializer(evaluator).generate(orders);
    } else if (strategy == Strategy::RandomNpsa) {
        initial = generateRandomSchedule(orders.size(), seed);
    } else {
        initial = GAInitializer(config, evaluator).generate(orders, seed);
    }
    if (strategy == Strategy::Greedy || strategy == Strategy::Ga) {
        NPSAResult result;
        result.evaluation = evaluator.evaluate(initial, orders);
        result.convergence.push_back(result.evaluation.profit);
        result.schedule = std::move(initial);
        return result;
    }
    return NPSA(evaluator).optimize(initial, orders);
}

}  // namespace

RollingResult RollingScheduler::run(
    std::vector<Order> events, const Strategy strategy, const std::uint32_t seed) const {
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
            if (status == OrderStatus::Pending || status == OrderStatus::Scheduled) {
                poolIndices.push_back(i);
                local.push_back(order);
                local.back().id = static_cast<int>(local.size() - 1);
                continue;
            }
            // 入池先后与完工先后可能不同，只继承该线最近一笔已开工任务。
            auto& line = state.lines[timing.productionLine];
            if (timing.completionTime > line.availableTime) {
                line.availableTime = timing.completionTime;
                line.previousProduct = order.productType;
                line.processingOrderId = status == OrderStatus::Processing ? order.id : -1;
            }
        }
        if (!local.empty()) {
            auto optimized = solveDay(config_, state, local, strategy, seed);
            day.convergence = std::move(optimized.convergence);
            for (std::size_t i = 0; i < local.size(); ++i) {
                timings[poolIndices[i]] = optimized.evaluation.orderTimings[i];
            }
        }
        day.timings = timings;
        result.days.push_back(std::move(day));
    }
    result.orders = pool.orders();
    result.actual = ScheduleEvaluator(config_).settle(result.orders, timings);
    return result;
}

}  // namespace npsa
