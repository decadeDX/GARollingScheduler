#pragma once

#include <cstdint>
#include <filesystem>

#include "model/Config.h"

namespace npsa {

enum class ExperimentMode { Rolling, Compare, Extended, Static };

// 一批常规实验共用一份订单数据。runs 控制重复运行次数，baseSeed 同时用于生成数据和确定首轮算法种子。
struct ExperimentOptions {
    int runs{30};
    std::uint32_t baseSeed{20261207U};
    std::filesystem::path outputDirectory{"results"};
    ExperimentMode mode{ExperimentMode::Rolling};
};

class ExperimentRunner {
public:
    explicit ExperimentRunner(Config config = {});

    void run(const ExperimentOptions& options) const;

private:
    Config config_;
};

}  // namespace npsa
