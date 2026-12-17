#pragma once

#include <array>
#include <vector>

#include "model/Schedule.h"

namespace npsa {

// 新队列只能从 availableTime 起追加任务。保留前序产品，才能判断下一单是否需要等待换产。
struct LineState {
    double availableTime{};
    int previousProduct{-1};
    int processingOrderId{-1};
};

// 一条线的实际加工区间 [start, end)，用于汇总工时，跨计划日的部分由评价器拆分。
struct ProcessingInterval {
    int lineIndex;
    double start;
    double end;
};

// 每次排产开始时交给求解器的现场状态。静态实验默认三条线均从 0 时刻可用。
struct SchedulingState {
    double currentTime{};
    std::array<LineState, Schedule::kLineCount> lines{};
    // 固定计划下仍占用的加工区间，剔除已结算时段及换产等待。
    std::vector<ProcessingInterval> committed;
};

}  // namespace npsa
