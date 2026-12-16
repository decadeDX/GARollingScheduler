#pragma once

#include <array>
#include <cstddef>

#include "model/Product.h"

namespace npsa {

struct Config {
    static constexpr int kProductCount = 3;

    int orderCount{30};
    int minimumQuantity{50};
    int maximumQuantity{300};
    double switchBoundaryHours{4.0};
    double hoursPerDay{24.0};
    double normalHoursPerDay{8.0};
    double wageBlockHours{4.0};
    double normalWagePerBlock{100.0};
    double overtimeWagePerBlock{150.0};
    double latePenaltyRate{0.10};
    std::array<Product, kProductCount> products{{
        {0, 50.0, 8.0, 15.0},
        {1, 50.0, 8.0, 15.0},
        {2, 50.0, 8.0, 15.0},
    }};

    std::size_t gaPopulationSize{100};
    int gaGenerations{200};
    double gaCrossoverProbability{0.8};
    double gaPermutationMutationProbability{0.1};
    double gaAssignmentMutationProbability{0.1};
    std::size_t gaEliteCount{2};
    std::size_t gaTournamentSize{3};
};

}  // namespace npsa
