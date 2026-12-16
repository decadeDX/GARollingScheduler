#pragma once

#include <cstddef>
#include <functional>

#include "model/Schedule.h"

namespace npsa {

enum class NeighborhoodType {
    SameLineInsertion,
    CrossLineInsertion,
    SameLineSwap,
    CrossLineSwap,
};

class NeighborhoodOperator {
public:
    using Visitor = std::function<void(const Schedule&, NeighborhoodType)>;

    static void forEachNeighbor(const Schedule& schedule, const Visitor& visitor);

private:
    static void forEachSameLineInsertion(const Schedule& schedule, const Visitor& visitor);
    static void forEachCrossLineInsertion(const Schedule& schedule, const Visitor& visitor);
    static void forEachSameLineSwap(const Schedule& schedule, const Visitor& visitor);
    static void forEachCrossLineSwap(const Schedule& schedule, const Visitor& visitor);
};

}  // namespace npsa
