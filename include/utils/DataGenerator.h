#pragma once

#include <cstdint>
#include <vector>

#include "model/Config.h"
#include "model/Order.h"

namespace npsa {

class DataGenerator {
public:
    [[nodiscard]] static std::vector<Order> generateDynamicOrders(
        const Config& config,
        std::uint32_t seed);

    [[nodiscard]] static std::vector<Order> generateOrders(
        const Config& config,
        std::uint32_t seed);

    [[nodiscard]] static std::vector<Order> generateNormalQuantityOrders(
        const Config& config,
        std::uint32_t seed,
        double quantityMean,
        double quantityStandardDeviation);
};

}  // namespace npsa
