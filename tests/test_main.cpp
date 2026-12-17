#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "algorithm/NPSA.h"
#include "evaluator/ScheduleEvaluator.h"
#include "initializer/GAInitializer.h"
#include "initializer/GreedyInitializer.h"
#include "operator/NeighborhoodOperator.h"
#include "scheduler/RollingScheduler.h"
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

void testResumedLine() {
    const npsa::Config config;
    npsa::SchedulingState state;
    state.currentTime = 24.0;
    state.lines[0] = {26.0, 0, 42};
    const npsa::ScheduleEvaluator evaluator(config, state);
    npsa::Schedule plan;
    plan.lines[0] = {0};
    std::vector<npsa::Order> orders{{0, 0, 150, 15, 8, -1, 0, 48, 3}};
    const auto same = evaluator.evaluate(plan, orders);
    requireNear(same.orderTimings[0].startTime, 26, "resume after active order");
    requireNear(same.lineLoads[0], 5, "two hours carried over plus three new hours");
    requireNear(same.laborCost, 200, "carry-over counted in today's wage");
    requireNear(same.revenue, 2250, "active order not billed again");
    orders[0].productType = 1;
    requireNear(evaluator.evaluatePartial(plan, orders).orderTimings[0].startTime, 28,
                "new product waits for switch after active order");
    plan.lines = {{{}, {0}, {}}};
    requireNear(evaluator.evaluate(plan, orders).orderTimings[0].startTime, 24,
                "idle line cannot start before this round");
}

