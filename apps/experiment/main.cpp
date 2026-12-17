#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

#include "Arguments.h"
#include "experiment/ExperimentRunner.h"

// 常规实验入口。默认一次性求解静态订单，传入 --dynamic 后改为每日 08:00 滚动排产。
int main(int argc, char* argv[]) {
    try {
        npsa::ExperimentOptions options;
        npsa::Config config;
        bool outputSpecified = false;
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
            } else if (argument == "--dynamic") {
                options.dynamic = true;
            } else if (argument == "--help") {
                std::cout << "Usage: NPSA [--dynamic] [--orders N] [--runs N] [--seed N] [--output DIRECTORY]\n"
                          << "Default output: results/static or results/dynamic.\n"
                          << "With --output, writes to DIRECTORY or DIRECTORY/dynamic.\n";
                return 0;
            } else {
                throw std::invalid_argument("Unknown or incomplete option: " + std::string(argument));
            }
        }

        if (!outputSpecified && !options.dynamic) {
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
