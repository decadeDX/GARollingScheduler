#pragma once

#include <algorithm>
#include <cstdint>
#include <numeric>
#include <random>

#include "model/Schedule.h"

namespace npsa {

// 随机打乱订单并逐单分配产线，供实验 E5 观察 N-PSA 从随机方案出发能改善多少。
inline Schedule generateRandomSchedule(const std::size_t orderCount, const std::uint32_t seed) {
    std::mt19937 random(seed);
    std::vector<int> permutation(orderCount);
    std::iota(permutation.begin(), permutation.end(), 0);
    std::shuffle(permutation.begin(), permutation.end(), random);

    // 按打乱后的顺序独立抽取产线，直接追加到队尾，每个局部下标恰好使用一次。
    std::uniform_int_distribution<int> lineDistribution(0, Schedule::kLineCount - 1);
    Schedule schedule;
    for (const int orderId : permutation) {
        schedule.lines[lineDistribution(random)].push_back(orderId);
    }
    return schedule;
}

}  // namespace npsa
