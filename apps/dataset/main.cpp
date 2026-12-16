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

}  // namespace

int main(int argc, char* argv[]) {
    try {
        int datasetCount = kDefaultDatasetCount;
        std::uint32_t baseSeed = kDefaultSeed;
        std::filesystem::path outputDirectory{"datasets"};

        for (int index = 1; index < argc; ++index) {
            const std::string_view argument(argv[index]);
            if (argument == "--count" && index + 1 < argc) {
                datasetCount = npsa::cli::parsePositiveInt(argv[++index], "--count");
            } else if (argument == "--seed" && index + 1 < argc) {
                baseSeed = npsa::cli::parseSeed(argv[++index]);
            } else if (argument == "--output" && index + 1 < argc) {
                outputDirectory = argv[++index];
            } else if (argument == "--help") {
                std::cout << "Usage: NPSA_dataset_generator "
                             "[--count N] [--seed N] [--output DIRECTORY]\n";
                return 0;
            } else {
                throw std::invalid_argument("Unknown or incomplete option: " + std::string(argument));
            }
        }

        std::filesystem::create_directories(outputDirectory);
        std::ofstream manifest(outputDirectory / "manifest.csv");
        if (!manifest) {
            throw std::runtime_error("Cannot create manifest.csv");
        }
        manifest << std::fixed << std::setprecision(6);
        manifest << "file,seed,order_count,min_quantity,max_quantity,mean_quantity,"
                    "quantity_standard_deviation,product_1_count,product_2_count,"
                    "product_3_count,first_plan_count,second_plan_count,due_day_1_count,"
                    "due_day_2_count,due_day_3_count,due_day_4_count,due_day_5_count\n";

        npsa::Config config;
        config.orderCount = kOrdersPerDataset;
        for (int datasetIndex = 0; datasetIndex < datasetCount; ++datasetIndex) {
            const std::uint32_t seed = baseSeed + static_cast<std::uint32_t>(datasetIndex);
            const auto orders = npsa::DataGenerator::generateNormalQuantityOrders(
                config,
                seed,
                kQuantityMean,
                kQuantityStandardDeviation);
            const std::string fileName = datasetFileName(datasetIndex + 1);
            npsa::ResultWriter::writeOrders(outputDirectory / fileName, orders);
            writeManifestRow(manifest, fileName, seed, orders);
        }

        std::cout << "Generated " << datasetCount << " datasets in "
                  << outputDirectory.string() << '\n';
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "Error: " << exception.what() << '\n';
        return 1;
    }
}
