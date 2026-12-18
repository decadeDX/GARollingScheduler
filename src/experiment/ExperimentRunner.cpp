#include "experiment/ExperimentRunner.h"

#include <chrono>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "algorithm/NPSA.h"
#include "evaluator/ScheduleEvaluator.h"
#include "initializer/GAInitializer.h"
#include "initializer/GreedyInitializer.h"
#include "initializer/RandomInitializer.h"
#include "model/ExperimentRecord.h"
#include "model/OrderManager.h"
#include "scheduler/RollingScheduler.h"
#include "utils/DataGenerator.h"
#include "utils/ResultWriter.h"

namespace npsa {
namespace {

using Clock = std::chrono::steady_clock;

// 将单个求解阶段的起止时刻差换算为毫秒，便于分别比较初始化和局部搜索。
double elapsedMilliseconds(const Clock::time_point start, const Clock::time_point end) {
    return std::chrono::duration<double, std::milli>(end - start).count();
}

// 未启用局部搜索时，初始方案直接作为最终结果，收敛序列只有初始利润。
ExperimentRecord createWithoutNpsa(
    std::string experiment,
    const int run,
    const std::uint32_t seed,
    Schedule schedule,
    const EvaluationResult& evaluation,
    const double initialMilliseconds) {
    ExperimentRecord record;
    record.experiment = std::move(experiment);
    record.run = run;
    record.seed = seed;
    record.initialSchedule = schedule;
    record.finalSchedule = std::move(schedule);
    record.initialEvaluation = evaluation;
    record.finalEvaluation = evaluation;
    record.initialGenerationMilliseconds = initialMilliseconds;
    record.totalMilliseconds = initialMilliseconds;
    record.convergence = {evaluation.profit};
    return record;
}

// 保留局部搜索前后的两份方案，按阶段汇总计时，供静态实验计算利润改进量。
ExperimentRecord createWithNpsa(
    std::string experiment,
    const int run,
    const std::uint32_t seed,
    Schedule initialSchedule,
    const EvaluationResult& initialEvaluation,
    const double initialMilliseconds,
    NPSAResult optimized,
    const double npsaMilliseconds) {
    ExperimentRecord record;
    record.experiment = std::move(experiment);
    record.run = run;
    record.seed = seed;
    record.initialSchedule = std::move(initialSchedule);
    record.finalSchedule = std::move(optimized.schedule);
    record.initialEvaluation = initialEvaluation;
    record.finalEvaluation = std::move(optimized.evaluation);
    record.initialGenerationMilliseconds = initialMilliseconds;
    record.npsaMilliseconds = npsaMilliseconds;
    record.totalMilliseconds = initialMilliseconds + npsaMilliseconds;
    record.npsaIterations = optimized.iterations;
    record.neighborEvaluations = optimized.neighborEvaluations;
    record.stages = optimized.stages;
    record.convergence = std::move(optimized.convergence);
    return record;
}

// 打印本次静态运行的初始和最终利润、增利次数及邻域评价次数。
void printRecord(const ExperimentRecord& record) {
    std::cout << record.experiment << " run=" << record.run
              << " initial=" << record.initialEvaluation.profit
              << " final=" << record.finalEvaluation.profit
              << " iterations=" << record.npsaIterations
              << " neighbors=" << record.neighborEvaluations << '\n';
}

// 动态实验先生成一条完整的订单流。每次运行由调度器逐日释放订单，各策略看到相同的到达事件。
void runDynamic(const Config& config, const ExperimentOptions& options) {
    const auto events = DataGenerator::generateDynamicOrders(config, options.baseSeed);
    const RollingScheduler scheduler(config);
    const bool compare = options.mode == ExperimentMode::Compare;
    const bool extended = options.mode == ExperimentMode::Extended;
    std::vector<RollingRecord> records;
    // 各组共用订单流和当轮算法种子。策略对比只改变未开工旧单能否重排。
    for (int run = 0; run < options.runs; ++run) {
        const auto seed = options.baseSeed + static_cast<std::uint32_t>(run);
        // 每次调用从空订单池重新仿真，输出最终执行利润，避免把逐日预测重复计入。
        const auto simulate = [&](Strategy strategy, const char* name, PlanPolicy policy = PlanPolicy::Rolling) {
            records.push_back({name, run + 1, seed, scheduler.run(events, strategy, seed, policy), policy});
            std::cout << name << " run=" << run + 1
                      << " actual=" << records.back().result.actual.profit << '\n';
        };
        // 对照实验固定使用 GA，只改变已排未开工的订单能否重新进入求解器。
        if (compare) {
            simulate(Strategy::Ga, "E2_GA");
            simulate(Strategy::Ga, "Fixed", PlanPolicy::Fixed);
            continue;
        }
        // 常规动态实验运行 E1、E2、E5，扩展模式插入两组以贪心或 GA 为起点的局部搜索。
        simulate(Strategy::Greedy, "E1_Global_Greedy");
        simulate(Strategy::Ga, "E2_GA");
        if (extended) {
            simulate(Strategy::GreedyNpsa, "E3_Global_Greedy_NPSA");
            simulate(Strategy::GaNpsa, "E4_GA_NPSA");
        }
        simulate(Strategy::RandomNpsa, "E5_Random_NPSA");
    }
    const auto directory = options.outputDirectory / (compare ? "compare" : extended ? "extended" : "dynamic");
    ResultWriter::writeRolling(directory, records);
    std::cout << "Results written to " << directory.string() << '\n';
}

}  // namespace

// 保存本批实验的参数副本，保证各策略使用相同的生产与成本规则。
ExperimentRunner::ExperimentRunner(Config config) : config_(std::move(config)) {}

// 动态模式逐日求解，静态模式直接对已知的整批订单运行五种算法。
void ExperimentRunner::run(const ExperimentOptions& options) const {
    if (options.mode != ExperimentMode::Static) {
        runDynamic(config_, options);
        return;
    }

    // 静态实验在求解前已知整批订单，开工时仍须遵守各自的释放时刻。
    const OrderManager orderManager(DataGenerator::generateOrders(config_, options.baseSeed));
    const auto& orders = orderManager.orders();
    const ScheduleEvaluator evaluator(config_);
    const GreedyInitializer greedy(evaluator);
    const GAInitializer ga(config_, evaluator);
    const NPSA npsa(evaluator, config_.npsaMaxIterations);
    std::vector<ExperimentRecord> records;
    records.reserve(static_cast<std::size_t>(options.runs) * 5);

    for (int runIndex = 0; runIndex < options.runs; ++runIndex) {
        const int runNumber = runIndex + 1;
        const std::uint32_t seed = options.baseSeed + static_cast<std::uint32_t>(runIndex);

        // E1 和 E2 分别单独运行贪心和 GA，作为评估局部搜索效果的对照。
        auto start = Clock::now();
        auto greedySchedule = greedy.generate(orders);
        auto end = Clock::now();
        const double greedyMilliseconds = elapsedMilliseconds(start, end);
        const auto greedyEvaluation = evaluator.evaluate(greedySchedule, orders);
        records.push_back(createWithoutNpsa(
            "E1_Global_Greedy",
            runNumber,
            seed,
            greedySchedule,
            greedyEvaluation,
            greedyMilliseconds));
        printRecord(records.back());

        start = Clock::now();
        auto gaSchedule = ga.generate(orders, seed);
        end = Clock::now();
        const double gaMilliseconds = elapsedMilliseconds(start, end);
        const auto gaEvaluation = evaluator.evaluate(gaSchedule, orders);
        records.push_back(createWithoutNpsa(
            "E2_GA",
            runNumber,
            seed,
            gaSchedule,
            gaEvaluation,
            gaMilliseconds));
        printRecord(records.back());

        // E3 和 E4 分别重新构造贪心与 GA 初始解，独立计量初始化和 N-PSA 搜索的耗时。
        start = Clock::now();
        auto greedyForNpsa = greedy.generate(orders);
        end = Clock::now();
        const double greedyForNpsaMilliseconds = elapsedMilliseconds(start, end);
        const auto greedyForNpsaEvaluation = evaluator.evaluate(greedyForNpsa, orders);
        start = Clock::now();
        auto greedyOptimized = npsa.optimize(greedyForNpsa, orders);
        end = Clock::now();
        records.push_back(createWithNpsa(
            "E3_Global_Greedy_NPSA",
            runNumber,
            seed,
            std::move(greedyForNpsa),
            greedyForNpsaEvaluation,
            greedyForNpsaMilliseconds,
            std::move(greedyOptimized),
            elapsedMilliseconds(start, end)));
        printRecord(records.back());

        // E4 使用与本轮 E2 相同的种子再次生成 GA 排程，再单独计时局部搜索。
        start = Clock::now();
        auto gaForNpsa = ga.generate(orders, seed);
        end = Clock::now();
        const double gaForNpsaMilliseconds = elapsedMilliseconds(start, end);
        const auto gaForNpsaEvaluation = evaluator.evaluate(gaForNpsa, orders);
        start = Clock::now();
        auto gaOptimized = npsa.optimize(gaForNpsa, orders);
        end = Clock::now();
        records.push_back(createWithNpsa(
            "E4_GA_NPSA",
            runNumber,
            seed,
            std::move(gaForNpsa),
            gaForNpsaEvaluation,
            gaForNpsaMilliseconds,
            std::move(gaOptimized),
            elapsedMilliseconds(start, end)));
        printRecord(records.back());

        // E5 从随机排程出发，便于比较初始解质量对同一局部搜索算法的影响。
        start = Clock::now();
        auto randomSchedule = generateRandomSchedule(orders.size(), seed);
        end = Clock::now();
        const double randomMilliseconds = elapsedMilliseconds(start, end);
        const auto randomEvaluation = evaluator.evaluate(randomSchedule, orders);
        start = Clock::now();
        auto randomOptimized = npsa.optimize(randomSchedule, orders);
        end = Clock::now();
        records.push_back(createWithNpsa(
            "E5_Random_NPSA",
            runNumber,
            seed,
            std::move(randomSchedule),
            randomEvaluation,
            randomMilliseconds,
            std::move(randomOptimized),
            elapsedMilliseconds(start, end)));
        printRecord(records.back());
    }

    ResultWriter::writeAll(options.outputDirectory, orders, records);
    std::cout << "Results written to " << options.outputDirectory.string() << '\n';
}

}  // namespace npsa
