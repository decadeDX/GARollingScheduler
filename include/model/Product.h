#pragma once

namespace npsa {

// 产品参数在生成订单时写入合同数据。生产速度为件/小时，成本和售价均为元/件。
struct Product {
    int id{};
    double productionRate{};
    double unitProductionCost{};
    double unitSalePrice{};
};

}  // namespace npsa
