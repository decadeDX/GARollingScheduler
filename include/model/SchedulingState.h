#pragma once

#include <array>

#include "model/Schedule.h"

namespace npsa {

struct LineState {
    double availableTime{};
    int previousProduct{-1};
    int processingOrderId{-1};
};

struct SchedulingState {
    double currentTime{};
    std::array<LineState, Schedule::kLineCount> lines{};
};

}  // namespace npsa
