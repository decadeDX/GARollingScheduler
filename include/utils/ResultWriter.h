#pragma once

#include <filesystem>
#include <iosfwd>
#include <optional>
#include <vector>

#include "model/ExperimentRecord.h"
#include "model/Order.h"
#include "scheduler/RollingScheduler.h"

namespace npsa {

struct RollingRecord {
    std::string experiment;
    int run{};
    std::uint32_t seed{};
    RollingResult result;
    PlanPolicy policy{PlanPolicy::Rolling};
};

// 把一次批量实验的订单、排程、利润和收敛记录分别写入 CSV，便于逐单复核汇总值。
class ResultWriter {
public:
    static void writeNpsaStages(std::ostream& out, const std::optional<NPSAStages>& stages);

    static void writeRolling(
        const std::filesystem::path& outputDirectory,
        const std::vector<RollingRecord>& records);

    static void writeAll(
        const std::filesystem::path& outputDirectory,
        const std::vector<Order>& orders,
        const std::vector<ExperimentRecord>& records);

    static void writeOrders(
        const std::filesystem::path& path,
        const std::vector<Order>& orders);

private:
    static void writeSummary(
        const std::filesystem::path& path,
        const std::vector<ExperimentRecord>& records);
    static void writeSchedules(
        const std::filesystem::path& path,
        const std::vector<Order>& orders,
        const std::vector<ExperimentRecord>& records);
    static void writeConvergence(
        const std::filesystem::path& path,
        const std::vector<ExperimentRecord>& records);
};

}  // namespace npsa
