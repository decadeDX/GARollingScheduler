#include "evaluator/ScheduleEvaluator.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_map>

namespace npsa {
namespace {

constexpr double kEpsilon = 1e-9;

}  // namespace

ScheduleEvaluator::ScheduleEvaluator(const Config& config) : config_(config) {}

EvaluationResult ScheduleEvaluator::evaluate(
    const Schedule& schedule,
    const std::vector<Order>& orders) const {
    return evaluateImpl(schedule, orders, true);
}

EvaluationResult ScheduleEvaluator::evaluatePartial(
    const Schedule& schedule,
    const std::vector<Order>& orders) const {
    return evaluateImpl(schedule, orders, false);
}

bool ScheduleEvaluator::isValid(
    const Schedule& schedule,
    const std::size_t orderCount,
    const bool requireAllOrders) const {
    std::vector<int> occurrences(orderCount, 0);
    std::size_t scheduledCount = 0;
    for (const auto& line : schedule.lines) {
        for (const int orderId : line) {
            if (orderId < 0 || static_cast<std::size_t>(orderId) >= orderCount) {
                return false;
            }
            if (++occurrences[orderId] > 1) {
                return false;
            }
            ++scheduledCount;
        }
    }
    return !requireAllOrders || scheduledCount == orderCount;
}

EvaluationResult ScheduleEvaluator::evaluateImpl(
    const Schedule& schedule,
    const std::vector<Order>& orders,
    const bool requireAllOrders) const {
    if (!isValid(schedule, orders.size(), requireAllOrders)) {
        throw std::invalid_argument("Schedule contains an invalid, duplicate, or missing order");
    }

    EvaluationResult result;
    result.orderTimings.resize(orders.size());
    std::vector<ProcessingInterval> processingIntervals;

    for (int lineIndex = 0; lineIndex < Schedule::kLineCount; ++lineIndex) {
        double previousCompletion = 0.0;
        int previousProduct = -1;
        for (const int orderId : schedule.lines[lineIndex]) {
            const auto& order = orders[orderId];
            double startTime = std::max(previousCompletion, order.releaseTime);

            /*
             * 首个订单无需产品切换；后续仅在产品类型变化时等待到全局四小时边界。
             * 等待时间不属于实际加工时间，因此不会进入生产线负载和工资计算。
             */
            if (previousProduct != -1 && previousProduct != order.productType) {
                startTime = alignToSwitchBoundary(startTime);
            }

            const double completionTime = startTime + order.processingTime;
            const bool isLate = completionTime > order.dueTime + kEpsilon;
            result.orderTimings[orderId] = {startTime, completionTime, isLate, lineIndex};
            result.lineLoads[lineIndex] += order.processingTime;
            processingIntervals.push_back({lineIndex, startTime, completionTime});

            const double orderAmount = order.quantity * order.unitSalePrice;
            result.revenue += orderAmount;
            result.productionCost += order.quantity * order.unitProductionCost;
            if (isLate) {
                ++result.lateOrderCount;
                result.penalty += orderAmount * config_.latePenaltyRate;
            }
            previousCompletion = completionTime;
            previousProduct = order.productType;
        }
    }

    result.laborCost = calculateLaborCost(processingIntervals, result.overtimeHours);
    result.profit = result.revenue - result.productionCost - result.laborCost - result.penalty;
    std::size_t scheduledCount = 0;
    for (const auto& line : schedule.lines) {
        scheduledCount += line.size();
    }
    result.lateOrderRate = scheduledCount == 0
        ? 0.0
        : static_cast<double>(result.lateOrderCount) / static_cast<double>(scheduledCount);
    return result;
}

double ScheduleEvaluator::alignToSwitchBoundary(const double time) const {
    return std::ceil((time - kEpsilon) / config_.switchBoundaryHours)
        * config_.switchBoundaryHours;
}

double ScheduleEvaluator::calculateLaborCost(
    const std::vector<ProcessingInterval>& processingIntervals,
    double& overtimeHours) const {
    /*
     * key = 生产线编号和计划自然日编号。跨越次日 8:00 的加工区间会被拆分，
     * 从而确保每条生产线、每个自然日分别按实际加工时长结算。
     */
    std::unordered_map<long long, double> dailyHours;
    for (const auto& interval : processingIntervals) {
        double cursor = interval.start;
        while (cursor < interval.end - kEpsilon) {
            const auto dayIndex = static_cast<long long>(std::floor(cursor / config_.hoursPerDay));
            const double dayEnd = (dayIndex + 1) * config_.hoursPerDay;
            const double segmentEnd = std::min(interval.end, dayEnd);
            const long long key = dayIndex * Schedule::kLineCount + interval.lineIndex;
            dailyHours[key] += segmentEnd - cursor;
            cursor = segmentEnd;
        }
    }

    double laborCost = 0.0;
    for (const auto& entry : dailyHours) {
        const double hours = entry.second;
        const int blocks = static_cast<int>(std::ceil((hours - kEpsilon) / config_.wageBlockHours));
        const int normalBlocks = std::min(
            blocks,
            static_cast<int>(config_.normalHoursPerDay / config_.wageBlockHours));
        const int overtimeBlocks = std::max(0, blocks - normalBlocks);
        laborCost += normalBlocks * config_.normalWagePerBlock
            + overtimeBlocks * config_.overtimeWagePerBlock;
        overtimeHours += std::max(0.0, hours - config_.normalHoursPerDay);
    }
    return laborCost;
}

}  // namespace npsa
