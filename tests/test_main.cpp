#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "algorithm/NPSA.h"
#include "evaluator/ScheduleEvaluator.h"
#include "initializer/GAInitializer.h"
#include "initializer/GreedyInitializer.h"
#include "operator/NeighborhoodOperator.h"
#include "utils/DataGenerator.h"

namespace {

void require(const bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        std::exit(1);
    }
}

void requireNear(const double actual, const double expected, const std::string& message) {
    require(
        std::abs(actual - expected) < 1e-8,
        message + ": expected " + std::to_string(expected)
            + ", actual " + std::to_string(actual));
}

void testManualEvaluation() {
    const npsa::Config config;
    const std::vector<npsa::Order> orders{
        {0, 0, 200, 15.0, 8.0, -1.0, 0.0, 5.0, 4.0},
        {1, 1, 100, 15.0, 8.0, 1.0, 4.5, 9.0, 2.0},
        {2, 1, 250, 15.0, 8.0, 15.0, 23.0, 40.0, 5.0},
        {3, 2, 600, 15.0, 8.0, -2.0, 0.0, 12.0, 12.0},
    };
    npsa::Schedule schedule;
    schedule.lines = {{{0, 1}, {2}, {3}}};

    const npsa::ScheduleEvaluator evaluator(config);
    const auto result = evaluator.evaluate(schedule, orders);

    /*
     * 手算对照：订单0为0-4；订单1因换型且4.5释放，等待至8后在8-10加工并延期；
     * 订单2为23-28，按首日1小时和次日4小时拆分；订单3为0-12。
     * 收入17250，生产成本9200，工资750，罚款150，最终利润7150。
     */
    requireNear(result.orderTimings[0].startTime, 0.0, "order 0 start");
    requireNear(result.orderTimings[1].startTime, 8.0, "order 1 switch-aligned start");
    requireNear(result.orderTimings[2].completionTime, 28.0, "order 2 completion");
    require(result.orderTimings[1].late, "order 1 should be late");
    require(result.lateOrderCount == 1, "exactly one late order");
    requireNear(result.revenue, 17250.0, "revenue");
    requireNear(result.productionCost, 9200.0, "production cost");
    requireNear(result.laborCost, 750.0, "labor cost");
    requireNear(result.penalty, 150.0, "late penalty");
    requireNear(result.overtimeHours, 4.0, "overtime hours");
    requireNear(result.profit, 7150.0, "profit");
}

void testDataGeneration() {
    const npsa::Config config;
    const auto first = npsa::DataGenerator::generateOrders(config, 42U);
    const auto second = npsa::DataGenerator::generateOrders(config, 42U);
    require(first.size() == 30, "generator creates 30 orders");
    require(first[7].quantity == second[7].quantity, "seed reproduces quantities");
    requireNear(first[7].arrivalTime, second[7].arrivalTime, "seed reproduces arrivals");

    std::array<int, 3> productCounts{};
    int sameDay = 0;
    int nextDay = 0;
    for (const auto& order : first) {
        ++productCounts[order.productType];
        sameDay += order.releaseTime == 0.0 ? 1 : 0;
        nextDay += order.releaseTime == 24.0 ? 1 : 0;
    }
    require(productCounts == std::array<int, 3>{10, 10, 10}, "balanced products");
    require(sameDay == 15 && nextDay == 15, "both release classes are generated");
}

void testOxAndInitializers() {
    std::mt19937 random(7U);
    const std::vector<int> first{0, 1, 2, 3, 4, 5};
    const std::vector<int> second{5, 4, 3, 2, 1, 0};
    const auto [firstChild, secondChild] =
        npsa::GAInitializer::orderCrossover(first, second, random);
    require(std::set<int>(firstChild.begin(), firstChild.end()).size() == first.size(),
            "first OX child is a permutation");
    require(std::set<int>(secondChild.begin(), secondChild.end()).size() == second.size(),
            "second OX child is a permutation");

    npsa::Config config;
    config.orderCount = 9;
    config.gaPopulationSize = 20;
    config.gaGenerations = 10;
    config.gaEliteCount = 2;
    const auto orders = npsa::DataGenerator::generateOrders(config, 9U);
    const npsa::ScheduleEvaluator evaluator(config);
    const npsa::GAInitializer ga(config, evaluator);
    const npsa::GreedyInitializer greedy(evaluator);
    require(evaluator.isValid(ga.generate(orders, 11U), orders.size()), "GA schedule is valid");
    require(evaluator.isValid(greedy.generate(orders), orders.size()), "greedy schedule is valid");
}

void testNeighborhoodAndNpsa() {
    const npsa::Config config;
    const std::vector<npsa::Order> orders{
        {0, 0, 100, 15.0, 8.0, 0.0, 0.0, 24.0, 2.0},
        {1, 1, 100, 15.0, 8.0, 0.0, 0.0, 24.0, 2.0},
        {2, 2, 100, 15.0, 8.0, 0.0, 0.0, 24.0, 2.0},
        {3, 0, 100, 15.0, 8.0, 0.0, 0.0, 24.0, 2.0},
    };
    npsa::Schedule schedule;
    schedule.lines = {{{0, 1}, {2}, {3}}};
    const npsa::ScheduleEvaluator evaluator(config);
    std::array<int, 4> typeCounts{};
    npsa::NeighborhoodOperator::forEachNeighbor(
        schedule,
        [&](const npsa::Schedule& neighbor, const npsa::NeighborhoodType type) {
            require(evaluator.isValid(neighbor, orders.size()), "neighbor remains valid");
            ++typeCounts[static_cast<std::size_t>(type)];
        });
    require(std::all_of(typeCounts.begin(), typeCounts.end(), [](const int count) {
        return count > 0;
    }), "all four neighborhood types are generated");

    const double initialProfit = evaluator.evaluate(schedule, orders).profit;
    const npsa::NPSA npsa(evaluator);
    const auto optimized = npsa.optimize(schedule, orders);
    require(optimized.evaluation.profit >= initialProfit, "NPSA never reduces profit");
    require(evaluator.isValid(optimized.schedule, orders.size()), "NPSA result remains valid");
    require(std::is_sorted(
                optimized.convergence.begin(),
                optimized.convergence.end()),
            "NPSA convergence is monotonic");
}

}  // namespace

int main() {
    testManualEvaluation();
    testDataGeneration();
    testOxAndInitializers();
    testNeighborhoodAndNpsa();
    std::cout << "All tests passed.\n";
    return 0;
}
