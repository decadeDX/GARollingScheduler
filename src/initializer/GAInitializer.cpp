#include "initializer/GAInitializer.h"

#include <algorithm>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace npsa {

GAInitializer::GAInitializer(
    const Config& config,
    const ScheduleEvaluator& evaluator)
    : config_(config), evaluator_(evaluator) {}

Schedule GAInitializer::generate(
    const std::vector<Order>& orders,
    const std::uint32_t seed,
    std::vector<GenerationFitness>* history) const {
    if (history) {
        history->clear();
    }
    if (orders.empty()) {
        return {};
    }
    if (config_.gaPopulationSize == 0 || config_.gaEliteCount >= config_.gaPopulationSize) {
        throw std::invalid_argument("GA population and elite settings are invalid");
    }

    // 同一次求解的初始化、选择、交叉和变异共用随机数生成器，便于用同一种子复现实验。
    std::mt19937 random(seed);
    std::uniform_real_distribution<double> probability(0.0, 1.0);
    std::vector<Individual> population;
    population.reserve(config_.gaPopulationSize);
    for (std::size_t index = 0; index < config_.gaPopulationSize; ++index) {
        auto individual = createRandomIndividual(orders.size(), random);
        evaluate(individual, orders);
        population.push_back(std::move(individual));
    }

    // 第 0 代为初始种群。只读取已有适应度，不增加评价次数或消耗随机数。
    const auto record = [&]() {
        if (history) {
            double best = population.front().fitness, sum = 0;
            for (const auto& member : population) {
                best = std::max(best, member.fitness);
                sum += member.fitness;
            }
            history->push_back({best, sum / population.size()});
        }
    };
    record();
    for (int generation = 0; generation < config_.gaGenerations; ++generation) {
        // 按利润降序排列，前几个精英直接复制到下一代，避免最优方案在交叉或变异中丢失。
        std::sort(population.begin(), population.end(), [](const auto& left, const auto& right) {
            return left.fitness > right.fitness;
        });

        std::vector<Individual> nextPopulation;
        nextPopulation.reserve(config_.gaPopulationSize);
        for (std::size_t elite = 0; elite < config_.gaEliteCount; ++elite) {
            nextPopulation.push_back(population[elite]);
        }

        while (nextPopulation.size() < config_.gaPopulationSize) {
            // 独立选出两个父代，允许同一个体两次获胜。先复制父代，未触发交叉时仍可继续变异。
            const auto& firstParent = tournamentSelect(population, random);
            const auto& secondParent = tournamentSelect(population, random);
            Individual firstChild = firstParent;
            Individual secondChild = secondParent;

            // 一次抽样决定这对父代是否同时进行排列层顺序交叉和分配层均匀交叉。
            if (probability(random) < config_.gaCrossoverProbability) {
                auto [firstPermutation, secondPermutation] = orderCrossover(
                    firstParent.permutation,
                    secondParent.permutation,
                    random);
                firstChild.permutation = std::move(firstPermutation);
                secondChild.permutation = std::move(secondPermutation);

                /*
                 * 分配层按订单ID进行均匀交叉，与排列层的染色体位置相互独立。
                 */
                std::bernoulli_distribution chooseFirst(0.5);
                for (std::size_t orderId = 0; orderId < firstChild.assignment.size(); ++orderId) {
                    if (chooseFirst(random)) {
                        firstChild.assignment[orderId] = firstParent.assignment[orderId];
                        secondChild.assignment[orderId] = secondParent.assignment[orderId];
                    } else {
                        firstChild.assignment[orderId] = secondParent.assignment[orderId];
                        secondChild.assignment[orderId] = firstParent.assignment[orderId];
                    }
                }
            }

            // 每个子代分别抽取两次概率，因此调整订单顺序和改派产线可以同时发生。
            if (probability(random) < config_.gaPermutationMutationProbability) {
                mutatePermutation(firstChild.permutation, random);
            }
            if (probability(random) < config_.gaAssignmentMutationProbability) {
                mutateAssignment(firstChild.assignment, random);
            }
            evaluate(firstChild, orders);
            nextPopulation.push_back(std::move(firstChild));

            if (nextPopulation.size() < config_.gaPopulationSize) {
                if (probability(random) < config_.gaPermutationMutationProbability) {
                    mutatePermutation(secondChild.permutation, random);
                }
                if (probability(random) < config_.gaAssignmentMutationProbability) {
                    mutateAssignment(secondChild.assignment, random);
                }
                evaluate(secondChild, orders);
                nextPopulation.push_back(std::move(secondChild));
            }
        }
        population = std::move(nextPopulation);
        record();
    }

    // 最后一代刚刚组装完成，尚未排序，需要重新找出利润最高的个体。
    const auto best = std::max_element(
        population.begin(),
        population.end(),
        [](const auto& left, const auto& right) { return left.fitness < right.fitness; });
    return decode(*best);
}

