#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "model/Config.h"
#include "model/Order.h"
#include "model/Schedule.h"
#include "model/SchedulingState.h"

namespace npsa {

// 订单在一条产线上的执行记录。时刻以首日 08:00 为 0，单位为小时。
struct OrderTiming {
    double startTime{};  // 满足释放、产线空闲和换产条件后的开工时刻。
    double completionTime{};  // 开工时刻加连续加工时长，恰在交期完工视为按期。
    bool late{};  // 完工时刻超过交期且超出浮点容差时为真。
    int productionLine{-1};  // 生产线下标，从 0 开始，-1 表示尚未排产。
};

// 一次候选排程的预测或一次全厂结算的结果。预测时锁定任务仅带入剩余工时。
struct EvaluationResult {
    double revenue{};  // 已核算订单的合同销售额合计（元），含逾期订单。
    double productionCost{};  // 按件数累计的生产成本（元），不含工资。
    double laborCost{};  // 按生产线和计划日分别分块计费的人工工资（元）。
    double penalty{};  // 所有逾期合同的一次性罚款总额（元）。
    double profit{};  // 收入扣除生产成本、工资与罚款后的余额（元），GA 最大化此值。
    int lateOrderCount{};  // 本次核算中超过合同交期的订单数。
    double lateOrderRate{};  // 延期订单占已核算订单的比例，范围为 0 到 1，空排程取 0。
    double overtimeHours{};  // 各线各计划日超出正常额度的实际加工小时数之和，未按块取整。
    std::array<double, Schedule::kLineCount> lineLoads{};  // 各线加工小时数，含带入的剩余工时，不含等待。
    std::vector<OrderTiming> orderTimings;  // 按输入订单下标保存执行记录，部分排程中未分配的订单保留默认值。
};

// 为同一调度点的候选队列推算生产时间，并与最终结算共用成本规则。
class ScheduleEvaluator {
public:
    // 保留现场状态副本，省略 state 时三条线从首日 08:00 起均可用。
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
    // 拒绝越界或重复的局部下标，requireAllOrders 为真时还要求覆盖全部订单。
    [[nodiscard]] bool isValid(
        const Schedule& schedule,
        std::size_t orderCount,
        bool requireAllOrders = true) const;

private:
    // 校验队列，沿各产线推算起止时间，再结合已锁定区间计算工资。
    [[nodiscard]] EvaluationResult evaluateImpl(
        const Schedule& schedule,
        const std::vector<Order>& orders,
        bool requireAllOrders) const;
    // 按加工时长累计产线负载，按合同件数计收入、生产成本和逾期罚款。
    void accountOrder(EvaluationResult& result, const Order& order, const OrderTiming& timing) const;
    // 汇总工资、利润和延期率，分母只包含本次核算的订单。
    void finalize(EvaluationResult& result, const std::vector<ProcessingInterval>& intervals,
                  std::size_t scheduledCount) const;
    // 把允许开工的时刻向上对齐到换产边界，恰好在边界可立即开工。
    [[nodiscard]] double alignToSwitchBoundary(double time) const;
    // 按产线和计划日汇总工时，返回分块工资（元），将实际加班小时累加到 overtimeHours。
    [[nodiscard]] double calculateLaborCost(
        const std::vector<ProcessingInterval>& processingIntervals,
        double& overtimeHours) const;

    const Config& config_;  // 各候选方案共用的换产间隔、计薪和罚款规则。
    SchedulingState state_;  // 本轮起点的产线占用快照，评价候选时保持不变。
};

}  // namespace npsa
