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
    const std::uint32_t seed) const {
    if (orders.empty()) {
        return {};
    }
    if (config_.gaPopulationSize == 0 || config_.gaEliteCount >= config_.gaPopulationSize) {
        throw std::invalid_argument("GA population and elite settings are invalid");
    }

    std::mt19937 random(seed);
    std::uniform_real_distribution<double> probability(0.0, 1.0);
    std::vector<Individual> population;
    population.reserve(config_.gaPopulationSize);
    for (std::size_t index = 0; index < config_.gaPopulationSize; ++index) {
        auto individual = createRandomIndividual(orders.size(), random);
        evaluate(individual, orders);
        population.push_back(std::move(individual));
    }

    for (int generation = 0; generation < config_.gaGenerations; ++generation) {
        std::sort(population.begin(), population.end(), [](const auto& left, const auto& right) {
            return left.fitness > right.fitness;
        });

        std::vector<Individual> nextPopulation;
        nextPopulation.reserve(config_.gaPopulationSize);
        for (std::size_t elite = 0; elite < config_.gaEliteCount; ++elite) {
            nextPopulation.push_back(population[elite]);
        }

        while (nextPopulation.size() < config_.gaPopulationSize) {
            const auto& firstParent = tournamentSelect(population, random);
            const auto& secondParent = tournamentSelect(population, random);
            Individual firstChild = firstParent;
            Individual secondChild = secondParent;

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
    }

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

    const auto buildChild = [&](const std::vector<int>& segmentParent,
                                const std::vector<int>& fillParent) {
        std::vector<int> child(segmentParent.size(), -1);
        std::vector<bool> used(segmentParent.size(), false);
        for (std::size_t index = cutStart; index <= cutEnd; ++index) {
            child[index] = segmentParent[index];
            used[segmentParent[index]] = true;
        }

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

Schedule GAInitializer::decode(const Individual& individual) const {
    Schedule schedule;
    for (const int orderId : individual.permutation) {
        schedule.lines[individual.assignment[orderId]].push_back(orderId);
    }
    return schedule;
}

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
    std::uniform_int_distribution<int> offsetDistribution(1, Schedule::kLineCount - 1);
    const std::size_t orderId = orderDistribution(random);
    assignment[orderId] = (assignment[orderId] + offsetDistribution(random)) % Schedule::kLineCount;
}

}  // namespace npsa
