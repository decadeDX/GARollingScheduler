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
    double switchBoundaryHours{4.0};  // 从首日 08:00 起，每隔 4 小时允许换产。
    double hoursPerDay{24.0};         // 一个计划日从当日 08:00 到次日 08:00。
    // 弹性工时制下，每条线每个计划日累计加工的前 8 小时按正常工资计费。
    double normalHoursPerDay{8.0};
    // 先汇总同一条线当天的工时，再按每 4 小时一块向上取整。以下单价单位为元/块。
    double wageBlockHours{4.0};
    double normalWagePerBlock{100.0};
    double overtimeWagePerBlock{150.0};
    // 逾期按整笔合同销售额一次性扣罚，延期天数不改变比例。
    double latePenaltyRate{0.10};
    std::array<Product, kProductCount> products{{
        {0, 50.0, 8.0, 15.0},
        {1, 50.0, 8.0, 15.0},
        {2, 50.0, 8.0, 15.0},
    }};

    // 论文表 5 确认的第 16 组，供常规实验和交互演示共用。正交试验按输入表覆盖参数。
    std::size_t gaPopulationSize{200};
    int gaGenerations{300};
    // 交叉概率按父代配对判断，两种变异概率则对每个子代分别判断。
    double gaCrossoverProbability{0.8};
    double gaPermutationMutationProbability{0.15};
    double gaAssignmentMutationProbability{0.20};
    // 精英数决定直接保留几份排程，锦标赛规模决定每次选一个父代时抽取多少份排程。
    std::size_t gaEliteCount{4};
    std::size_t gaTournamentSize{3};
    int npsaMaxIterations{12};  // 仅限制 N-PSA 的线内插入轮数 L。
};

}  // namespace npsa
