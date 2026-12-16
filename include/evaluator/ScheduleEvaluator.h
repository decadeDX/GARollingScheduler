#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "model/Config.h"
#include "model/Order.h"
#include "model/Schedule.h"

namespace npsa {

struct OrderTiming {
    double startTime{};
    double completionTime{};
    bool late{};
    int productionLine{-1};
};

struct EvaluationResult {
    double revenue{};
    double productionCost{};
    double laborCost{};
    double penalty{};
    double profit{};
    int lateOrderCount{};
    double lateOrderRate{};
    double overtimeHours{};
    std::array<double, Schedule::kLineCount> lineLoads{};
    std::vector<OrderTiming> orderTimings;
};

class ScheduleEvaluator {
public:
    explicit ScheduleEvaluator(const Config& config);

    [[nodiscard]] EvaluationResult evaluate(
        const Schedule& schedule,
        const std::vector<Order>& orders) const;
    [[nodiscard]] EvaluationResult evaluatePartial(
        const Schedule& schedule,
        const std::vector<Order>& orders) const;
    [[nodiscard]] bool isValid(
        const Schedule& schedule,
        std::size_t orderCount,
        bool requireAllOrders = true) const;

private:
    struct ProcessingInterval {
        int lineIndex{};
        double start{};
        double end{};
    };

    [[nodiscard]] EvaluationResult evaluateImpl(
        const Schedule& schedule,
        const std::vector<Order>& orders,
        bool requireAllOrders) const;
    [[nodiscard]] double alignToSwitchBoundary(double time) const;
    [[nodiscard]] double calculateLaborCost(
        const std::vector<ProcessingInterval>& processingIntervals,
        double& overtimeHours) const;

    const Config& config_;
};

}  // namespace npsa
