#pragma once

namespace npsa {

// 一笔订单只生产一种产品。数量以件计，单价和单位成本以元/件计。
struct Order {
    int id{};
    int productType{};
    int quantity{};
    double unitSalePrice{};
    double unitProductionCost{};
    // 以下时间均以小时为单位。首日 08:00 为 0，负数表示在首次排产前已经到达。
    // arrivalTime 是实际接单时刻，releaseTime 是最早可排产时刻，dueTime 是合同截止时刻。
    double arrivalTime{};
    double releaseTime{};
    double dueTime{};
    // 连续加工所需时长等于订单数量除以产线速度，不包含排队和换产等待。
    double processingTime{};
};

}  // namespace npsa
