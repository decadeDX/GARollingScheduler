#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "Arguments.h"
#include "model/Config.h"
#include "model/Order.h"
#include "model/Schedule.h"
#include "utils/DataGenerator.h"
#include "utils/ResultWriter.h"

namespace {

constexpr int kDefaultDatasetCount = 500;
constexpr int kOrdersPerDataset = 30;
constexpr double kQuantityMean = 175.0;
constexpr double kQuantityStandardDeviation = 50.0;
constexpr std::uint32_t kDefaultSeed = 20261207U;

std::string datasetFileName(const int datasetNumber) {
    std::ostringstream name;
    name << "dataset_" << std::setw(4) << std::setfill('0') << datasetNumber << ".csv";
    return name.str();
}

// 静态数据集每个文件写一行摘要，用于检查件数分布、产品构成、释放批次和交期。
void writeManifestRow(
    std::ofstream& manifest,
    const std::string& fileName,
    const std::uint32_t seed,
    const std::vector<npsa::Order>& orders) {
    const auto [minimum, maximum] = std::minmax_element(
        orders.begin(),
        orders.end(),
        [](const auto& left, const auto& right) { return left.quantity < right.quantity; });
    const double mean = std::accumulate(
        orders.begin(),
        orders.end(),
        0.0,
        [](const double sum, const auto& order) { return sum + order.quantity; })
        / static_cast<double>(orders.size());
    const double squaredDeviation = std::accumulate(
        orders.begin(),
        orders.end(),
        0.0,
        [mean](const double sum, const auto& order) {
            const double difference = order.quantity - mean;
            return sum + difference * difference;
        });
    const double standardDeviation = std::sqrt(
        squaredDeviation / static_cast<double>(orders.size()));

    std::array<int, 3> productCounts{};
    std::array<int, 5> dueDayCounts{};
    int availableAtFirstPlan = 0;
    int releasedAtSecondPlan = 0;
    for (const auto& order : orders) {
        ++productCounts[order.productType];
        ++dueDayCounts[static_cast<std::size_t>(order.dueTime / 24.0) - 1];
        availableAtFirstPlan += order.releaseTime == 0.0 ? 1 : 0;
        releasedAtSecondPlan += order.releaseTime == 24.0 ? 1 : 0;
    }

    manifest << fileName << ',' << seed << ',' << orders.size() << ','
             << minimum->quantity << ',' << maximum->quantity << ',' << mean << ','
             << standardDeviation << ',' << productCounts[0] << ',' << productCounts[1] << ','
             << productCounts[2] << ',' << availableAtFirstPlan << ',' << releasedAtSecondPlan;
    for (const int count : dueDayCounts) {
        manifest << ',' << count;
    }
    manifest << '\n';
}

void writeDailyLoads(
    std::ofstream& manifest,
    const std::string& fileName,
    const std::uint32_t seed,
    const npsa::Config& config,
    const std::vector<npsa::Order>& orders) {
    for (int day = 0; day < 5; ++day) {
        int count = 0;
        int pieces = 0;
        double hours = 0.0;
        for (const auto& order : orders) {
            if (order.releaseTime == day * config.hoursPerDay) {
                ++count;
                pieces += order.quantity;
                hours += order.processingTime;
            }
        }
        // 按释放日统计新增需求，换型等待和历史积压不计入新增工时。
        manifest << fileName << ',' << seed << ',' << day + 1 << ',' << count << ','
                 << pieces << ',' << hours << ','
                 << hours / (npsa::Schedule::kLineCount * config.hoursPerDay) << '\n';
    }
}

}  // namespace

// 批量生成订单 CSV 和 manifest.csv。此入口只准备实验输入，排产由实验程序完成。
int main(int argc, char* argv[]) {
    try {
        int datasetCount = kDefaultDatasetCount;
        std::uint32_t baseSeed = kDefaultSeed;
        std::filesystem::path outputDirectory{"datasets"};
        bool dynamic = false;
        npsa::Config config;
        config.orderCount = kOrdersPerDataset;

        for (int index = 1; index < argc; ++index) {
            const std::string_view argument(argv[index]);
            if (argument == "--count" && index + 1 < argc) {
                datasetCount = npsa::cli::parsePositiveInt(argv[++index], "--count");
            } else if (argument == "--dynamic") {
                dynamic = true;
            } else if (argument == "--orders" && index + 1 < argc) {
                config.orderCount = npsa::cli::parsePositiveInt(argv[++index], "--orders");
            } else if (argument == "--seed" && index + 1 < argc) {
                baseSeed = npsa::cli::parseSeed(argv[++index]);
            } else if (argument == "--output" && index + 1 < argc) {
                outputDirectory = argv[++index];
            } else if (argument == "--help") {
                std::cout << "Usage: NPSA_dataset_generator "
                             "[--dynamic] [--orders N] [--count N] [--seed N] [--output DIRECTORY]\n"
                             "Dynamic datasets are written under DIRECTORY/dynamic.\n";
                return 0;
            } else {
                throw std::invalid_argument("Unknown or incomplete option: " + std::string(argument));
            }
        }

        if (dynamic) {
            outputDirectory /= "dynamic";
        }
        std::filesystem::create_directories(outputDirectory);
        std::ofstream manifest(outputDirectory / "manifest.csv");
        if (!manifest) {
            throw std::runtime_error("Cannot create manifest.csv");
        }
        manifest << std::fixed << std::setprecision(6);
        if (dynamic) {
            manifest << "file,seed,day,order_count,pieces,line_hours,capacity_ratio\n";
        } else {
            manifest << "file,seed,order_count,min_quantity,max_quantity,mean_quantity,"
                        "quantity_standard_deviation,product_1_count,product_2_count,"
                        "product_3_count,first_plan_count,second_plan_count,due_day_1_count,"
                        "due_day_2_count,due_day_3_count,due_day_4_count,due_day_5_count\n";
        }
        // 每个文件使用不同种子。保存文件名和种子的对应关系后，可以单独复现任意一组订单。
        for (int datasetIndex = 0; datasetIndex < datasetCount; ++datasetIndex) {
            const std::uint32_t seed = baseSeed + static_cast<std::uint32_t>(datasetIndex);
            const auto orders = dynamic
                ? npsa::DataGenerator::generateDynamicOrders(config, seed)
                : npsa::DataGenerator::generateNormalQuantityOrders(
                    config, seed, kQuantityMean, kQuantityStandardDeviation);
            const std::string fileName = datasetFileName(datasetIndex + 1);
            npsa::ResultWriter::writeOrders(outputDirectory / fileName, orders);
            if (dynamic) {
                writeDailyLoads(manifest, fileName, seed, config, orders);
            } else {
                writeManifestRow(manifest, fileName, seed, orders);
            }
        }

        std::cout << "Generated " << datasetCount << " datasets in "
                  << outputDirectory.string() << '\n';
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "Error: " << exception.what() << '\n';
        return 1;
    }
}
