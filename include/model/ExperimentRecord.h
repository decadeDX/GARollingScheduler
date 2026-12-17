#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "algorithm/NPSA.h"
#include "evaluator/ScheduleEvaluator.h"
#include "model/Schedule.h"

namespace npsa {

// 一条记录对应静态实验中的一种策略和一次重复。比较初始与最终利润可以看到局部搜索的贡献。
struct ExperimentRecord {
    std::string experiment;
    int run{};
    std::uint32_t seed{};
    Schedule initialSchedule;
    Schedule finalSchedule;
    EvaluationResult initialEvaluation;
    EvaluationResult finalEvaluation;
    double initialGenerationMilliseconds{};
    double npsaMilliseconds{};
    double totalMilliseconds{};
    std::size_t npsaIterations{};
    std::size_t neighborEvaluations{};
    std::vector<double> convergence;
    std::optional<NPSAStages> stages;
};

}  // namespace npsa
