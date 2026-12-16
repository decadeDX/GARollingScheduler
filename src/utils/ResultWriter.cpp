#include "utils/ResultWriter.h"

#include <algorithm>
#include <array>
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

void ResultWriter::writeRolling(
    const std::filesystem::path& outputDirectory,
    const std::vector<RollingRecord>& records) {
    if (records.empty()) {
        return;
    }
    std::filesystem::create_directories(outputDirectory);
    writeOrders(outputDirectory / "orders.csv", records.front().result.orders);
    auto summary = openOutput(outputDirectory / "summary.csv");
    auto schedules = openOutput(outputDirectory / "schedules.csv");
    auto daily = openOutput(outputDirectory / "daily_summary.csv");
    auto snapshots = openOutput(outputDirectory / "daily_schedules.csv");
    auto convergence = openOutput(outputDirectory / "convergence.csv");
    summary << "experiment,run,seed,final_profit,late_orders,late_rate,overtime_hours,"
               "line_1_load,line_2_load,line_3_load,revenue,production_cost,labor_cost,penalty\n";
    schedules << "experiment,run,order_id,product_type,line,position,start_time,completion_time,"
                 "due_time,late\n";
    daily << "experiment,run,time,new_orders,backlog,processing,completed,optimized_orders\n";
    snapshots << "experiment,run,time,order_id,status_before,frozen,line,start_time,completion_time\n";
    convergence << "experiment,run,time,iteration,forecast_profit\n";
    constexpr std::array names{"Pending", "Scheduled", "Processing", "Completed"};
    for (const auto& record : records) {
        const auto& [orders, days, actual] = record.result;
        const auto prefix = record.experiment + "," + std::to_string(record.run) + ",";
        summary << prefix << record.seed << ',' << actual.profit << ',' << actual.lateOrderCount
                << ',' << actual.lateOrderRate << ',' << actual.overtimeHours;
        for (const double load : actual.lineLoads) {
            summary << ',' << load;
        }
        summary << ',' << actual.revenue << ',' << actual.productionCost << ','
                << actual.laborCost << ',' << actual.penalty << '\n';
        for (const auto& day : days) {
            std::array<int, names.size()> counts{};
            for (std::size_t i = 0; i < day.timings.size(); ++i) {
                const auto& timing = day.timings[i];
                const auto status = static_cast<std::size_t>(day.before[i]);
                ++counts[status];
                const bool frozen = day.before[i] == OrderStatus::Completed
                    || day.before[i] == OrderStatus::Processing;
                snapshots << prefix << day.time << ',' << orders[i].id << ',' << names[status]
                          << ',' << frozen << ',' << timing.productionLine + 1 << ','
                          << timing.startTime << ',' << timing.completionTime << '\n';
            }
            daily << prefix << day.time << ',' << counts[0] << ',' << counts[1] << ','
                  << counts[2] << ',' << counts[3] << ',' << counts[0] + counts[1] << '\n';
            for (std::size_t i = 0; i < day.convergence.size(); ++i) {
                convergence << prefix << day.time << ',' << i << ',' << day.convergence[i] << '\n';
            }
        }
        for (int line = 0; line < Schedule::kLineCount; ++line) {
            std::vector<std::size_t> indices;
            for (std::size_t i = 0; i < orders.size(); ++i) {
                if (actual.orderTimings[i].productionLine == line) {
                    indices.push_back(i);
                }
            }
            std::ranges::sort(indices, {}, [&](const auto i) { return actual.orderTimings[i].startTime; });
            int position = 0;
            for (const auto i : indices) {
                const auto& timing = actual.orderTimings[i];
                schedules << prefix << orders[i].id << ',' << orders[i].productType + 1 << ','
                          << line + 1 << ',' << ++position << ',' << timing.startTime << ','
                          << timing.completionTime << ',' << orders[i].dueTime << ',' << timing.late << '\n';
            }
        }
    }
}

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
