#pragma once

#include <filesystem>
#include <iosfwd>
#include <optional>
#include <vector>

#include "model/ExperimentRecord.h"
#include "model/Order.h"
#include "scheduler/RollingScheduler.h"

namespace npsa {

// 一次动态仿真及其复现信息，输出时通过 policy 判断未开工旧单是否冻结。
struct RollingRecord {
    std::string experiment;  // 策略名称，区分算法组合和固定计划对照组。
    int run{};  // 本策略的重复运行序号，从 1 开始。
    std::uint32_t seed{};  // 本次仿真各调度点使用的算法种子。
    RollingResult result;  // 订单流、历次排程快照与最终执行结算。
    PlanPolicy policy{PlanPolicy::Rolling};  // 决定未开工旧单能否参加下一轮优化。
};

// 把一次批量实验的订单、排程、利润和收敛记录分别写入 CSV，便于逐单复核汇总值。
class ResultWriter {
public:
    // 依次写出两个阶段利润和三项搜索计数，未运行 N-PSA 时保留空列。
    static void writeNpsaStages(std::ostream& out, const std::optional<NPSAStages>& stages);

    // 输出动态仿真的最终结算、逐日快照和各调度点的局部搜索记录。
    static void writeRolling(
        const std::filesystem::path& outputDirectory,
        const std::vector<RollingRecord>& records);

    // 一次写出静态实验共用的订单及各策略的汇总、排程和收敛记录。
    static void writeAll(
        const std::filesystem::path& outputDirectory,
        const std::vector<Order>& orders,
        const std::vector<ExperimentRecord>& records);

    // 保留合同编号，产品类型从内部的零起始下标转换为从 1 开始的报表编号。
    static void writeOrders(
        const std::filesystem::path& path,
        const std::vector<Order>& orders);

private:
    // 按策略及重复序号汇总初始与最终利润、成本和耗时。
    static void writeSummary(
        const std::filesystem::path& path,
        const std::vector<ExperimentRecord>& records);
    // 按最终生产队列输出每笔订单的线号、顺序、执行时间及延期标志。
    static void writeSchedules(
        const std::filesystem::path& path,
        const std::vector<Order>& orders,
        const std::vector<ExperimentRecord>& records);
    // 第 0 项为初始利润，后续项对应局部搜索的严格改进。
    static void writeConvergence(
        const std::filesystem::path& path,
        const std::vector<ExperimentRecord>& records);
};

}  // namespace npsa
