#pragma once

namespace npsa {

// 生成订单时使用的产品参数。
struct Product {
    int id{};  // 产品类型编号，默认配置中与产品数组下标一致。
    double productionRate{};  // 每条线生产该产品的速度（件/小时），用于换算订单加工时长。
    double unitProductionCost{};  // 每件产品的生产成本（元/件），不含另行结算的工资。
    double unitSalePrice{};  // 产品销售单价（元/件），下单时写入合同。
};

}  // namespace npsa