std::pair<std::vector<int>, std::vector<int>> GAInitializer::orderCrossover(
    const std::vector<int>& firstParent,
    const std::vector<int>& secondParent,
    std::mt19937& random) {
    if (firstParent.size() != secondParent.size()) {
        throw std::invalid_argument("OX parents must have the same size");
    }
    if (firstParent.size() < 2) {
        return {firstParent, secondParent};
    }

    std::uniform_int_distribution<std::size_t> indexDistribution(0, firstParent.size() - 1);
    std::size_t cutStart = indexDistribution(random);
    std::size_t cutEnd = indexDistribution(random);
    if (cutStart > cutEnd) {
        std::swap(cutStart, cutEnd);
    }

    // 顺序交叉（OX）先原位保留一个父代的闭区间 [cutStart, cutEnd]，用 used 标记已继承的订单。
    const auto buildChild = [&](const std::vector<int>& segmentParent,
                                const std::vector<int>& fillParent) {
        std::vector<int> child(segmentParent.size(), -1);
        std::vector<bool> used(segmentParent.size(), false);
        for (std::size_t index = cutStart; index <= cutEnd; ++index) {
            child[index] = segmentParent[index];
            used[segmentParent[index]] = true;
        }

        // 从右切点之后循环读取另一父代，跳过重复订单，依次填满空位，确保每单恰好出现一次。
        std::size_t childPosition = (cutEnd + 1) % child.size();
        for (std::size_t offset = 1; offset <= fillParent.size(); ++offset) {
            const int orderId = fillParent[(cutEnd + offset) % fillParent.size()];
            if (used[orderId]) {
                continue;
            }
            while (child[childPosition] != -1) {
                childPosition = (childPosition + 1) % child.size();
            }
            child[childPosition] = orderId;
            used[orderId] = true;
        }
        return child;
    };

    return {buildChild(firstParent, secondParent), buildChild(secondParent, firstParent)};
}

GAInitializer::Individual GAInitializer::createRandomIndividual(
    const std::size_t orderCount,
    std::mt19937& random) const {
    Individual individual;
    // 先打乱连续订单编号得到排列，再为每个编号独立随机指定一条产线。
    individual.permutation.resize(orderCount);
    std::iota(individual.permutation.begin(), individual.permutation.end(), 0);
    std::shuffle(individual.permutation.begin(), individual.permutation.end(), random);

    std::uniform_int_distribution<int> lineDistribution(0, Schedule::kLineCount - 1);
    individual.assignment.resize(orderCount);
    for (auto& lineIndex : individual.assignment) {
        lineIndex = lineDistribution(random);
    }
    return individual;
}

// 例：排列 [2, 0, 1]、分配 [0, 1, 0] 解码为第 0 线加工 2 → 0，第 1 线加工 1，第 2 线空闲。
Schedule GAInitializer::decode(const Individual& individual) const {
    Schedule schedule;
    for (const int orderId : individual.permutation) {
        schedule.lines[individual.assignment[orderId]].push_back(orderId);
    }
    return schedule;
}

// 锦标赛每次有放回抽取若干个体，只比较预测利润的大小。利润接近时仍可按优劣选出父代。
const GAInitializer::Individual& GAInitializer::tournamentSelect(
    const std::vector<Individual>& population,
    std::mt19937& random) const {
    std::uniform_int_distribution<std::size_t> indexDistribution(0, population.size() - 1);
    const Individual* best = nullptr;
    for (std::size_t attempt = 0; attempt < config_.gaTournamentSize; ++attempt) {
        const auto& candidate = population[indexDistribution(random)];
        if (best == nullptr || candidate.fitness > best->fitness) {
            best = &candidate;
        }
    }
    return *best;
}

void GAInitializer::evaluate(
    Individual& individual,
    const std::vector<Order>& orders) const {
    individual.fitness = evaluator_.evaluate(decode(individual), orders).profit;
}

void GAInitializer::mutatePermutation(
    std::vector<int>& permutation,
    std::mt19937& random) const {
    if (permutation.size() < 2) {
        return;
    }
    std::uniform_int_distribution<std::size_t> indexDistribution(0, permutation.size() - 1);
    const std::size_t first = indexDistribution(random);
    const std::size_t second = indexDistribution(random);
    if (first == second) {
        return;
    }
    // 等概率选择交换两个位置，或抽出一单插入新位置。两种操作均保留原有的产线分配。
    std::bernoulli_distribution useSwap(0.5);
    if (useSwap(random)) {
        std::swap(permutation[first], permutation[second]);
    } else {
        const int orderId = permutation[first];
        permutation.erase(permutation.begin() + static_cast<std::ptrdiff_t>(first));
        permutation.insert(permutation.begin() + static_cast<std::ptrdiff_t>(second), orderId);
    }
}

void GAInitializer::mutateAssignment(
    std::vector<int>& assignment,
    std::mt19937& random) const {
    if (assignment.empty()) {
        return;
    }
    std::uniform_int_distribution<std::size_t> orderDistribution(0, assignment.size() - 1);
    // 从非零偏移量中抽取一个，取模后必定转到另外一条产线。
    std::uniform_int_distribution<int> offsetDistribution(1, Schedule::kLineCount - 1);
    const std::size_t orderId = orderDistribution(random);
    assignment[orderId] = (assignment[orderId] + offsetDistribution(random)) % Schedule::kLineCount;
}

}  // namespace npsa
