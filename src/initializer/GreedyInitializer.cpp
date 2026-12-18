#include "initializer/GreedyInitializer.h"

#include <cstddef>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace npsa {

GreedyInitializer::GreedyInitializer(const ScheduleEvaluator& evaluator)
    : evaluator_(evaluator) {}

// 输入本轮的完整订单集合，返回覆盖所有局部下标的三线队列。
Schedule GreedyInitializer::generate(const std::vector<Order>& orders) const {
    Schedule current;
    std::vector<int> unassigned(orders.size());
    std::iota(unassigned.begin(), unassigned.end(), 0);

    // 每轮比较所有可插入的订单和位置，只采纳当前利润最高的一次插入，直到队列覆盖全部订单。
    while (!unassigned.empty()) {
        // 每轮重新比较。即使所有候选利润都为负，也必须为剩余订单选出一个位置。
        double bestProfit = -std::numeric_limits<double>::infinity();
        Schedule bestSchedule;
        std::size_t bestUnassignedIndex = 0;
        bool found = false;

        /*
         * 遍历顺序固定为订单ID、生产线、插入位置。利润相同时保留首个候选，
         * 因而相同输入必然得到相同的全局贪心初始计划。
         */
        for (std::size_t orderIndex = 0; orderIndex < unassigned.size(); ++orderIndex) {
            const int orderId = unassigned[orderIndex];
            for (int lineIndex = 0; lineIndex < Schedule::kLineCount; ++lineIndex) {
                for (std::size_t position = 0;
                     position <= current.lines[lineIndex].size();
                     ++position) {
                    Schedule candidate = current;
                    candidate.lines[lineIndex].insert(
                        candidate.lines[lineIndex].begin() + static_cast<std::ptrdiff_t>(position),
                        orderId);
                    // 尚未分配的订单允许暂时缺席，所以这里使用部分评价。
                    const double profit = evaluator_.evaluatePartial(candidate, orders).profit;
                    if (!found || profit > bestProfit) {
                        found = true;
                        bestProfit = profit;
                        bestSchedule = std::move(candidate);
                        bestUnassignedIndex = orderIndex;
                    }
                }
            }
        }

        if (!found) {
            throw std::runtime_error("Greedy initializer could not find an insertion");
        }
        // 只提交本轮获胜的一次插入，从待选列表中移除对应订单。
        current = std::move(bestSchedule);
        unassigned.erase(unassigned.begin() + static_cast<std::ptrdiff_t>(bestUnassignedIndex));
    }
    return current;
}

}  // namespace npsa
