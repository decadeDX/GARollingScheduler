#include "algorithm/NPSA.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "operator/NeighborhoodOperator.h"

namespace npsa {
namespace {

constexpr double kImprovementEpsilon = 1e-9;

}  // namespace

// 轮数上限只约束线内插入，必须至少允许一次扫描。
NPSA::NPSA(const ScheduleEvaluator& evaluator, const int maxIterations)
    : evaluator_(evaluator), maxIterations_(maxIterations) {
    if (maxIterations <= 0) {
        throw std::invalid_argument("N-PSA insertion round limit must be positive");
    }
}

// 从初始队列出发，先改变分线，再优化各线内的先后次序。所有候选均按整厂利润比较。
NPSAResult NPSA::optimize(
    const Schedule& initialSchedule,
    const std::vector<Order>& orders) const {
    NPSAResult result;
    result.schedule = initialSchedule;
    result.evaluation = evaluator_.evaluate(initialSchedule, orders);
    // 收敛序列从初始方案开始，后续仅在全厂预测利润严格提高时追加记录。
    result.convergence.push_back(result.evaluation.profit);

    // 每轮插入至多记录一次增利，相邻交换则每接受一次就记录一次。
    const auto recordGain = [&] {
        ++result.iterations;
        result.convergence.push_back(result.evaluation.profit);
    };

    // 每轮固定一份整厂排程。跨线只接受严格改进，线内按论文第 9 步保留最后的并列最优。
    const auto searchRound = [&](bool crossLine) {
        // 本轮所有候选都从 reference 生成，更新当前最好结果不会改变后续枚举的起点。
        const Schedule reference = result.schedule;
        const double startProfit = result.evaluation.profit;
        const auto enumerate = crossLine ? NeighborhoodOperator::forEachCrossLineInsertion
                                         : NeighborhoodOperator::forEachSameLineInsertion;
        enumerate(reference, [&](const Schedule& candidate) {
            // 每访问一个候选就计一次评价，即使最后没有接受该方案。
            ++result.neighborEvaluations;
            auto evaluation = evaluator_.evaluate(candidate, orders);
            if (crossLine ? evaluation.profit > result.evaluation.profit + kImprovementEpsilon
                          : evaluation.profit >= result.evaluation.profit) {
                result.schedule = candidate;
                result.evaluation = std::move(evaluation);
            }
        });
        // 同线插入可能留下利润相同但次序不同的排程。此时保留该排程，但停止本阶段的继续迭代。
        if (result.evaluation.profit <= startProfit + kImprovementEpsilon) {
            return false;
        }
        recordGain();
        return true;
    };

    // 1. 跨线插入。逐轮保留严格增利的最佳移动，直到整轮都不能提高利润。
    while (searchRound(true)) {
        ++result.stages.moveImprovements;
    }
    // 即使未找到更好的分线方案，也要记录进入线内搜索前的利润。
    result.stages.afterMoveProfit = result.evaluation.profit;
    // 2. 线内插入。至少有一条线含两单才有可移动的位置，轮数上限只作用于本阶段。
    if (std::ranges::any_of(result.schedule.lines, [](const auto& line) { return line.size() > 1; })) {
        for (int round = 0; round < maxIterations_; ++round) {
            ++result.stages.insertionRounds;
            if (!searchRound(false)) {
                break;
            }
        }
    }
    result.stages.afterInsertionProfit = result.evaluation.profit;

    // 3. 相邻交换（论文第 13–17 步）。从左至右仅扫描一次，下一对使用刚刚接受的序列。
    for (auto& line : result.schedule.lines) {
        for (std::size_t i = 1; i < line.size(); ++i) {
            std::swap(line[i - 1], line[i]);
            ++result.neighborEvaluations;
            auto evaluation = evaluator_.evaluate(result.schedule, orders);
            if (evaluation.profit > result.evaluation.profit + kImprovementEpsilon) {
                result.evaluation = std::move(evaluation);
                ++result.stages.swapImprovements;
                recordGain();
            } else {
                // 交换未增利，恢复原顺序，确保下一对始终从最近接受的队列出发。
                std::swap(line[i - 1], line[i]);
            }
        }
    }
    return result;
}

}  // namespace npsa
