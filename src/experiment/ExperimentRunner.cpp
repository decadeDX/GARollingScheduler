#include "experiment/ExperimentRunner.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <numeric>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "algorithm/NPSA.h"
#include "evaluator/ScheduleEvaluator.h"
#include "initializer/GAInitializer.h"
#include "initializer/GreedyInitializer.h"
#include "model/ExperimentRecord.h"
#include "model/OrderManager.h"
#include "utils/DataGenerator.h"
#include "utils/ResultWriter.h"

namespace npsa {
namespace {

using Clock = std::chrono::steady_clock;

double elapsedMilliseconds(const Clock::time_point start, const Clock::time_point end) {
    return std::chrono::duration<double, std::milli>(end - start).count();
}

Schedule generateRandomSchedule(const std::size_t orderCount, const std::uint32_t seed) {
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
    record.convergence = std::move(optimized.convergence);
    return record;
}

void printRecord(const ExperimentRecord& record) {
    std::cout << record.experiment << " run=" << record.run
              << " initial=" << record.initialEvaluation.profit
              << " final=" << record.finalEvaluation.profit
              << " iterations=" << record.npsaIterations
              << " neighbors=" << record.neighborEvaluations << '\n';
}

}  // namespace

ExperimentRunner::ExperimentRunner(Config config) : config_(std::move(config)) {}

void ExperimentRunner::run(const ExperimentOptions& options) const {
    const OrderManager orderManager(DataGenerator::generateOrders(config_, options.baseSeed));
    const auto& orders = orderManager.orders();
    const ScheduleEvaluator evaluator(config_);
    const GreedyInitializer greedy(evaluator);
    const GAInitializer ga(config_, evaluator);
    const NPSA npsa(evaluator);
    std::vector<ExperimentRecord> records;
    records.reserve(static_cast<std::size_t>(options.runs) * 5);

    for (int runIndex = 0; runIndex < options.runs; ++runIndex) {
        const int runNumber = runIndex + 1;
        const std::uint32_t seed = options.baseSeed + static_cast<std::uint32_t>(runIndex);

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
