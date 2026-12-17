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
    double overtimeHours{};  // 各线各计划日超出正常额度的实际加工小时数之和，未按块取整。
    std::array<double, Schedule::kLineCount> lineLoads{};
    std::vector<OrderTiming> orderTimings;
};

class ScheduleEvaluator {
public:
    explicit ScheduleEvaluator(const Config& config, SchedulingState state = {});

    // 仿真结束后，按每笔订单最终执行的起止时间结算全厂利润。
    [[nodiscard]] EvaluationResult settle(
        const std::vector<Order>& orders,
        const std::vector<OrderTiming>& executed) const;

    // 比较完整候选方案，要求本轮待排订单各出现一次。GA 使用返回的预测利润作为适应度。
    [[nodiscard]] EvaluationResult evaluate(
        const Schedule& schedule,
        const std::vector<Order>& orders) const;
    // 贪心算法逐步构造队列时，允许暂时遗漏尚未分配的订单。
    [[nodiscard]] EvaluationResult evaluatePartial(
        const Schedule& schedule,
        const std::vector<Order>& orders) const;
    [[nodiscard]] bool isValid(
        const Schedule& schedule,
        std::size_t orderCount,
        bool requireAllOrders = true) const;

private:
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
