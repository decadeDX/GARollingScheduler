#pragma once

#include <charconv>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace npsa::cli {

inline int parsePositiveInt(const std::string_view value, const std::string_view option) {
    int result{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (error != std::errc{} || end != value.data() + value.size() || result <= 0) {
        throw std::invalid_argument(std::string(option) + " requires a positive integer");
    }
    return result;
}

inline std::uint32_t parseSeed(const std::string_view value) {
    std::uint32_t result{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (error != std::errc{} || end != value.data() + value.size()) {
        throw std::invalid_argument("--seed requires an unsigned integer");
    }
    return result;
}

}  // namespace npsa::cli
