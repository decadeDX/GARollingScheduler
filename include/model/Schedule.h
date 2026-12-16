#pragma once

#include <array>
#include <vector>

namespace npsa {

struct Schedule {
    static constexpr int kLineCount = 3;
    std::array<std::vector<int>, kLineCount> lines;
};

}  // namespace npsa
