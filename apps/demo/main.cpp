#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>

#include <charconv>
#include <chrono>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "DemoPage.h"
#include "scheduler/RollingScheduler.h"
#include "utils/DataGenerator.h"

namespace {

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

std::string simulate(const int count, const std::uint32_t seed) {
    npsa::Config config;
    config.orderCount = count;
    auto events = npsa::DataGenerator::generateDynamicOrders(config, seed);
    const auto result = npsa::RollingScheduler(config).run(
        std::move(events), npsa::Strategy::GaNpsa, seed);

    // 仅传递绘图所需的数值和固定状态名，不向磁盘写入每次运行的结果。
    std::ostringstream out;
    out << std::fixed << "{\"orders\":[";
    for (std::size_t i = 0; i < result.orders.size(); ++i) {
        const auto& o = result.orders[i];
        out << (i ? ",[" : "[") << o.id << ',' << o.productType + 1 << ','
            << o.quantity << ',' << o.dueTime << ']';
    }
    out << "],\"days\":[";
    for (std::size_t d = 0; d < result.days.size(); ++d) {
        const auto& day = result.days[d];
        out << (d ? ",[" : "[");
        for (std::size_t i = 0; i < day.timings.size(); ++i) {
            const auto& t = day.timings[i];
            out << (i ? ",[" : "[") << result.orders[i].id << ",\""
                << npsa::kOrderStatusNames[static_cast<std::size_t>(day.before[i])] << "\","
                << t.productionLine + 1 << ',' << t.startTime << ',' << t.completionTime << ']';
        }
        out << ']';
    }
    const auto& a = result.actual;
    out << "],\"total\":{\"seed\":" << seed << ",\"final_profit\":" << a.profit
        << ",\"revenue\":" << a.revenue << ",\"production_cost\":" << a.productionCost
        << ",\"labor_cost\":" << a.laborCost << ",\"penalty\":" << a.penalty
        << ",\"late_orders\":" << a.lateOrderCount << "}}";
    return out.str();
}

bool parseUnsigned(const std::string_view text, std::uint32_t& value) {
    const auto end = text.data() + text.size();
    const auto [ptr, error] = std::from_chars(text.data(), end, value);
    return error == std::errc{} && ptr == end;
}

void sendText(const SOCKET client, std::string_view text) {
    while (!text.empty()) {
        const int sent = send(client, text.data(), static_cast<int>(text.size()), 0);
        if (sent <= 0) {
            return;
        }
        text.remove_prefix(sent);
    }
}

void reply(const SOCKET client, const std::string& status, const std::string_view body = {},
           const std::string& type = "text/plain") {
    std::string headers = "HTTP/1.1 " + status + "\r\nConnection: close\r\nCache-Control: no-store\r\n"
        "X-Frame-Options: DENY\r\nContent-Type: " + type + "; charset=utf-8\r\n";
    if (status != "204 No Content") {
        headers += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    }
    sendText(client, headers + "\r\n");
    sendText(client, body);
}

std::string_view header(std::string_view request, const std::string_view key) {
    while (true) {
        const auto end = request.find("\r\n");
        if (end == 0 || end == request.npos) {
            return {};
        }
        const auto line = request.substr(0, end);
        if (line.size() > key.size() && line[key.size()] == ':'
            && _strnicmp(line.data(), key.data(), key.size()) == 0) {
            const auto start = line.find_first_not_of(" \t", key.size() + 1);
            return start == line.npos ? std::string_view{} : line.substr(start);
        }
        request.remove_prefix(end + 2);
    }
}

// 每次连接仅处理一个请求。所有参数在 URL 中，页面无需上传正文。
void handle(const SOCKET client, const std::string& host, Clock::time_point& deadline) {
    const DWORD timeout = 1200;
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
    setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
    std::string request;
    while (request.find("\r\n\r\n") == std::string::npos) {
        char buffer[2048];
        const int size = recv(client, buffer, sizeof(buffer), 0);
        if (size <= 0 || request.size() + size > 16384) {
            return;
        }
        request.append(buffer, size);
    }
    const auto line = std::string_view(request).substr(0, request.find("\r\n"));
    const auto route = line.substr(0, line.rfind(' '));
    if (header(request, "Host") != host) {
        return reply(client, "403 Forbidden");
    }
    if (route == "GET /") {
        deadline = Clock::now() + 5min;
        return reply(client, "200 OK", kDemoPage, "text/html");
    }
    if (!route.starts_with("POST /")) {
        return reply(client, "404 Not Found");
    }
    if (header(request, "Origin") != "http://" + host) {
        return reply(client, "403 Forbidden");
    }
    if (route == "POST /exit" || route == "POST /leave" || route == "POST /alive") {
        // 刷新页面会短暂触发离开事件，给随后的 GET 留出时间。
        deadline = Clock::now() + (route == "POST /exit" ? 0s : route == "POST /leave" ? 6s : 5min);
        return reply(client, "204 No Content");
    }
    if (!route.starts_with("POST /simulate?")) {
        return reply(client, "404 Not Found");
    }
    constexpr std::string_view prefix = "POST /simulate?count=";
    const auto split = route.find("&seed=");
    std::uint32_t count{}, seed{};
    if (!route.starts_with(prefix) || split == route.npos
        || !parseUnsigned(route.substr(prefix.size(), split - prefix.size()), count)
        || count < 1 || count > 300 || !parseUnsigned(route.substr(split + 6), seed)) {
        return reply(client, "400 Bad Request", "Invalid count or seed");
    }
    const auto data = simulate(static_cast<int>(count), seed);
    deadline = Clock::now() + 5min;
    reply(client, "200 OK", data, "application/json");
}

void serve(const SOCKET listener, const bool noBrowser) {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int length = sizeof(address);
    if (bind(listener, reinterpret_cast<sockaddr*>(&address), length) != 0
        || getsockname(listener, reinterpret_cast<sockaddr*>(&address), &length) != 0
        || listen(listener, SOMAXCONN) != 0) {
        throw std::runtime_error("Could not start local server");
    }
    const std::string host = "127.0.0.1:" + std::to_string(ntohs(address.sin_port));
    const auto url = "http://" + host + "/";
    if (noBrowser) {
        std::cout << url << std::endl;
    } else if (reinterpret_cast<INT_PTR>(ShellExecuteA(nullptr, "open", url.c_str(),
                                                      nullptr, nullptr, SW_SHOWNORMAL)) <= 32) {
        throw std::runtime_error("Could not open the default browser");
    }

    auto deadline = Clock::now() + 5min;
    while (Clock::now() < deadline) {
        fd_set pending;
        FD_ZERO(&pending);
        FD_SET(listener, &pending);
        timeval wait{1, 0};
        const int ready = select(0, &pending, nullptr, nullptr, &wait);
        if (ready == SOCKET_ERROR) {
            throw std::runtime_error("Local server stopped");
        }
        if (!ready) {
            continue;
        }
        const SOCKET client = accept(listener, nullptr, nullptr);
        if (client == INVALID_SOCKET) {
            continue;
        }
        try {
            handle(client, host, deadline);
        } catch (const std::exception&) {
            reply(client, "500 Internal Server Error");
        }
        closesocket(client);
    }
}

}  // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR args, int) {
    const bool noBrowser = std::string_view(args) == "--no-browser";
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        return 1;
    }
    const SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    int status = 0;
    try {
        serve(listener, noBrowser);
    } catch (const std::exception& e) {
        status = 1;
        if (!noBrowser) {
            MessageBoxA(nullptr, e.what(), "NPSA Demo", MB_OK | MB_ICONERROR);
        }
    }
    closesocket(listener);
    WSACleanup();
    return status;
}