void testExecutedProfit() {
    const npsa::Config config;
    const npsa::ScheduleEvaluator evaluator(config);
    const std::vector<npsa::Order> orders{
        {0, 0, 200, 15, 8, -1, 0, 24, 4},
        {1, 0, 150, 15, 8, 10, 24, 48, 3}
    };
    const auto result = evaluator.settle(orders, {{22, 26, true, 0}, {26, 29, false, 0}});
    requireNear(result.laborCost, 300, "actual intervals span two payroll days");
    requireNear(result.penalty, 300, "use actual completion, not a replay from zero");
    requireNear(result.profit, 1850, "each order settled once");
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

void testArrivalIsolation() {
    npsa::Config config;
    config.gaPopulationSize = 10;
    config.gaGenerations = 5;
    const npsa::RollingScheduler scheduler(config);
    std::vector<npsa::Order> events{
        {42, 0, 100, 15, 8, -0.01, 0, 24, 2},
        {7, 1, 150, 15, 8, 0, 0, 24, 3},
        {91, 2, 50, 15, 8, 0.01, 0, 48, 1},
        {10, 0, 100, 15, 8, 24, 0, 48, 2},
        {31, 0, 150, 15, 8, 24.01, 0, 72, 3}
    };
    const auto a = scheduler.run(events, npsa::Strategy::GaNpsa, 19);
    events.erase(events.begin() + 2);
    events.insert(events.begin(), {90, 1, 300, 15, 8, 49, 0, 96, 6});
    const auto b = scheduler.run(events, npsa::Strategy::GaNpsa, 19);
    require(a.days.at(0).timings.size() == 2 && b.days.at(0).timings.size() == 2,
            "08:00 included, later arrivals hidden");
    for (int i = 0; i < 2; ++i) {
        const auto& first = a.days[0].timings[i];
        const auto& second = b.days[0].timings[i];
        require(first.productionLine == second.productionLine, "future cannot change line");
        requireNear(first.startTime, second.startTime, "future cannot change start");
        requireNear(first.completionTime, second.completionTime, "future cannot change end");
    }
    require(a.days.at(1).timings.size() == 4, "next 08:00 arrival included");
    require(a.days.at(2).timings.size() == 5, "third day sees remaining arrival");
    require(a.orders.at(4).id == 31 && a.orders.at(4).releaseTime == 48,
            "sparse ID preserved and multi-day release derived from arrival");
    require(b.orders.back().releaseTime == 72, "fourth day release");
    require(a.actual.orderTimings.at(4).startTime >= 48, "no early processing");
}

void testFrozenOrders() {
    const npsa::Config config;
    const npsa::RollingScheduler scheduler(config);
    const auto run = scheduler.run({
        {10, 0, 1300, 15, 8, 0, 0, 48, 26},
        {30, 0, 1300, 15, 8, 0, 0, 48, 26},
        {70, 0, 1300, 15, 8, 0, 0, 48, 26},
        {17, 1, 100, 15, 8, 1, 0, 24, 2}
    }, npsa::Strategy::GaNpsa, 3);
    const auto& second = run.days.at(1);
    require(run.days.size() == 3, "final settlement at 48");
    for (int i = 0; i < 3; ++i) {
        const auto& initial = run.days[0].timings[i];
        require(second.before[i] == npsa::OrderStatus::Processing, "all lines busy at 24");
        for (const auto& day : run.days) {
            require(day.timings[i].productionLine == initial.productionLine, "frozen line");
            requireNear(day.timings[i].startTime, 0, "frozen start");
            requireNear(day.timings[i].completionTime, 26, "frozen completion");
        }
    }
    requireNear(second.timings[3].startTime, 28, "all lines occupied then switch product");
    requireNear(run.actual.laborCost, 2700, "three full days plus three partial blocks");
    requireNear(run.actual.penalty, 150, "new order already due, penalty once");
    requireNear(run.actual.profit, 25150, "four orders settled exactly once");
    require(run.days.back().convergence.empty(), "no solver on completed day");
}

void testBacklogAtEight() {
    const npsa::Config config;
    const npsa::RollingScheduler scheduler(config);
    const std::vector<npsa::Order> events{
        {10, 0, 1200, 15, 8, 0, 0, 24, 24},
        {20, 0, 1200, 15, 8, 0, 0, 24, 24},
        {30, 0, 1200, 15, 8, 0, 0, 24, 24},
        {40, 0, 1200, 15, 8, 0, 0, 96, 24},
        {55, 0, 1200, 15, 8, 1, 0, 48, 24},
        {57, 0, 1200, 15, 8, 2, 0, 48, 24},
        {59, 0, 1200, 15, 8, 24, 0, 48, 24}
    };
    for (const auto strategy : {npsa::Strategy::Greedy, npsa::Strategy::Ga,
                                npsa::Strategy::GreedyNpsa, npsa::Strategy::GaNpsa,
                                npsa::Strategy::RandomNpsa}) {
        const auto run = scheduler.run(events, strategy, 14);
        const auto& second = run.days.at(1);
        requireNear(run.days[0].timings[3].startTime, 24, "old plan starts at boundary");
        for (int i = 0; i < 3; ++i) {
            require(second.before[i] == npsa::OrderStatus::Completed, "08:00 completion frozen");
            require(second.timings[i].productionLine == run.days[0].timings[i].productionLine,
                    "completed line unchanged");
        }
        require(second.before[3] == npsa::OrderStatus::Scheduled, "08:00 start movable");
        requireNear(second.timings[3].startTime, 48, "urgent orders push backlog to day three");
        require(!run.days.at(2).convergence.empty(), "reschedule backlog without new orders");
        requireNear(run.actual.revenue, 126000, "backlog billed only once");
        requireNear(run.actual.penalty, 0, "deadlines preserved");
        requireNear(run.actual.laborCost, 5600, "seven actual 24-hour shifts");
    }
}

void testFixedPlan() {
    npsa::Config config;
    const npsa::RollingScheduler scheduler(config);
    std::vector<npsa::Order> events;
    for (int i = 0; i < 7; ++i) {
        events.push_back({i, 0, 1200, 15, 8, i < 4 ? 0.0 : 1.0, 0,
                          i < 3 ? 24.0 : i == 3 ? 96.0 : 48.0, 24});
    }
    const auto fixed = scheduler.run(events, npsa::Strategy::Ga, 14, npsa::PlanPolicy::Fixed);
    require(fixed.days[0].timings.size() == 4, "no lookahead");
    const auto& day = fixed.days[1];
    requireNear(day.timings[3].startTime, 24, "fixed preserves prior backlog");
    require(day.timings[3].productionLine == fixed.days[0].timings[3].productionLine, "fixed line");
    require(fixed.actual.lateOrderCount == 1, "fixed backlog delays one urgent order");
    requireNear(fixed.actual.laborCost, 5600, "fixed accounting");

    // 对同一批订单分别运行两种策略，首日排程一致。次日只有滚动策略可以给紧急单让位。
    const auto rolling = scheduler.run(events, npsa::Strategy::Ga, 14, npsa::PlanPolicy::Rolling);
    for (int i = 0; i < 4; ++i) {
        const auto& a = fixed.days.front().timings[i];
        const auto& b = rolling.days.front().timings[i];
        require(a.productionLine == b.productionLine, "paired first day line");
        requireNear(a.startTime, b.startTime, "paired first day start");
    }
    requireNear(rolling.days[1].timings[3].startTime, 48, "rolling makes room for urgent orders");
    requireNear(fixed.days[1].timings[3].startTime, 24, "rolling cannot mutate fixed plan");
    requireNear(rolling.actual.profit - fixed.actual.profit, 1800, "one late penalty avoided");

    npsa::SchedulingState state;
    state.currentTime = 24;
    state.lines[0] = {34, 0, -1};
    state.committed = {{0,24,25},{0,32,34}};
    const npsa::ScheduleEvaluator evaluator(config, state);
    npsa::Schedule plan;
    plan.lines[0].push_back(0);
    const auto eval = evaluator.evaluate(plan, {{0,0,50,15,8,0,24,48,1}});
    requireNear(eval.orderTimings[0].startTime, 34, "append after last commitment");
    requireNear(eval.laborCost, 100, "gaps in fixed plan excluded from wages");
}

void testDynamicData() {
    const npsa::Config config;
    const auto orders = npsa::DataGenerator::generateDynamicOrders(config, 42);
    std::array<int, 5> batches{};
    for (const auto& order : orders) {
        const auto day = std::max(0, static_cast<int>(std::ceil(order.arrivalTime / 24)));
        ++batches.at(day);
        requireNear(order.releaseTime, day * 24, "arrival determines daily release");
        require(order.dueTime > order.releaseTime && order.dueTime <= order.releaseTime + 72,
                "generated deadline one to three days after release");
        requireNear(std::fmod(order.dueTime, 24), 0, "08:00 deadline");
    }
    require(batches == std::array<int, 5>{5, 6, 8, 6, 5}, "30 contracts across five days");
    for (const auto count : {60, 90}) {
        auto scenario = config;
        scenario.orderCount = count;
        const auto events = npsa::DataGenerator::generateDynamicOrders(scenario, 20261207);
        batches.fill(0);
        std::array<int, 5> pieces{};
        for (const auto& order : events) {
            const int day = static_cast<int>(order.releaseTime / 24);
            ++batches.at(day);
            pieces.at(day) += order.quantity;
            require(order.quantity >= 50 && order.quantity <= 300, "contract size in pieces");
            requireNear(order.processingTime, order.quantity / 50.0, "hours based on pieces");
            const double sinceOpening = order.arrivalTime - (order.releaseTime - 24);
            require(sinceOpening > 0 && sinceOpening <= 12, "arrive during prior business day");
        }
        if (count == 60) {
            require(batches == std::array<int, 5>{11, 12, 16, 12, 9}, "medium demand");
        } else {
            require(batches == std::array<int, 5>{16, 18, 24, 18, 14}, "midweek replenishment");
            require(pieces[2] > 3 * 24 * 50, "peak day exceeds three-line capacity in this case");
        }
    }
}

void testInvalidAndIdleDays() {
    const npsa::RollingScheduler scheduler(npsa::Config{});
    const auto strategy = npsa::Strategy::Greedy;
    const npsa::Order later{5, 1, 100, 15, 8, 49, 0, 96, 2};
    const auto delayed = scheduler.run({later}, strategy, 5);
    for (int i = 0; i < 3; ++i) {
        require(delayed.days.at(i).convergence.empty() && delayed.days[i].timings.empty(),
                "no solver calls or leaked orders on idle days");
    }
    requireNear(delayed.actual.orderTimings[0].startTime, 72, "first arrival after idle days");
    require(scheduler.run({}, strategy, 5).days.empty(), "empty simulation terminates");
    auto invalid = later;
    invalid.dueTime = std::numeric_limits<double>::quiet_NaN();
    for (const auto& events : std::vector<std::vector<npsa::Order>>{{later, later}, {invalid}}) {
        bool rejected = false;
        try {
            static_cast<void>(scheduler.run(events, strategy, 5));
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        require(rejected, "duplicate contracts and invalid deadlines rejected");
    }
}

}  // namespace

int main() {
    testManualEvaluation();
    testResumedLine();
    testExecutedProfit();
    testDataGeneration();
    testOxAndInitializers();
    testNeighborhoodAndNpsa();
    testArrivalIsolation();
    testFrozenOrders();
    testBacklogAtEight();
    testFixedPlan();
    testDynamicData();
    testInvalidAndIdleDays();
    std::cout << "All tests passed.\n";
    return 0;
}
