#include "initializer/GreedyInitializer.h"

#include <cstddef>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace npsa {

GreedyInitializer::GreedyInitializer(const ScheduleEvaluator& evaluator)
    : evaluator_(evaluator) {}

Schedule GreedyInitializer::generate(const std::vector<Order>& orders) const {
    Schedule current;
    std::vector<int> unassigned(orders.size());
    std::iota(unassigned.begin(), unassigned.end(), 0);

    // 每轮比较所有可插入的订单和位置，只采纳当前利润最高的一次插入，直到队列覆盖全部订单。
    while (!unassigned.empty()) {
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
        current = std::move(bestSchedule);
        unassigned.erase(unassigned.begin() + static_cast<std::ptrdiff_t>(bestUnassignedIndex));
    }
    return current;
}

}  // namespace npsa
