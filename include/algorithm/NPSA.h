#pragma once

#include <cstddef>
#include <vector>

#include "evaluator/ScheduleEvaluator.h"
#include "model/Order.h"
#include "model/Schedule.h"

namespace npsa {

// 局部搜索各阶段的结果，最终利润见 NPSAResult::evaluation。
struct NPSAStages {
    double afterMoveProfit{};  // 跨线插入停止后的预测利润（元）。
    double afterInsertionProfit{};  // 线内插入结束、相邻交换开始前的预测利润（元）。
    std::size_t moveImprovements{};  // 跨线插入中严格提高利润的轮数。
    std::size_t insertionRounds{};  // 线内插入实际扫描的轮数，包含可能未增利的末轮。
    std::size_t swapImprovements{};  // 从左到右扫描中被接受的相邻交换次数。
};

// 一次局部搜索返回的排程和统计信息。
struct NPSAResult {
    Schedule schedule;  // 最终保留的三条产线队列，使用本轮订单下标。
    EvaluationResult evaluation;  // 与最终队列对应的执行时间、成本和利润。
    std::size_t iterations{};  // 严格增利的插入轮数与相邻交换次数之和。
    std::size_t neighborEvaluations{};  // 实际评价的邻域候选数，不含对初始排程的评价。
    std::vector<double> convergence;  // 起点及每次严格增利后的预测利润序列（元）。
    NPSAStages stages;  // 分阶段的利润和搜索次数，用于比较各操作的贡献。
};

// 从完整初始排程出发，依次尝试跨线插入、线内插入和相邻交换。
class NPSA {
public:
    // maxIterations 须为正数，只限制线内插入轮数。
    explicit NPSA(const ScheduleEvaluator& evaluator, int maxIterations = Config{}.npsaMaxIterations);

    // 保持输入排程不变，返回搜索后的队列、评价及分阶段统计。
    [[nodiscard]] NPSAResult optimize(
        const Schedule& initialSchedule,
        const std::vector<Order>& orders) const;

private:
    const ScheduleEvaluator& evaluator_;  // 与初始解共用同一现场和计费规则的评价器。
    int maxIterations_;  // 线内插入的最大扫描轮数，跨线搜索按是否增利停止。
};

}  // namespace npsa
