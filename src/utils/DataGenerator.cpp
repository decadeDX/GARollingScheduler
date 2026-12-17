#include "utils/DataGenerator.h"

#include <array>
#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>

namespace npsa {

std::vector<Order> DataGenerator::generateDynamicOrders(
    const Config& config,
    const std::uint32_t seed) {
    // 先生成产品类型和件数。下面用单独的随机序列重设三个时间字段，使订单分五天进入计划。
    auto orders = generateNormalQuantityOrders(config, seed, 175.0, 50.0);
    std::seed_seq sequence{seed, 1U};
    std::mt19937 random(sequence);
    std::uniform_int_distribution<int> dueDays(1, 3);
    std::uniform_int_distribution<int> arrivalMinute(1, 12 * 60);
    // 五日补货场景：90 单按 16、18、24、18、14 分批。累计取整避免丢单。
    constexpr std::array cumulative{16, 34, 58, 76, 90};
    int next = 0;
    for (std::size_t day = 0; day < cumulative.size(); ++day) {
        const int end = std::max(1, static_cast<int>(std::lround(
            static_cast<double>(config.orderCount) * cumulative[day] / cumulative.back())));
        for (; next < end; ++next) {
            auto& order = orders[next];
            // 每批订单在前一天 08:01 至 20:00 之间按分钟到达，次日 08:00 释放，交期为释放后 1～3 天的 08:00。
            order.releaseTime = day * config.hoursPerDay;
            order.arrivalTime = order.releaseTime - config.hoursPerDay + arrivalMinute(random) / 60.0;
            order.dueTime = order.releaseTime + dueDays(random) * config.hoursPerDay;
        }
    }
    return orders;
}

std::vector<Order> DataGenerator::generateOrders(
    const Config& config,
    const std::uint32_t seed) {
    if (config.orderCount <= 0) {
        throw std::invalid_argument("orderCount must be positive");
    }

    std::mt19937 random(seed);
    std::uniform_int_distribution<int> quantityDistribution(
        config.minimumQuantity,
        config.maximumQuantity);
    std::uniform_int_distribution<int> dueDayDistribution(1, 5);
    std::uniform_real_distribution<double> beforePlanDistribution(-8.0, 0.0);
    std::uniform_real_distribution<double> afterPlanDistribution(0.01, 16.0);

    std::vector<int> productTypes(config.orderCount);
    for (int index = 0; index < config.orderCount; ++index) {
        productTypes[index] = index % Config::kProductCount;
    }
    std::shuffle(productTypes.begin(), productTypes.end(), random);

    std::vector<Order> orders;
    orders.reserve(config.orderCount);
    for (int id = 0; id < config.orderCount; ++id) {
        const int productType = productTypes[id];
        const auto& product = config.products[productType];
        const int quantity = quantityDistribution(random);

        /*
         * 固定让一半订单在首日 8:00 前（或恰好到达），另一半在 8:00 后到达，
         * 以保证数据同时覆盖当日计划和次日统一排产两类释放时间。
         */
        const double arrivalTime = id < config.orderCount / 2
            ? beforePlanDistribution(random)
            : afterPlanDistribution(random);
        const double releaseTime = arrivalTime <= 0.0 ? 0.0 : config.hoursPerDay;
        orders.push_back({
            id,
            productType,
            quantity,
            product.unitSalePrice,
            product.unitProductionCost,
            arrivalTime,
            releaseTime,
            dueDayDistribution(random) * config.hoursPerDay,
            quantity / product.productionRate,
        });
    }
    return orders;
}

std::vector<Order> DataGenerator::generateNormalQuantityOrders(
    const Config& config,
    const std::uint32_t seed,
    const double quantityMean,
    const double quantityStandardDeviation) {
    if (config.orderCount <= 0) {
        throw std::invalid_argument("orderCount must be positive");
    }
    if (quantityStandardDeviation <= 0.0) {
        throw std::invalid_argument("quantityStandardDeviation must be positive");
    }

    std::mt19937 random(seed);
    std::normal_distribution<double> quantityDistribution(
        quantityMean,
        quantityStandardDeviation);
    std::uniform_real_distribution<double> beforePlanDistribution(-8.0, -0.01);
    std::uniform_real_distribution<double> afterPlanDistribution(0.01, 23.99);

    // 循环填充分配各类产品和交期，再分别打乱。订单数能被 3 整除时，三类产品的订单数量相同。
    std::vector<int> productTypes(config.orderCount);
    std::vector<int> dueDays(config.orderCount);
    for (int index = 0; index < config.orderCount; ++index) {
        productTypes[index] = index % Config::kProductCount;
        dueDays[index] = index % 5 + 1;
    }
    std::shuffle(productTypes.begin(), productTypes.end(), random);
    std::shuffle(dueDays.begin(), dueDays.end(), random);

    std::vector<Order> orders;
    orders.reserve(config.orderCount);
    for (int id = 0; id < config.orderCount; ++id) {
        int quantity = 0;
        // 先四舍五入到整数件，超出允许范围就重抽，避免把越界样本全部堆到上下限。
        do {
            quantity = static_cast<int>(std::lround(quantityDistribution(random)));
        } while (quantity < config.minimumQuantity || quantity > config.maximumQuantity);

        const int productType = productTypes[id];
        const auto& product = config.products[productType];

        /*
         * 每组固定覆盖三类到达边界：首日8:00前、恰好8:00、首日8:00后。
         * 截止日期1至5天各出现相同次数，避免单个小数据集遗漏某类紧迫程度。
         */
        double arrivalTime = 0.0;
        if (id > 0 && id < config.orderCount / 2) {
            arrivalTime = beforePlanDistribution(random);
        } else if (id >= config.orderCount / 2) {
            arrivalTime = afterPlanDistribution(random);
        }
        const double releaseTime = arrivalTime <= 0.0 ? 0.0 : config.hoursPerDay;

        orders.push_back({
            id,
            productType,
            quantity,
            product.unitSalePrice,
            product.unitProductionCost,
            arrivalTime,
            releaseTime,
            dueDays[id] * config.hoursPerDay,
            quantity / product.productionRate,
        });
    }
    return orders;
}

}  // namespace npsa
