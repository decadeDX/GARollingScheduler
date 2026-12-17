#include "algorithm/NPSA.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "operator/NeighborhoodOperator.h"

namespace npsa {
namespace {

constexpr double kImprovementEpsilon = 1e-9;

}  // namespace

NPSA::NPSA(const ScheduleEvaluator& evaluator, const int maxIterations)
    : evaluator_(evaluator), maxIterations_(maxIterations) {
    if (maxIterations <= 0) {
        throw std::invalid_argument("N-PSA insertion round limit must be positive");
    }
}

NPSAResult NPSA::optimize(
    const Schedule& initialSchedule,
    const std::vector<Order>& orders) const {
    NPSAResult result;
    result.schedule = initialSchedule;
    result.evaluation = evaluator_.evaluate(initialSchedule, orders);
    // 收敛序列从初始方案开始，后续仅在全厂预测利润严格提高时追加记录。
    result.convergence.push_back(result.evaluation.profit);

    const auto recordGain = [&] {
        ++result.iterations;
        result.convergence.push_back(result.evaluation.profit);
    };

    // 每轮固定一份整厂排程。跨线只接受严格改进，线内按论文第 9 步保留最后的并列最优。
    const auto searchRound = [&](bool crossLine) {
        const Schedule reference = result.schedule;
        const double startProfit = result.evaluation.profit;
        const auto enumerate = crossLine ? NeighborhoodOperator::forEachCrossLineInsertion
                                         : NeighborhoodOperator::forEachSameLineInsertion;
        enumerate(reference, [&](const Schedule& candidate) {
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

    // 三线扩展：先确定订单分配，之后只调整各线内部的顺序。
    while (searchRound(true)) {
        ++result.stages.moveImprovements;
    }
    result.stages.afterMoveProfit = result.evaluation.profit;
    // 只有某条线至少有两单时才可能改变线内顺序。轮数上限只作用于这一阶段。
    if (std::ranges::any_of(result.schedule.lines, [](const auto& line) { return line.size() > 1; })) {
        for (int round = 0; round < maxIterations_; ++round) {
            ++result.stages.insertionRounds;
            if (!searchRound(false)) {
                break;
            }
        }
    }
    result.stages.afterInsertionProfit = result.evaluation.profit;

    // 论文第 13–17 步：从左至右仅扫描一次，下一对使用刚刚接受的序列。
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
                std::swap(line[i - 1], line[i]);
            }
        }
    }
    return result;
}

}  // namespace npsa
