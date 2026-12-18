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
    std::string experiment;  // 静态实验策略名，用于区分初始解算法及是否执行局部搜索。
    int run{};  // 本策略的重复实验序号，从 1 开始。
    std::uint32_t seed{};  // 本次求解使用的随机种子，同轮不同策略共用。
    Schedule initialSchedule;  // 初始化算法生成的三线队列。
    Schedule finalSchedule;  // 最终队列，未运行 N-PSA 时与初始队列一致。
    EvaluationResult initialEvaluation;  // 初始排程的时间、成本及利润，作为改进量的计算基准。
    EvaluationResult finalEvaluation;  // 最终排程的评价结果，用于汇总和逐单核对。
    double initialGenerationMilliseconds{};  // 构造初始方案的耗时（毫秒），包括 GA 的整段进化过程。
    double npsaMilliseconds{};  // 局部搜索耗时（毫秒），未运行时为 0。
    double totalMilliseconds{};  // 初始化与局部搜索的耗时合计（毫秒）。
    std::size_t npsaIterations{};  // 局部搜索严格提高利润的次数，不含 GA 进化代数。
    std::size_t neighborEvaluations{};  // 局部搜索评价过的候选数，不含初始解。
    std::vector<double> convergence;  // 初始利润及此后每次严格改进的利润（元）。
    std::optional<NPSAStages> stages;  // 仅运行 N-PSA 时保存分阶段统计。
};

}  // namespace npsa
