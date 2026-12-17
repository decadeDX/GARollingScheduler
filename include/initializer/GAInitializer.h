#pragma once

#include <cstdint>
#include <random>
#include <utility>
#include <vector>

#include "evaluator/ScheduleEvaluator.h"
#include "model/Config.h"
#include "model/Order.h"
#include "model/Schedule.h"

namespace npsa {

struct GenerationFitness {
    double best;
    double mean;
};

// GA 将本轮待排订单编码成一组候选排程，返回预测利润最高的三条线队列。
class GAInitializer {
public:
    GAInitializer(const Config& config, const ScheduleEvaluator& evaluator);

    [[nodiscard]] Schedule generate(
        const std::vector<Order>& orders,
        std::uint32_t seed,
        std::vector<GenerationFitness>* history = nullptr) const;

    [[nodiscard]] static std::pair<std::vector<int>, std::vector<int>> orderCrossover(
        const std::vector<int>& firstParent,
        const std::vector<int>& secondParent,
        std::mt19937& random);

private:
    // 一个个体代表整厂的一份排程。permutation 按位置存订单编号，assignment 按订单编号存产线编号。
    // fitness 为解码后计算的预测利润（元），越大越好。
    struct Individual {
        std::vector<int> permutation;
        std::vector<int> assignment;
        double fitness{};
    };

    [[nodiscard]] Individual createRandomIndividual(
        std::size_t orderCount,
        std::mt19937& random) const;
    [[nodiscard]] Schedule decode(const Individual& individual) const;
    [[nodiscard]] const Individual& tournamentSelect(
        const std::vector<Individual>& population,
        std::mt19937& random) const;
    void evaluate(Individual& individual, const std::vector<Order>& orders) const;
    void mutatePermutation(std::vector<int>& permutation, std::mt19937& random) const;
    void mutateAssignment(std::vector<int>& assignment, std::mt19937& random) const;

    const Config& config_;
    const ScheduleEvaluator& evaluator_;
};

}  // namespace npsa
