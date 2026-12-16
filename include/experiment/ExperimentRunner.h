#pragma once

#include <cstdint>
#include <filesystem>

#include "model/Config.h"

namespace npsa {

struct ExperimentOptions {
    int runs{30};
    std::uint32_t baseSeed{20261207U};
    std::filesystem::path outputDirectory{"results"};
    bool dynamic{false};
};

class ExperimentRunner {
public:
    explicit ExperimentRunner(Config config = {});

    void run(const ExperimentOptions& options) const;

private:
    Config config_;
};

}  // namespace npsa
