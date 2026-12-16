#pragma once

#include <filesystem>
#include <vector>

#include "model/ExperimentRecord.h"
#include "model/Order.h"

namespace npsa {

class ResultWriter {
public:
    static void writeAll(
        const std::filesystem::path& outputDirectory,
        const std::vector<Order>& orders,
        const std::vector<ExperimentRecord>& records);

private:
    static void writeOrders(
        const std::filesystem::path& path,
        const std::vector<Order>& orders);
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
