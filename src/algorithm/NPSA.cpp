#include "algorithm/NPSA.h"

#include <utility>

#include "operator/NeighborhoodOperator.h"

namespace npsa {
namespace {

constexpr double kImprovementEpsilon = 1e-9;

}  // namespace

NPSA::NPSA(const ScheduleEvaluator& evaluator) : evaluator_(evaluator) {}

NPSAResult NPSA::optimize(
    const Schedule& initialSchedule,
    const std::vector<Order>& orders) const {
    NPSAResult result;
    result.schedule = initialSchedule;
    result.evaluation = evaluator_.evaluate(initialSchedule, orders);
    result.convergence.push_back(result.evaluation.profit);

    while (true) {
        Schedule bestNeighbor = result.schedule;
        EvaluationResult bestEvaluation = result.evaluation;

        /*
         * 每轮完整枚举N1-N4，逐个评价后仅保留利润最高的改进邻居。
         * 不接受等值或更差解，找不到严格改进时立即终止。
         */
        NeighborhoodOperator::forEachNeighbor(
            result.schedule,
            [&](const Schedule& neighbor, const NeighborhoodType type) {
                static_cast<void>(type);
                ++result.neighborEvaluations;
                auto evaluation = evaluator_.evaluate(neighbor, orders);
                if (evaluation.profit > bestEvaluation.profit + kImprovementEpsilon) {
                    bestNeighbor = neighbor;
                    bestEvaluation = std::move(evaluation);
                }
            });

        if (bestEvaluation.profit <= result.evaluation.profit + kImprovementEpsilon) {
            break;
        }
        result.schedule = std::move(bestNeighbor);
        result.evaluation = std::move(bestEvaluation);
        ++result.iterations;
        result.convergence.push_back(result.evaluation.profit);
    }
    return result;
}

}  // namespace npsa
