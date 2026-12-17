#pragma once

#include <cstddef>
#include <vector>

#include "evaluator/ScheduleEvaluator.h"
#include "model/Order.h"
#include "model/Schedule.h"

namespace npsa {

// 按阶段记录利润和搜索次数。线内插入轮数包含最后一次未获改进的扫描。
struct NPSAStages {
    double afterMoveProfit{};
    double afterInsertionProfit{};
    std::size_t moveImprovements{};
    std::size_t insertionRounds{};
    std::size_t swapImprovements{};
};

// iterations 统计严格增利的次数，neighborEvaluations 统计实际比较过的候选方案数。
struct NPSAResult {
    Schedule schedule;
    EvaluationResult evaluation;
    std::size_t iterations{};
    std::size_t neighborEvaluations{};
    std::vector<double> convergence;
    NPSAStages stages;
};

class NPSA {
public:
    explicit NPSA(const ScheduleEvaluator& evaluator, int maxIterations = Config{}.npsaMaxIterations);

    [[nodiscard]] NPSAResult optimize(
        const Schedule& initialSchedule,
        const std::vector<Order>& orders) const;

private:
    const ScheduleEvaluator& evaluator_;
    int maxIterations_;
};

}  // namespace npsa
