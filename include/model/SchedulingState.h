#pragma once

#include <array>
#include <vector>

#include "model/Schedule.h"

namespace npsa {

// 调度开始时一条产线保留下来的队列信息。
struct LineState {
    double availableTime{};  // 已保留队列的末单完工时刻（小时），新任务还须等到本轮调度时刻。
    int previousProduct{-1};  // 末单的产品类型，跨日也要据此判断换产，-1 表示无前序产品。
    int processingOrderId{-1};  // 上述末单在制时的原始订单编号，否则为 -1。固定计划另用 committed 计薪。
};

// 一条线的实际加工区间 [start, end)，用于汇总工时，跨计划日的部分由评价器拆分。
struct ProcessingInterval {
    int lineIndex;  // 该段工时归属的生产线下标，从 0 开始。
    double start;  // 本段开始时刻（小时），计入区间。
    double end;  // 本段结束时刻（小时），不计入区间。
};

// 每次排产开始时交给求解器的现场状态。静态实验默认三条线均从 0 时刻可用。
struct SchedulingState {
    double currentTime{};  // 本轮排产时刻，单位为距首日 08:00 的小时数。
    std::array<LineState, Schedule::kLineCount> lines{};  // 按产线下标保存上一轮留下的占用和产品信息。
    std::vector<ProcessingInterval> committed;  // 固定计划中从本轮起仍须执行的加工区间，不含队列间的空闲时间。
};

}  // namespace npsa
