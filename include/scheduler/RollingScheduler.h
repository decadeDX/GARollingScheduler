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
// 按 OrderStatus 的枚举顺序输出调度前的订单状态。
inline constexpr std::array kOrderStatusNames{"Pending", "Scheduled", "Processing", "Completed"};

// 一次排产点的快照。即使本轮没有待排订单，也会保留当时的生产状态。
struct DailyPlan {
    double time{};  // 调度时刻，单位为距首日 08:00 的小时数。
    // 同一池下标对应调度前状态和发布后的时间，快照仅包含已到达的订单。
    std::vector<OrderStatus> before;  // 重排前各订单的状态，用于判断本轮能否移动。
    std::vector<OrderTiming> timings;  // 发布后的执行记录，未开工订单在以后各轮仍可能调整。
    std::vector<double> convergence;  // 初始预测利润及 N-PSA 历次增利后的值（元），未求解时为空。
    std::vector<GenerationFitness> gaHistory;  // 启用追踪且运行 GA 时记录每代的最高与平均预测利润。
    double initializationMs{};  // 构造初始排程的耗时（毫秒），包含所选初始化算法的全部搜索。
    double npsaMs{};  // N-PSA 局部搜索耗时（毫秒），未执行时为 0。
    std::size_t neighborEvaluations{};  // 本轮 N-PSA 实际评价的邻域候选数，不含 GA 个体。
    std::optional<NPSAStages> stages;  // 仅执行 N-PSA 时保存各阶段利润与搜索次数。
};

// 一次订单流仿真的完整结果。
struct RollingResult {
    std::vector<Order> orders;  // 按入池顺序保留原始合同，数组下标用于关联快照和结算记录。
    std::vector<DailyPlan> days;  // 按时间先后保存调度快照，包含等待新单或确认完工的调度点。
    EvaluationResult actual;  // 按所有订单的最终执行区间结算一次的全厂结果。
};

// 按计划日接收订单、保留已锁定任务，并在全部完工后统一结算。
class RollingScheduler {
public:
    // 保存配置副本，同一调度器可对同一订单流分别运行多种策略。
    explicit RollingScheduler(const Config& config) : config_(config) {}

    // events 提供完整到达事件，每轮只向 strategy 指定的算法开放当时可排的订单。
    // policy 决定能否重排旧单，traceGa 控制是否保存每轮 GA 的逐代统计。
    [[nodiscard]] RollingResult run(
        std::vector<Order> events, Strategy strategy, std::uint32_t seed,
        PlanPolicy policy = PlanPolicy::Rolling, bool traceGa = false) const;

private:
    Config config_;  // 本次仿真共用的计划日长度、成本规则和求解参数。
};

}  // namespace npsa
