#pragma once

#include <functional>

#include "model/Schedule.h"

namespace npsa {

// 枚举可行的单次移动，用 visitor 逐个交给 N-PSA 比较利润，无需同时保存全部候选。
class NeighborhoodOperator {
public:
    using Visitor = std::function<void(const Schedule&)>;

    // 逐单尝试同一条线内的其他最终位置，跳过原位置。
    static void forEachSameLineInsertion(const Schedule& schedule, const Visitor& visitor);
    // 逐单尝试其余产线的所有插入位置，包括队尾和空队列。
    static void forEachCrossLineInsertion(const Schedule& schedule, const Visitor& visitor);
};

}  // namespace npsa
