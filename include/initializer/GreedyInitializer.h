#pragma once

#include <vector>

#include "evaluator/ScheduleEvaluator.h"
#include "model/Order.h"
#include "model/Schedule.h"

namespace npsa {

// 构造全局贪心排程，既可直接作为对照方案，也可作为 N-PSA 的搜索起点。
class GreedyInitializer {
public:
    // 借用当前调度点的评价器，确保插入候选遵守已有产线占用。
    explicit GreedyInitializer(const ScheduleEvaluator& evaluator);

    // 从空队列起步，每轮选出当前利润最高的一次插入，直到全部订单入队。
    [[nodiscard]] Schedule generate(const std::vector<Order>& orders) const;

private:
    const ScheduleEvaluator& evaluator_;  // 按部分排程计算已放入队列的订单利润。
};

}  // namespace npsa
