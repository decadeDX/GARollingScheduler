#pragma once

#include <array>
#include <cstddef>

#include "model/Product.h"

namespace npsa {

// 生产与算法的默认参数。订单生成、排程评价和优化过程共用这份配置。
struct Config {
    static constexpr int kProductCount = 3;  // 可生产的产品种类数，与生产线数量独立。

    int orderCount{30};  // 一次实验生成的订单总数，每轮实际待排数量由调度器确定。
    int minimumQuantity{50};  // 单笔订单件数下限，含边界。
    int maximumQuantity{300};  // 单笔订单件数上限，含边界。
    double switchBoundaryHours{4.0};  // 从首日 08:00 起，每隔 4 小时允许换产。
    double hoursPerDay{24.0};         // 一个计划日从当日 08:00 到次日 08:00。
    double normalHoursPerDay{8.0};  // 每条线每个计划日可按正常工资计费的小时数。
    double wageBlockHours{4.0};  // 每个计薪块的小时数，同一条线当天工时合并后向上取整。
    double normalWagePerBlock{100.0};  // 正常工时单价（元/块）。
    double overtimeWagePerBlock{150.0};  // 超出正常额度的工时单价（元/块）。
    double latePenaltyRate{0.10};  // 逾期一次性扣除的合同销售额比例，与延期天数无关。
    // 按产品类型下标查表，生成订单时取出速度、单位成本和售价。
    std::array<Product, kProductCount> products{{
        {0, 50.0, 8.0, 15.0},
        {1, 50.0, 8.0, 15.0},
        {2, 50.0, 8.0, 15.0},
    }};

    // 供常规实验和交互演示共用。正交试验按输入表覆盖参数。
    std::size_t gaPopulationSize{200};  // 每代保留的候选排程总数，必须大于精英数。
    int gaGenerations{300};  // 种群更新次数，初始种群单独记为第 0 代。
    // 两种变异对每个子代独立抽样，同一个子代可同时改变顺序和分配。
    double gaCrossoverProbability{0.8};  // 每对父代同时进行两层交叉的概率。
    double gaPermutationMutationProbability{0.15};  // 每个子代尝试交换或移动订单的概率。
    double gaAssignmentMutationProbability{0.20};  // 每个子代随机改派一笔订单的概率。
    std::size_t gaEliteCount{4};  // 每代直接复制且免于变异的最优个体数。
    std::size_t gaTournamentSize{3};  // 每次选一个父代时有放回抽取的个体数，须大于 0。
    int npsaMaxIterations{12};  // 仅限制 N-PSA 的线内插入轮数 L。
};

}  // namespace npsa
