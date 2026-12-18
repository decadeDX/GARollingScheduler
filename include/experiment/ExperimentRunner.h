#pragma once

#include <cstdint>
#include <filesystem>

#include "model/Config.h"

namespace npsa {

// Rolling 运行 E1、E2、E5，Compare 用同一 GA 比较两种重排策略。
// Extended 还运行 E3、E4，Static 则让五种算法一次看到整批订单。
enum class ExperimentMode { Rolling, Compare, Extended, Static };

// 常规实验的运行选项。
struct ExperimentOptions {
    int runs{30};  // 每种策略的独立运行次数，同批运行共用订单数据。
    std::uint32_t baseSeed{20261207U};  // 生成订单与首轮求解的种子，以后每轮求解递增 1。
    std::filesystem::path outputDirectory{"results"};  // 静态结果直接写入此目录，动态结果按模式写入子目录。
    ExperimentMode mode{ExperimentMode::Rolling};  // 选择静态求解、滚动实验、策略对比或扩展实验。
};

class ExperimentRunner {
public:
    // 保存一批实验共用的生产规则及算法参数。
    explicit ExperimentRunner(Config config = {});

    // 按模式生成一次订单数据，重复执行各策略并输出各次实验结果。
    void run(const ExperimentOptions& options) const;

private:
    Config config_;  // 生成订单、计算成本和执行搜索时共用的配置副本。
};

}  // namespace npsa
