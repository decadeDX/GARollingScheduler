#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "evaluator/ScheduleEvaluator.h"
#include "model/Schedule.h"

namespace npsa {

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
};

}  // namespace npsa
