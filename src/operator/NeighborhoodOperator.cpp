#include "operator/NeighborhoodOperator.h"

#include <algorithm>
#include <cstddef>

namespace npsa {

void NeighborhoodOperator::forEachNeighbor(
    const Schedule& schedule,
    const Visitor& visitor) {
    forEachSameLineInsertion(schedule, visitor);
    forEachCrossLineInsertion(schedule, visitor);
    forEachSameLineSwap(schedule, visitor);
    forEachCrossLineSwap(schedule, visitor);
}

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
                Schedule neighbor = schedule;
                auto& line = neighbor.lines[lineIndex];
                const int orderId = line[from];
                line.erase(line.begin() + static_cast<std::ptrdiff_t>(from));
                line.insert(line.begin() + static_cast<std::ptrdiff_t>(to), orderId);
                visitor(neighbor, NeighborhoodType::SameLineInsertion);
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
                    visitor(neighbor, NeighborhoodType::CrossLineInsertion);
                }
            }
        }
    }
}

void NeighborhoodOperator::forEachSameLineSwap(
    const Schedule& schedule,
    const Visitor& visitor) {
    for (int lineIndex = 0; lineIndex < Schedule::kLineCount; ++lineIndex) {
        const std::size_t size = schedule.lines[lineIndex].size();
        for (std::size_t first = 0; first < size; ++first) {
            for (std::size_t second = first + 1; second < size; ++second) {
                Schedule neighbor = schedule;
                std::swap(
                    neighbor.lines[lineIndex][first],
                    neighbor.lines[lineIndex][second]);
                visitor(neighbor, NeighborhoodType::SameLineSwap);
            }
        }
    }
}

void NeighborhoodOperator::forEachCrossLineSwap(
    const Schedule& schedule,
    const Visitor& visitor) {
    for (int firstLine = 0; firstLine < Schedule::kLineCount; ++firstLine) {
        for (int secondLine = firstLine + 1;
             secondLine < Schedule::kLineCount;
             ++secondLine) {
            for (std::size_t firstPosition = 0;
                 firstPosition < schedule.lines[firstLine].size();
                 ++firstPosition) {
                for (std::size_t secondPosition = 0;
                     secondPosition < schedule.lines[secondLine].size();
                     ++secondPosition) {
                    Schedule neighbor = schedule;
                    std::swap(
                        neighbor.lines[firstLine][firstPosition],
                        neighbor.lines[secondLine][secondPosition]);
                    visitor(neighbor, NeighborhoodType::CrossLineSwap);
                }
            }
        }
    }
}

}  // namespace npsa
