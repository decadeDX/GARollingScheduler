#pragma once

#include <algorithm>
#include <cstdint>
#include <numeric>
#include <random>

#include "model/Schedule.h"

namespace npsa {

inline Schedule generateRandomSchedule(const std::size_t orderCount, const std::uint32_t seed) {
    std::mt19937 random(seed);
    std::vector<int> permutation(orderCount);
    std::iota(permutation.begin(), permutation.end(), 0);
    std::shuffle(permutation.begin(), permutation.end(), random);

    std::uniform_int_distribution<int> lineDistribution(0, Schedule::kLineCount - 1);
    Schedule schedule;
    for (const int orderId : permutation) {
        schedule.lines[lineDistribution(random)].push_back(orderId);
    }
    return schedule;
}

}  // namespace npsa
