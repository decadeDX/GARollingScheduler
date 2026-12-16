#pragma once

namespace npsa {

struct Order {
    int id{};
    int productType{};
    int quantity{};
    double unitSalePrice{};
    double unitProductionCost{};
    double arrivalTime{};
    double releaseTime{};
    double dueTime{};
    double processingTime{};
};

}  // namespace npsa
