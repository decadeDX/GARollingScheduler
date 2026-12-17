#pragma once

#include <charconv>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace npsa::cli {

// 订单数、实验次数等必须是完整的正整数，避免把带有多余字符的输入当成有效数量。
inline int parsePositiveInt(const std::string_view value, const std::string_view option) {
    int result{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (error != std::errc{} || end != value.data() + value.size() || result <= 0) {
        throw std::invalid_argument(std::string(option) + " requires a positive integer");
    }
    return result;
}

// 随机种子允许为 0。相同配置下复现实验时，保留原始种子即可。
inline std::uint32_t parseSeed(const std::string_view value) {
    std::uint32_t result{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (error != std::errc{} || end != value.data() + value.size()) {
        throw std::invalid_argument("--seed requires an unsigned integer");
    }
    return result;
}

}  // namespace npsa::cli
