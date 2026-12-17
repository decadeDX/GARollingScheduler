#pragma once

#include <cstdint>
#include <vector>

#include "model/Config.h"
#include "model/Order.h"

namespace npsa {

class DataGenerator {
public:
    // 动态场景按五个计划日分批释放订单，最后一批释放后仍可继续加工。
    [[nodiscard]] static std::vector<Order> generateDynamicOrders(
        const Config& config,
        std::uint32_t seed);

    // 常规静态实验用均匀分布抽取件数，订单分首日、次日两批释放。
    [[nodiscard]] static std::vector<Order> generateOrders(
        const Config& config,
        std::uint32_t seed);

    // 批量数据集使用截断正态分布生成整数件数。动态场景复用件数和产品类型后重新设置时间。
    [[nodiscard]] static std::vector<Order> generateNormalQuantityOrders(
        const Config& config,
        std::uint32_t seed,
        double quantityMean,
        double quantityStandardDeviation);
};

}  // namespace npsa
