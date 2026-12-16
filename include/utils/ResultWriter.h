#pragma once

#include <filesystem>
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
};

class ResultWriter {
public:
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
