#pragma once

#include <vector>

#include "evaluator/ScheduleEvaluator.h"
#include "model/Order.h"
#include "model/Schedule.h"

namespace npsa {

class GreedyInitializer {
public:
    explicit GreedyInitializer(const ScheduleEvaluator& evaluator);

    [[nodiscard]] Schedule generate(const std::vector<Order>& orders) const;

private:
    const ScheduleEvaluator& evaluator_;
};

}  // namespace npsa
