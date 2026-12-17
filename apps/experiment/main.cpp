#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

#include "Arguments.h"
#include "experiment/ExperimentRunner.h"

// 默认对比论文中的三种滚动求解算法，策略对比和扩展实验单独运行。
int main(int argc, char* argv[]) {
    try {
        using npsa::ExperimentMode;
        npsa::ExperimentOptions options;
        npsa::Config config;
        bool outputSpecified = false;
        bool modeSpecified = false;
        for (int index = 1; index < argc; ++index) {
            const std::string_view argument(argv[index]);
            if (argument == "--runs" && index + 1 < argc) {
                options.runs = npsa::cli::parsePositiveInt(argv[++index], "--runs");
            } else if (argument == "--orders" && index + 1 < argc) {
                config.orderCount = npsa::cli::parsePositiveInt(argv[++index], "--orders");
            } else if (argument == "--seed" && index + 1 < argc) {
                options.baseSeed = npsa::cli::parseSeed(argv[++index]);
            } else if (argument == "--output" && index + 1 < argc) {
                options.outputDirectory = argv[++index];
                outputSpecified = true;
            } else if (argument == "--dynamic" || argument == "--compare" ||
                       argument == "--extended" || argument == "--static") {
                if (modeSpecified) {
                    throw std::invalid_argument("Choose only one experiment mode");
                }
                modeSpecified = true;
                if (argument == "--compare") {
                    options.mode = ExperimentMode::Compare;
                } else if (argument == "--extended") {
                    options.mode = ExperimentMode::Extended;
                } else if (argument == "--static") {
                    options.mode = ExperimentMode::Static;
                }
            } else if (argument == "--help") {
                std::cout << "Usage: NPSA [--dynamic|--compare|--extended|--static] "
                             "[--orders N] [--runs N] [--seed N] [--output DIRECTORY]\n"
                          << "  --dynamic   Rolling E1, E2, E5 (default)\n"
                          << "  --compare   Rolling vs fixed GA (trial 16)\n"
                          << "  --extended  Rolling E1-E5 including hybrids\n"
                          << "  --static    Static E1-E5\n"
                          << "Output: results/<mode>. --output replaces results, or the full path for --static.\n";
                return 0;
            } else {
                throw std::invalid_argument("Unknown or incomplete option: " + std::string(argument));
            }
        }

        if (!outputSpecified && options.mode == ExperimentMode::Static) {
            options.outputDirectory /= "static";
        }
        // Config 定义生产和算法参数，options 指定实验模式、重复次数、起始种子和输出目录。
        npsa::ExperimentRunner runner(config);
        runner.run(options);
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "Error: " << exception.what() << '\n';
        return 1;
    }
}
