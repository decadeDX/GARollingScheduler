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

#include "DemoPage.h"
#include "scheduler/RollingScheduler.h"
#include "utils/DataGenerator.h"

namespace {

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

// 分别保留两种策略的调度前状态与调度后排程。最后一个快照是全部订单完工后的执行记录。
void writeRun(std::ostream& out, const npsa::RollingResult& result) {
    out << "{\"days\":[";
    // 每天只发送当时已入池订单的状态和排程。页面用订单编号关联产品、件数和交期。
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
    out << "],\"total\":{\"final_profit\":" << a.profit
        << ",\"revenue\":" << a.revenue << ",\"production_cost\":" << a.productionCost
        << ",\"labor_cost\":" << a.laborCost << ",\"penalty\":" << a.penalty
        << ",\"overtime_hours\":" << a.overtimeHours
        << ",\"late_orders\":" << a.lateOrderCount << "}}";
}

std::string simulate(const int count, const std::uint32_t dataSeed, const std::uint32_t algorithmSeed) {
    // 论文表 5 的单独 GA 第 16 组。显式固定全部参数，避免受其他实验默认值影响。
    npsa::Config config;
    config.orderCount = count;
    config.gaPopulationSize = 200;
    config.gaGenerations = 300;
    config.gaCrossoverProbability = 0.80;
    config.gaPermutationMutationProbability = 0.15;
    config.gaAssignmentMutationProbability = 0.20;
    config.gaEliteCount = 4;
    config.gaTournamentSize = 3;

    // 只生成一次订单。run 按值接收事件，两次求解各自维护订单池和冻结记录。
    const auto events = npsa::DataGenerator::generateDynamicOrders(config, dataSeed);
    const npsa::RollingScheduler scheduler(config);
    std::ostringstream out;
    out << std::fixed << "{\"strategy\":\"GA\",\"trial\":16,\"dataSeed\":" << dataSeed
        << ",\"algorithmSeed\":" << algorithmSeed << ",\"orders\":[";
    for (std::size_t i = 0; i < events.size(); ++i) {
        const auto& o = events[i];
        out << (i ? ",[" : "[") << o.id << ',' << o.productType + 1 << ','
            << o.quantity << ',' << o.dueTime << ']';
    }
    out << "],\"fixed\":";
    writeRun(out, scheduler.run(events, npsa::Strategy::Ga, algorithmSeed, npsa::PlanPolicy::Fixed));
    out << ",\"rolling\":";
    writeRun(out, scheduler.run(events, npsa::Strategy::Ga, algorithmSeed, npsa::PlanPolicy::Rolling));
    out << '}';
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
    constexpr std::string_view seedMarker = "&seed=";
    constexpr std::string_view algorithmMarker = "&algorithmSeed=";
    const auto split = route.find(seedMarker);
    std::uint32_t count{}, seed{}, algorithmSeed{};
    if (!route.starts_with(prefix) || split == route.npos
        || !parseUnsigned(route.substr(prefix.size(), split - prefix.size()), count)
        || count < 1 || count > 300) {
        return reply(client, "400 Bad Request", "Invalid count");
    }
    const auto seeds = route.substr(split + seedMarker.size());
    const auto algorithm = seeds.find(algorithmMarker);
    if (!parseUnsigned(seeds.substr(0, algorithm), seed)
        || (algorithm != seeds.npos && !parseUnsigned(seeds.substr(algorithm + algorithmMarker.size()), algorithmSeed))) {
        return reply(client, "400 Bad Request", "Invalid count or seed");
    }
    // 兼容只有 seed 的旧请求，此时数据生成与算法使用同一个种子。
    const auto data = simulate(static_cast<int>(count), seed, algorithm == route.npos ? seed : algorithmSeed);
    deadline = Clock::now() + 5min;
    reply(client, "200 OK", data, "application/json");
}

// 演示服务只在本机监听。浏览器定期发送心跳，超过等待期限后服务结束。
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
            MessageBoxA(nullptr, e.what(), "GA Demo", MB_OK | MB_ICONERROR);
        }
    }
    closesocket(listener);
    WSACleanup();
    return status;
}
