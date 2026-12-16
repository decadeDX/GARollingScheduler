#include "utils/ResultWriter.h"

#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <string>
#include <vector>

namespace npsa {
namespace {

std::ofstream openOutput(const std::filesystem::path& path) {
    std::ofstream output(path);
    if (!output) {
        throw std::runtime_error("Cannot open output file: " + path.string());
    }
    output << std::fixed << std::setprecision(6);
    return output;
}

}  // namespace

void ResultWriter::writeAll(
    const std::filesystem::path& outputDirectory,
    const std::vector<Order>& orders,
    const std::vector<ExperimentRecord>& records) {
    std::filesystem::create_directories(outputDirectory);
    writeOrders(outputDirectory / "orders.csv", orders);
    writeSummary(outputDirectory / "summary.csv", records);
    writeSchedules(outputDirectory / "schedules.csv", orders, records);
    writeConvergence(outputDirectory / "convergence.csv", records);
}

void ResultWriter::writeOrders(
    const std::filesystem::path& path,
    const std::vector<Order>& orders) {
    auto output = openOutput(path);
    output << "order_id,product_type,quantity,unit_sale_price,unit_production_cost,"
              "arrival_time,release_time,due_time,processing_time\n";
    for (const auto& order : orders) {
        output << order.id << ',' << order.productType + 1 << ',' << order.quantity << ','
               << order.unitSalePrice << ',' << order.unitProductionCost << ','
               << order.arrivalTime << ',' << order.releaseTime << ',' << order.dueTime << ','
               << order.processingTime << '\n';
    }
}

void ResultWriter::writeSummary(
    const std::filesystem::path& path,
    const std::vector<ExperimentRecord>& records) {
    auto output = openOutput(path);
    output << "experiment,run,seed,initial_profit,final_profit,profit_improvement,"
              "late_orders,late_rate,overtime_hours,line_1_load,line_2_load,line_3_load,"
              "revenue,production_cost,labor_cost,penalty,initial_ms,npsa_ms,total_ms,"
              "npsa_iterations,neighbor_evaluations\n";
    for (const auto& record : records) {
        const auto& result = record.finalEvaluation;
        output << record.experiment << ',' << record.run << ',' << record.seed << ','
               << record.initialEvaluation.profit << ',' << result.profit << ','
               << result.profit - record.initialEvaluation.profit << ','
               << result.lateOrderCount << ',' << result.lateOrderRate << ','
               << result.overtimeHours << ',' << result.lineLoads[0] << ','
               << result.lineLoads[1] << ',' << result.lineLoads[2] << ','
               << result.revenue << ',' << result.productionCost << ','
               << result.laborCost << ',' << result.penalty << ','
               << record.initialGenerationMilliseconds << ',' << record.npsaMilliseconds << ','
               << record.totalMilliseconds << ',' << record.npsaIterations << ','
               << record.neighborEvaluations << '\n';
    }
}

void ResultWriter::writeSchedules(
    const std::filesystem::path& path,
    const std::vector<Order>& orders,
    const std::vector<ExperimentRecord>& records) {
    auto output = openOutput(path);
    output << "experiment,run,order_id,product_type,line,position,start_time,completion_time,"
              "due_time,late\n";
    for (const auto& record : records) {
        for (int lineIndex = 0; lineIndex < Schedule::kLineCount; ++lineIndex) {
            const auto& line = record.finalSchedule.lines[lineIndex];
            for (std::size_t position = 0; position < line.size(); ++position) {
                const int orderId = line[position];
                const auto& order = orders[orderId];
                const auto& timing = record.finalEvaluation.orderTimings[orderId];
                output << record.experiment << ',' << record.run << ',' << orderId << ','
                       << order.productType + 1 << ',' << lineIndex + 1 << ',' << position + 1 << ','
                       << timing.startTime << ',' << timing.completionTime << ','
                       << order.dueTime << ',' << (timing.late ? 1 : 0) << '\n';
            }
        }
    }
}

void ResultWriter::writeConvergence(
    const std::filesystem::path& path,
    const std::vector<ExperimentRecord>& records) {
    auto output = openOutput(path);
    output << "experiment,run,iteration,profit\n";
    for (const auto& record : records) {
        for (std::size_t iteration = 0; iteration < record.convergence.size(); ++iteration) {
            output << record.experiment << ',' << record.run << ',' << iteration << ','
                   << record.convergence[iteration] << '\n';
        }
    }
}

}  // namespace npsa
