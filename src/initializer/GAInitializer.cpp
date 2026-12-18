#include "initializer/GAInitializer.h"

#include <algorithm>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace npsa {

// 借用本轮评价器，使不同染色体都按相同的产线占用、交期和成本规则评分。
GAInitializer::GAInitializer(
    const Config& config,
    const ScheduleEvaluator& evaluator)
    : config_(config), evaluator_(evaluator) {}

// 搜索本轮的分线与加工顺序。返回三条队列，开工和完工时刻由外层按最终队列推算。
Schedule GAInitializer::generate(
    const std::vector<Order>& orders,
    const std::uint32_t seed,
    std::vector<GenerationFitness>* history) const {
    // 1. 清空上次追踪数据。没有待排订单时不建群，也没有第 0 代记录。
    if (history) {
        history->clear();
    }
    if (orders.empty()) {
        return {};
    }
    // 精英占满种群会使交叉和变异没有位置产生新个体。
    if (config_.gaPopulationSize == 0 || config_.gaEliteCount >= config_.gaPopulationSize) {
        throw std::invalid_argument("GA population and elite settings are invalid");
    }

    // 2. 用本轮种子初始化随机种群。选择、交叉和变异沿用同一个随机数生成器。
    std::mt19937 random(seed);
    std::uniform_real_distribution<double> probability(0.0, 1.0);
    std::vector<Individual> population;
    population.reserve(config_.gaPopulationSize);
    for (std::size_t index = 0; index < config_.gaPopulationSize; ++index) {
        auto individual = createRandomIndividual(orders.size(), random);
        evaluate(individual, orders);
        population.push_back(std::move(individual));
    }

    // 3. 记录初始种群和后续各代的最高、平均利润。只读取已有适应度，不消耗随机数。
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
    // 4. 每次循环构造完整的新一代，父代种群在所有子代生成之前保持不变。
    for (int generation = 0; generation < config_.gaGenerations; ++generation) {
        // 按预测利润降序排列，排在最前的个体优先保留。
        std::sort(population.begin(), population.end(), [](const auto& left, const auto& right) {
            return left.fitness > right.fitness;
        });

        std::vector<Individual> nextPopulation;
        nextPopulation.reserve(config_.gaPopulationSize);
        // 先放精英，直接复用已算出的适应度，不参与本次交叉和变异。
        for (std::size_t elite = 0; elite < config_.gaEliteCount; ++elite) {
            nextPopulation.push_back(population[elite]);
        }

        while (nextPopulation.size() < config_.gaPopulationSize) {
            // 两次独立选择允许同一个体两次获胜。先复制父代，未触发交叉时仍可继续变异。
            // 锦标赛选择只从上一代抽取父代，新生成的子代要到下一轮才能参选。
            const auto& firstParent = tournamentSelect(population, random);
            const auto& secondParent = tournamentSelect(population, random);
            Individual firstChild = firstParent;
            Individual secondChild = secondParent;

            // 一次抽样决定这对父代是否同时进行排列层顺序交叉和分配层均匀交叉。
            if (probability(random) < config_.gaCrossoverProbability) {
                // 先重组读取顺序，订单换了位置后仍按原编号查找分配基因。
                auto [firstPermutation, secondPermutation] = orderCrossover(
                    firstParent.permutation,
                    secondParent.permutation,
                    random);
                firstChild.permutation = std::move(firstPermutation);
                secondChild.permutation = std::move(secondPermutation);

                /*
                 * 分配层按订单独立抛一次硬币，决定两个子代沿用还是互换父代的产线分配。
                 * 同一订单的两个子代互补继承，父代给出的两种分配都会保留。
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
            // 即使未触发交叉，子代也可能已变异，统一重新计算适应度。
            evaluate(firstChild, orders);
            nextPopulation.push_back(std::move(firstChild));

            // 剩余名额为奇数时，最后一对只需要一个子代，不再为第二个子代抽样或评分。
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
        // 整代替换后再统计。每代新评价的个体数等于种群规模减去精英数。
        population = std::move(nextPopulation);
        record();
    }

    // 5. 最后一代尚未排序，重新找出利润最高的个体。进化代数为 0 时直接从初始种群选取。
    const auto best = std::max_element(
        population.begin(),
        population.end(),
        [](const auto& left, const auto& right) { return left.fitness < right.fitness; });
    return decode(*best);
}


// 顺序交叉（OX）的前提是两个父代都是 0 到 n-1 的排列，每个订单下标各出现一次。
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

    // 允许两个切点重合，此时只保留一个位置。两个子代使用同一对切点。
    std::uniform_int_distribution<std::size_t> indexDistribution(0, firstParent.size() - 1);
    std::size_t cutStart = indexDistribution(random);
    std::size_t cutEnd = indexDistribution(random);
    if (cutStart > cutEnd) {
        std::swap(cutStart, cutEnd);
    }

    // 构造一个子代。原位保留 segmentParent 的闭区间 [cutStart, cutEnd]，其余位置由 fillParent 补齐。
    const auto buildChild = [&](const std::vector<int>& segmentParent,
                                const std::vector<int>& fillParent) {
        // -1 标记尚未填入的排列位置，used 按订单下标标记是否已放入子代。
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

    // 互换片段来源和补位来源，构造另一个子代。
    return {buildChild(firstParent, secondParent), buildChild(secondParent, firstParent)};
}

// 分别随机生成两层基因。不同订单可分配给同一条线，因此允许出现空闲线。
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
// 按排列层顺序追加到各线队尾。不同产线之间的读取先后不会约束实际开工时间。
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
    // 抽样允许重复，适应度相同时保留先抽到的个体。
    for (std::size_t attempt = 0; attempt < config_.gaTournamentSize; ++attempt) {
        const auto& candidate = population[indexDistribution(random)];
        if (best == nullptr || candidate.fitness > best->fitness) {
            best = &candidate;
        }
    }
    return *best;
}

// 评估整个排程。分线和顺序会影响换产等待、逾期与分块工资，最终以预测利润作为适应度。
void GAInitializer::evaluate(
    Individual& individual,
    const std::vector<Order>& orders) const {
    individual.fitness = evaluator_.evaluate(decode(individual), orders).profit;
}

// 排列层变异。抽到不同位置时等概率执行交换或移位，分配层保持不变。
void GAInitializer::mutatePermutation(
    std::vector<int>& permutation,
    std::mt19937& random) const {
    if (permutation.size() < 2) {
        return;
    }
    std::uniform_int_distribution<std::size_t> indexDistribution(0, permutation.size() - 1);
    const std::size_t first = indexDistribution(random);
    const std::size_t second = indexDistribution(random);
    // 两次抽中同一位置则本次变异无效果，不重新抽取。
    if (first == second) {
        return;
    }
    // 交换只改变两个位置，移位还会让中间一段订单依次移动一位。
    std::bernoulli_distribution useSwap(0.5);
    if (useSwap(random)) {
        std::swap(permutation[first], permutation[second]);
    } else {
        // second 是移动后的目标下标，因此先删除再插入，无需对向右移动额外减一。
        const int orderId = permutation[first];
        permutation.erase(permutation.begin() + static_cast<std::ptrdiff_t>(first));
        permutation.insert(permutation.begin() + static_cast<std::ptrdiff_t>(second), orderId);
    }
}

// 分配层变异。随机选一单并改派到另一条线，在线内的相对位置仍由排列层决定。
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
