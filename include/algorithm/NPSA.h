#pragma once

#include <cstddef>
#include <vector>

#include "evaluator/ScheduleEvaluator.h"
#include "model/Order.h"
#include "model/Schedule.h"

namespace npsa {

struct NPSAResult {
    Schedule schedule;
    EvaluationResult evaluation;
    std::size_t iterations{};
    std::size_t neighborEvaluations{};
    std::vector<double> convergence;
};

class NPSA {
public:
    explicit NPSA(const ScheduleEvaluator& evaluator);

    [[nodiscard]] NPSAResult optimize(
        const Schedule& initialSchedule,
        const std::vector<Order>& orders) const;

private:
    const ScheduleEvaluator& evaluator_;
};

}  // namespace npsa
