#include "evaluator/ScheduleEvaluator.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_map>

namespace npsa {
namespace {

constexpr double kEpsilon = 1e-9;

}  // namespace

// 每轮求解保存一份现场快照，多次评价候选方案时不会推进仿真时钟。
ScheduleEvaluator::ScheduleEvaluator(const Config& config, const SchedulingState state)
    : config_(config), state_(state) {}

// GA 和 N-PSA 比较完整排程，任何漏单都应使评价失败。
EvaluationResult ScheduleEvaluator::evaluate(
    const Schedule& schedule,
    const std::vector<Order>& orders) const {
    return evaluateImpl(schedule, orders, true);
}

// 贪心算法逐单构造排程，当前尚未选中的订单暂不参与收入、工资和延期率计算。
EvaluationResult ScheduleEvaluator::evaluatePartial(
    const Schedule& schedule,
    const std::vector<Order>& orders) const {
    return evaluateImpl(schedule, orders, false);
}

// 按本轮订单下标统计出现次数。编号有效且无重复时，用总数即可判断是否覆盖全部订单。
bool ScheduleEvaluator::isValid(
    const Schedule& schedule,
    const std::size_t orderCount,
    const bool requireAllOrders) const {
    // 完整排程必须覆盖每一单，部分排程仅允许缺单，两者都禁止越界或重复。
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

// 将有序队列转换为各单的执行区间和预测利润，供不同求解算法比较。
EvaluationResult ScheduleEvaluator::evaluateImpl(
    const Schedule& schedule,
    const std::vector<Order>& orders,
    const bool requireAllOrders) const {
    // 1. 在用订单编号访问数组前，先按完整或部分排程的要求校验队列。
    if (!isValid(schedule, orders.size(), requireAllOrders)) {
        throw std::invalid_argument("Schedule contains an invalid, duplicate, or missing order");
    }

    EvaluationResult result;
    // 结果始终按输入订单下标索引，便于从局部排程写回订单池。
    result.orderTimings.resize(orders.size());
    // 2. 固定计划逐段带入承诺的剩余工时。复制后再追加候选区间，避免影响下一次评价。
    auto processingIntervals = state_.committed;
    for (const auto& interval : processingIntervals) {
        result.lineLoads[interval.lineIndex] += interval.end - interval.start;
    }

    // 3. 三条线独立推进。空闲线不能早于当前调度点开工，忙碌线要等已保留队列结束。
    for (int lineIndex = 0; lineIndex < Schedule::kLineCount; ++lineIndex) {
        const auto& line = state_.lines[lineIndex];
        double previousCompletion = std::max(state_.currentTime, line.availableTime);
        int previousProduct = line.previousProduct;
        // 滚动调度只带入在制单从本轮 08:00 起的剩余工时。固定计划已在 committed 中记录。
        // 在制单的收入、生产成本和罚款已由原计划确定，不参与本轮候选方案的比较。
        if (state_.committed.empty() && line.processingOrderId != -1 && previousCompletion > state_.currentTime) {
            processingIntervals.push_back({lineIndex, state_.currentTime, previousCompletion});
            result.lineLoads[lineIndex] += previousCompletion - state_.currentTime;
        }
        // 4. 沿当前产线的队列依次推算，上一单的完工时间和产品类型约束下一单。
        for (const int orderId : schedule.lines[lineIndex]) {
            const auto& order = orders[orderId];
            // 按队列尽早开工，既要等上一单结束，也要等本单达到可排产时刻。
            double startTime = std::max(previousCompletion, order.releaseTime);

            /*
             * 无前序产品时无需切换；跨日也要根据前序产品判断是否等待四小时边界。
             * 等待时间不属于实际加工时间，因此不会进入生产线负载和工资计算。
             */
            if (previousProduct != -1 && previousProduct != order.productType) {
                startTime = alignToSwitchBoundary(startTime);
            }

            const double completionTime = startTime + order.processingTime;
            // 恰在合同截止时刻完工算按期交货，容差用于消除小时数相加产生的舍入误差。
            const bool isLate = completionTime > order.dueTime + kEpsilon;
            result.orderTimings[orderId] = {startTime, completionTime, isLate, lineIndex};
            accountOrder(result, order, result.orderTimings[orderId]);
            processingIntervals.push_back({lineIndex, startTime, completionTime});
            previousCompletion = completionTime;
            previousProduct = order.productType;
        }
    }

    // 5. 部分排程只用已排订单数计算延期率，不能直接用输入订单总数。
    std::size_t scheduledCount = 0;
    for (const auto& line : schedule.lines) {
        scheduledCount += line.size();
    }
    finalize(result, processingIntervals, scheduledCount);
    return result;
}

// 按订单池下标匹配最终执行记录，直接使用已执行的起止时间，避免从零重新排产。
EvaluationResult ScheduleEvaluator::settle(
    const std::vector<Order>& orders,
    const std::vector<OrderTiming>& executed) const {
    if (orders.size() != executed.size()) {
        throw std::invalid_argument("Missing execution records");
    }
    EvaluationResult result;
    result.orderTimings = executed;
    std::vector<ProcessingInterval> intervals;
    for (std::size_t i = 0; i < orders.size(); ++i) {
        auto& timing = result.orderTimings[i];
        if (timing.productionLine < 0 || timing.productionLine >= Schedule::kLineCount) {
            throw std::invalid_argument("Order has no valid execution line");
        }
        // 按原合同交期复核延期，避免沿用历史快照中的预测标记。
        timing.late = timing.completionTime > orders[i].dueTime + kEpsilon;
        accountOrder(result, orders[i], timing);
        intervals.push_back({timing.productionLine, timing.startTime, timing.completionTime});
    }
    finalize(result, intervals, orders.size());
    return result;
}

// 核算一笔订单。先累计工时与合同金额，工资留到同线同日的工时合并后计算。
void ScheduleEvaluator::accountOrder(
    EvaluationResult& result, const Order& order, const OrderTiming& timing) const {
    result.lineLoads[timing.productionLine] += order.processingTime;
    // 收入和生产成本按件数计算。延期订单仍获得销售收入，另按合同金额一次性扣罚。
    const double orderAmount = order.quantity * order.unitSalePrice;
    result.revenue += orderAmount;
    result.productionCost += order.quantity * order.unitProductionCost;
    if (timing.late) {
        ++result.lateOrderCount;
        result.penalty += orderAmount * config_.latePenaltyRate;
    }
}

// 扣除工资、生产成本和罚款，空排程的延期率约定为 0。
void ScheduleEvaluator::finalize(
    EvaluationResult& result, const std::vector<ProcessingInterval>& intervals,
    const std::size_t scheduledCount) const {
    // 预测与最终结算共用同一套计薪规则。工资按线、按计划日汇总后才能从利润中扣除。
    result.laborCost = calculateLaborCost(intervals, result.overtimeHours);
    result.profit = result.revenue - result.productionCost - result.laborCost - result.penalty;
    result.lateOrderRate = scheduledCount == 0
        ? 0.0
        : static_cast<double>(result.lateOrderCount) / static_cast<double>(scheduledCount);
}

// 换产边界从首日 08:00 起算。先减去容差，避免恰在边界时误等一个周期。
double ScheduleEvaluator::alignToSwitchBoundary(const double time) const {
    return std::ceil((time - kEpsilon) / config_.switchBoundaryHours)
        * config_.switchBoundaryHours;
}

// 返回总工资（元）。计薪按块向上取整，overtimeHours 只累计超出正常额度的实际小时数。
double ScheduleEvaluator::calculateLaborCost(
    const std::vector<ProcessingInterval>& processingIntervals,
    double& overtimeHours) const {
    // 第一步：按“计划日、生产线”汇总实际加工小时数。输入只包含加工区间，空闲和换产等待不计薪。
    // 首日 08:00 为 0 h。例如 [22, 26) 表示次日 06:00 至 10:00，两个计划日各计 2 h。
    std::unordered_map<long long, double> dailyHours;
    for (const auto& interval : processingIntervals) {
        double cursor = interval.start;
        while (cursor < interval.end - kEpsilon) {
            const auto dayIndex = static_cast<long long>(std::floor(cursor / config_.hoursPerDay));
            const double dayEnd = (dayIndex + 1) * config_.hoursPerDay;
            // 本次最多累计到下一次 08:00。若订单尚未完成，下一轮继续累计剩余工时。
            const double segmentEnd = std::min(interval.end, dayEnd);
            // 同一天不同线使用不同键，避免把两条线的工时合并后共享正常工资额度。
            const long long key = dayIndex * Schedule::kLineCount + interval.lineIndex;
            dailyHours[key] += segmentEnd - cursor;
            cursor = segmentEnd;
        }
    }

    // 第二步：同一条线同一计划日只取整一次。例如上午和晚上各加工 2 h，合计只付 1 个正常块。
    double laborCost = 0.0;
    for (const auto& entry : dailyHours) {
        const double hours = entry.second;
        // 减去容差，避免浮点累加误差把恰好 4 h 的工时误算为 2 块。
        const int blocks = static_cast<int>(std::ceil((hours - kEpsilon) / config_.wageBlockHours));
        const int normalBlocks = std::min(
            blocks,
            static_cast<int>(config_.normalHoursPerDay / config_.wageBlockHours));
        const int overtimeBlocks = std::max(0, blocks - normalBlocks);
        laborCost += normalBlocks * config_.normalWagePerBlock
            + overtimeBlocks * config_.overtimeWagePerBlock;
        // 例如累计加工 10 h，应付 2 个正常块和 1 个加班块（350 元），实际加班仅 2 h。
        overtimeHours += std::max(0.0, hours - config_.normalHoursPerDay);
    }
    return laborCost;
}

}  // namespace npsa
