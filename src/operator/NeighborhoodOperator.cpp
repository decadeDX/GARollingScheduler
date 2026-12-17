#include "operator/NeighborhoodOperator.h"

#include <cstddef>

namespace npsa {

void NeighborhoodOperator::forEachSameLineInsertion(
    const Schedule& schedule,
    const Visitor& visitor) {
    for (int lineIndex = 0; lineIndex < Schedule::kLineCount; ++lineIndex) {
        const std::size_t size = schedule.lines[lineIndex].size();
        for (std::size_t from = 0; from < size; ++from) {
            for (std::size_t to = 0; to < size; ++to) {
                if (from == to) {
                    continue;
                }
                // 每次都从同一份参考排程复制，先删除再插入，to 对应订单移动后的最终位置。
                Schedule neighbor = schedule;
                auto& line = neighbor.lines[lineIndex];
                const int orderId = line[from];
                line.erase(line.begin() + static_cast<std::ptrdiff_t>(from));
                line.insert(line.begin() + static_cast<std::ptrdiff_t>(to), orderId);
                visitor(neighbor);
            }
        }
    }
}

void NeighborhoodOperator::forEachCrossLineInsertion(
    const Schedule& schedule,
    const Visitor& visitor) {
    for (int sourceLine = 0; sourceLine < Schedule::kLineCount; ++sourceLine) {
        for (std::size_t sourcePosition = 0;
             sourcePosition < schedule.lines[sourceLine].size();
             ++sourcePosition) {
            for (int targetLine = 0; targetLine < Schedule::kLineCount; ++targetLine) {
                if (sourceLine == targetLine) {
                    continue;
                }
                // 允许插到目标队列末尾，因此空闲产线也有一个有效插入位置。
                for (std::size_t targetPosition = 0;
                     targetPosition <= schedule.lines[targetLine].size();
                     ++targetPosition) {
                    Schedule neighbor = schedule;
                    const int orderId = neighbor.lines[sourceLine][sourcePosition];
                    neighbor.lines[sourceLine].erase(
                        neighbor.lines[sourceLine].begin()
                        + static_cast<std::ptrdiff_t>(sourcePosition));
                    neighbor.lines[targetLine].insert(
                        neighbor.lines[targetLine].begin()
                        + static_cast<std::ptrdiff_t>(targetPosition),
                        orderId);
                    visitor(neighbor);
                }
            }
        }
    }
}

}  // namespace npsa
