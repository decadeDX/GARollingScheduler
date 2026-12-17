#pragma once

#include <vector>

#include "evaluator/ScheduleEvaluator.h"
#include "model/Order.h"
#include "model/Schedule.h"

namespace npsa {

// 构造全局贪心排程，既可直接作为对照方案，也可作为 N-PSA 的搜索起点。
class GreedyInitializer {
public:
    explicit GreedyInitializer(const ScheduleEvaluator& evaluator);

    [[nodiscard]] Schedule generate(const std::vector<Order>& orders) const;

private:
    const ScheduleEvaluator& evaluator_;
};

}  // namespace npsa
