#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "model/Config.h"
#include "model/Order.h"
#include "model/Schedule.h"
#include "model/SchedulingState.h"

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
    explicit ScheduleEvaluator(const Config& config, SchedulingState state = {});

    [[nodiscard]] EvaluationResult settle(
        const std::vector<Order>& orders,
        const std::vector<OrderTiming>& executed) const;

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
    void accountOrder(EvaluationResult& result, const Order& order, const OrderTiming& timing) const;
    void finalize(EvaluationResult& result, const std::vector<ProcessingInterval>& intervals,
                  std::size_t scheduledCount) const;
    [[nodiscard]] double alignToSwitchBoundary(double time) const;
    [[nodiscard]] double calculateLaborCost(
        const std::vector<ProcessingInterval>& processingIntervals,
        double& overtimeHours) const;

    const Config& config_;
    SchedulingState state_;
};

}  // namespace npsa
