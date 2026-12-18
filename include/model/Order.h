#pragma once

namespace npsa {

// 一笔订单对应一种产品，由一条生产线连续加工。
struct Order {
    int id{};  // 订单池中保留原始合同编号，本轮求解副本改用从 0 开始的局部下标。
    int productType{};  // 产品类型，对应 Config::products 的下标，决定是否需要换产。
    int quantity{};  // 合同约定的生产件数。
    double unitSalePrice{};  // 合同售价（元/件），用于计算收入和逾期罚款。
    double unitProductionCost{};  // 生产成本（元/件），人工工资另计。
    // 以下时间均以小时为单位。首日 08:00 为 0，负数表示在首次排产前已经到达。
    double arrivalTime{};  // 实际接单时刻，决定订单在哪一轮进入订单池。
    double releaseTime{};  // 允许开工的最早时刻，动态调度按接单时间向上对齐到排产点。
    double dueTime{};  // 固定合同交期，恰在此时完工算按期，重排不延长交期。
    double processingTime{};  // 连续加工时长（小时），由件数除以生产速度得到，不含等待。
};

}  // namespace npsa
