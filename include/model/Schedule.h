#pragma once

#include <array>
#include <vector>

namespace npsa {

// 排程只决定分线和先后顺序，具体起止时间由评价器推算。
struct Schedule {
    static constexpr int kLineCount = 3;  // 并行生产线数量，内部编号从 0 开始。
    std::array<std::vector<int>, kLineCount> lines;  // 外层下标指定产线，内层按加工先后存放本轮订单下标。
};

}  // namespace npsa
