#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "algorithm/NPSA.h"
#include "evaluator/ScheduleEvaluator.h"
#include "initializer/GAInitializer.h"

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
    // convergence 记录初始利润及局部搜索的改进，gaHistory 按代记录 GA 的最优值和平均值。
    std::vector<double> convergence;
    std::vector<GenerationFitness> gaHistory;
    double initializationMs{};
    double npsaMs{};
    std::size_t neighborEvaluations{};
    std::optional<NPSAStages> stages;
};

// days 保存每个调度点的快照，actual 汇总所有订单最终执行的结果。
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
        PlanPolicy policy = PlanPolicy::Rolling, bool traceGa = false) const;

private:
    Config config_;
};

}  // namespace npsa
