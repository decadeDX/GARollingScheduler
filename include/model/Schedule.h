#pragma once

#include <array>
#include <vector>

namespace npsa {

// 一条生产线对应一个有序队列。队列中存的是本轮订单数组的下标，具体起止时间由评价器推算。
struct Schedule {
    static constexpr int kLineCount = 3;
    std::array<std::vector<int>, kLineCount> lines;
};

}  // namespace npsa
