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

// 一代种群的统计值。history 的下标对应代数，0 表示初始种群。
struct GenerationFitness {
    double best;  // 本代最高预测利润（元），用于观察精英保留效果。
    double mean;  // 本代全部个体预测利润的算术平均值（元）。
};

// GA 将本轮待排订单编码成一组候选排程，返回预测利润最高的三条线队列。
class GAInitializer {
public:
    // 所有候选排程共用传入的配置与评价器，两者需在求解期间保持有效。
    GAInitializer(const Config& config, const ScheduleEvaluator& evaluator);

    // 用 seed 从随机种群开始搜索，返回末代预测利润最高的三线排程。
    // 传入 history 时先清空旧记录，再保存初始及各代统计。空订单返回空排程。
    [[nodiscard]] Schedule generate(
        const std::vector<Order>& orders,
        std::uint32_t seed,
        std::vector<GenerationFitness>* history = nullptr) const;

    // 对两个由 0 到 n-1 组成的等长排列执行顺序交叉（OX），返回两个完整子代排列。
    [[nodiscard]] static std::pair<std::vector<int>, std::vector<int>> orderCrossover(
        const std::vector<int>& firstParent,
        const std::vector<int>& secondParent,
        std::mt19937& random);

private:
    // 一个个体代表本轮全部待排订单的一份候选排程。
    struct Individual {
        std::vector<int> permutation;  // 按读取位置存放订单局部下标，每单出现一次。
        std::vector<int> assignment;  // 按订单局部下标存放目标产线下标，与排列位置无关。
        double fitness{};  // 解码后排程的预测利润（元），越大越优，变异后需重新评价。
    };

    // 打乱本轮订单下标并独立抽取产线，生成尚未评价的个体。
    [[nodiscard]] Individual createRandomIndividual(
        std::size_t orderCount,
        std::mt19937& random) const;
    // 依次读取排列层，按订单下标查询分配层，追加到对应产线队尾。
    [[nodiscard]] Schedule decode(const Individual& individual) const;
    // 有放回抽样，返回样本中利润最高的个体引用，调用期间种群须保持有效。
    [[nodiscard]] const Individual& tournamentSelect(
        const std::vector<Individual>& population,
        std::mt19937& random) const;
    // 按本轮订单和现场状态完整评价个体，将预测利润写回 fitness。
    void evaluate(Individual& individual, const std::vector<Order>& orders) const;
    // 交换两个位置或取出后重新插入，仅改变排列层。
    void mutatePermutation(std::vector<int>& permutation, std::mt19937& random) const;
    // 随机改派一笔订单，保留排列层中的相对次序。
    void mutateAssignment(std::vector<int>& assignment, std::mt19937& random) const;

    const Config& config_;  // 控制种群规模、进化代数和遗传操作的概率。
    const ScheduleEvaluator& evaluator_;  // 按同一轮的产线占用和计费规则计算适应度。
};

}  // namespace npsa
