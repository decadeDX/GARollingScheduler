#pragma once

#include <functional>

#include "model/Schedule.h"

namespace npsa {

// 枚举可行的单次移动，用 visitor 逐个交给 N-PSA 比较利润，无需同时保存全部候选。
class NeighborhoodOperator {
public:
    using Visitor = std::function<void(const Schedule&)>;

    static void forEachSameLineInsertion(const Schedule& schedule, const Visitor& visitor);
    static void forEachCrossLineInsertion(const Schedule& schedule, const Visitor& visitor);
};

}  // namespace npsa
