#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "evaluator/ScheduleEvaluator.h"

namespace npsa {

enum class Strategy { Greedy, Ga, GreedyNpsa, GaNpsa, RandomNpsa };

enum class OrderStatus { Pending, Scheduled, Processing, Completed };
inline constexpr std::array kOrderStatusNames{"Pending", "Scheduled", "Processing", "Completed"};

struct DailyPlan {
    double time{};
    // 同一池下标对应调度前状态和发布后的时间，快照仅包含已到达的订单。
    std::vector<OrderStatus> before;
    std::vector<OrderTiming> timings;
    std::vector<double> convergence;
};

struct RollingResult {
    std::vector<Order> orders;
    std::vector<DailyPlan> days;
    EvaluationResult actual;
};

class RollingScheduler {
public:
    explicit RollingScheduler(const Config& config) : config_(config) {}

    [[nodiscard]] RollingResult run(
        std::vector<Order> events, Strategy strategy, std::uint32_t seed) const;

private:
    Config config_;
};

}  // namespace npsa
