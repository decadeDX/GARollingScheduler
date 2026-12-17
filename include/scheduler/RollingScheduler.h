#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "evaluator/ScheduleEvaluator.h"

namespace npsa {

// Strategy 决定如何求解本轮排程。带 Npsa 的策略会对初始方案继续做局部搜索。
enum class Strategy { Greedy, Ga, GreedyNpsa, GaNpsa, RandomNpsa };

// 四种状态依次为新入池、已排未开工、加工中和已完成。
enum class OrderStatus { Pending, Scheduled, Processing, Completed };
// PlanPolicy 决定哪些订单可以重排。Rolling 允许重排未开工旧单，Fixed 保留原有队列。
enum class PlanPolicy { Rolling, Fixed };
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
        std::vector<Order> events, Strategy strategy, std::uint32_t seed,
        PlanPolicy policy = PlanPolicy::Rolling) const;

private:
    Config config_;
};

}  // namespace npsa
