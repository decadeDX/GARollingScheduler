#include <charconv>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

#include "experiment/ExperimentRunner.h"

namespace {

int parsePositiveInt(const std::string_view value, const std::string_view option) {
    int result{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (error != std::errc{} || end != value.data() + value.size() || result <= 0) {
        throw std::invalid_argument(std::string(option) + " requires a positive integer");
    }
    return result;
}

std::uint32_t parseSeed(const std::string_view value) {
    std::uint32_t result{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (error != std::errc{} || end != value.data() + value.size()) {
        throw std::invalid_argument("--seed requires an unsigned integer");
    }
    return result;
}

}  // namespace

int main(int argc, char* argv[]) {
    try {
        npsa::ExperimentOptions options;
        for (int index = 1; index < argc; ++index) {
            const std::string_view argument(argv[index]);
            if (argument == "--runs" && index + 1 < argc) {
                options.runs = parsePositiveInt(argv[++index], "--runs");
            } else if (argument == "--seed" && index + 1 < argc) {
                options.baseSeed = parseSeed(argv[++index]);
            } else if (argument == "--output" && index + 1 < argc) {
                options.outputDirectory = argv[++index];
            } else if (argument == "--dynamic") {
                options.dynamic = true;
            } else if (argument == "--help") {
                std::cout << "Usage: NPSA [--dynamic] [--runs N] [--seed N] [--output DIRECTORY]\n"
                          << "Dynamic results are written under DIRECTORY/dynamic.\n";
                return 0;
            } else {
                throw std::invalid_argument("Unknown or incomplete option: " + std::string(argument));
            }
        }

        npsa::ExperimentRunner runner;
        runner.run(options);
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "Error: " << exception.what() << '\n';
        return 1;
    }
}
