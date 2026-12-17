#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

#include "scheduler/RollingScheduler.h"
#include "utils/ResultWriter.h"

namespace {

namespace fs = std::filesystem;
using namespace npsa;
using Row = std::map<std::string, std::string>;
using Clock = std::chrono::steady_clock;

void check(bool ok, const std::string& message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

template<class T = int>
T number(const Row& row, const std::string& key) {
    const auto field = row.find(key);
    check(field != row.end(), "Missing column: " + key);
    const auto& s = field->second;
    T value{};
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), value);
    check(error == std::errc{} && end == s.data() + s.size() && std::isfinite(value),
          "Invalid " + key + ": " + s);
    return value;
}

// 设计表、种子表与合同文件只含简单列。保留本次输入快照，防止续跑混入不同批次。
std::vector<Row> readTable(const fs::path& path, std::string& inputs) {
    std::ifstream file(path);
    check(file.is_open(), "Cannot open " + path.filename().string());
    std::string line;
    std::vector<std::string> headers;
    std::vector<Row> rows;
    while (std::getline(file, line)) {
        if (line.starts_with("\xef\xbb\xbf")) {
            line.erase(0, 3);
        }
        if (line.empty()) {
            continue;
        }
        inputs += line + '\n';
        std::istringstream parser(line);
        std::string field;
        if (headers.empty()) {
            while (std::getline(parser, field, ',')) {
                headers.push_back(field);
            }
            continue;
        }
        Row row;
        for (const auto& header : headers) {
            check(static_cast<bool>(std::getline(parser, field, ',')), "Incomplete row: " + line);
            row.emplace(header, field);
        }
        check(row.size() == headers.size() && parser.eof(), "Invalid CSV: " + line);
        rows.push_back(std::move(row));
    }
    check(file.eof() && !rows.empty(), "Empty or unreadable file: " + path.filename().string());
    return rows;
}

// Trial 对应一行参数组合。levels 保存五个因素的水平编号，config 保存实际传给算法的参数。
struct Trial {
    int id;
    Config config;
    std::size_t evaluations;
    std::array<int, 5> levels;
};

std::vector<Trial> loadTrials(const fs::path& path, bool screen, std::string& inputs) {
    std::vector<Trial> trials;
    std::set<int> ids;
    // A～E 依次是种群规模、迭代代数、交叉概率、排列变异概率和分配变异概率。
    constexpr double grid[5][4] = {
        {50, 100, 150, 200}, {50, 100, 200, 300}, {.6, .7, .8, .9},
        {.05, .1, .15, .2}, {.05, .1, .15, .2}
    };
    std::array<std::array<std::set<std::pair<int, int>>, 5>, 5> pairs;
    for (const auto& row : readTable(path, inputs)) {
        const int id = number(row, "trial");
        check(id > 0 && ids.insert(id).second, "Invalid or duplicate trial");
        Config c;
        const auto p = number<unsigned>(row, "gaPopulationSize");
        c.gaPopulationSize = p;
        c.gaGenerations = number(row, "gaGenerations");
        c.gaCrossoverProbability = number<double>(row, "gaCrossoverProbability");
        c.gaPermutationMutationProbability = number<double>(row, "gaPermutationMutationProbability");
        c.gaAssignmentMutationProbability = number<double>(row, "gaAssignmentMutationProbability");
        // 精英比例固定为 2%，用整数运算向上取整。初始种群全部评价，后续每代只评价新生成的子代。
        c.gaEliteCount = (c.gaPopulationSize + 49) / 50;
        c.gaTournamentSize = number<unsigned>(row, "gaTournamentSize");
        const auto evaluations = p + c.gaGenerations * (p - c.gaEliteCount);
        check(p >= 50 && p % 50 == 0 && c.gaGenerations > 0 &&
              number<double>(row, "gaEliteRate") == 0.02 &&
              number<double>(row, "actualEliteRate") == 0.02 &&
              number<unsigned>(row, "gaEliteCount") == c.gaEliteCount && c.gaTournamentSize == 3 &&
              number<std::size_t>(row, "gaEvaluationsPerCall") == evaluations,
              "Invalid GA settings in trial " + std::to_string(id));
        const double values[] = {double(p), double(c.gaGenerations), c.gaCrossoverProbability,
            c.gaPermutationMutationProbability, c.gaAssignmentMutationProbability};
        std::array<int, 5> levels{};
        for (int i = 0; i < 5; ++i) {
            const auto level = number(row, std::string(1, "ABCDE"[i]));
            check(level >= 1 && level <= 4 && values[i] == grid[i][level - 1],
                  "Level does not match GA parameter in trial " + std::to_string(id));
            levels[i] = level;
            for (int j = 0; j < i; ++j) {
                pairs[i][j].emplace(level, levels[j]);
            }
        }
        check(number(row, "defaultBaseline") == (id == 11), "Trial 11 must be the baseline");
        if (id == 11) {
            check(p == 100 && c.gaGenerations == 200 && values[2] == .8 &&
                  values[3] == .1 && values[4] == .1, "Unexpected trial 11 settings");
        }
        trials.push_back({id, c, evaluations, levels});
    }
    // 筛选阶段核对 L16 正交性。任取两列因素，4 × 4 种水平组合都应在 16 行中各出现一次。
    if (screen) {
        check(trials.size() == 16 && *ids.rbegin() == 16, "Expected trials 1 to 16");
        for (int i = 0; i < 5; ++i) {
            for (int j = 0; j < i; ++j) {
                check(pairs[i][j].size() == 16, "Invalid L16 orthogonal design");
            }
        }
    }
    return trials;
}

std::vector<Order> loadOrders(const fs::path& path, int count, std::string& inputs) {
    std::vector<Order> orders;
    std::set<int> ids;
    for (const auto& r : readTable(path, inputs)) {
        const Order o{number(r, "order_id"), number(r, "product_type") - 1, number(r, "quantity"),
            number<double>(r, "unit_sale_price"), number<double>(r, "unit_production_cost"),
            number<double>(r, "arrival_time"), number<double>(r, "release_time"),
            number<double>(r, "due_time"), number<double>(r, "processing_time")};
        check(o.id >= 0 && ids.insert(o.id).second && o.productType >= 0 &&
              o.productType < Config::kProductCount && o.quantity > 0 && o.processingTime > 0 &&
              o.releaseTime == 24 * std::max(0.0, std::ceil(o.arrivalTime / 24)),
              "Invalid order in " + path.filename().string());
        orders.push_back(o);
    }
    check(count > 0 && orders.size() == static_cast<std::size_t>(count), "Wrong order count");
    return orders;
}

// 一组配对实验共用同一条订单流和同一个算法种子，便于逐组比较不同参数或策略的利润差。
struct Block {
    int count;
    int caseNumber;
    int repeat;
    std::uint32_t dataSeed;
    std::uint32_t algorithmSeed;
    std::vector<Order> orders;
};

std::vector<Block> loadBlocks(const fs::path& root, const std::string& stage, std::string& inputs) {
    const auto data = root / u8"动态数据集";
    std::map<std::pair<int, unsigned>, fs::path> files;
    for (const auto& r : readTable(data / "index.csv", inputs)) {
        if (r.at("stage") == stage) {
            const auto key = std::pair{number(r, "orderCount"), number<unsigned>(r, "dataSeed")};
            check(files.emplace(key, data / r.at("file")).second, "Duplicate dataset");
        }
    }
    std::vector<Block> blocks;
    std::map<fs::path, std::vector<Order>> cache;
    std::set<std::tuple<int, unsigned, unsigned>> seeds;
    for (const auto& r : readTable(root / "seed-plan.csv", inputs)) {
        if (r.at("stage") != stage) {
            continue;
        }
        Block b{number(r, "orderCount"), number(r, "caseNumber"), number(r, "repeat"),
                number<unsigned>(r, "dataSeed"), number<unsigned>(r, "algorithmSeed"), {}};
        check(seeds.emplace(b.count, b.dataSeed, b.algorithmSeed).second, "Duplicate seed group");
        const auto it = files.find({b.count, b.dataSeed});
        check(it != files.end(), "No dataset for seed " + std::to_string(b.dataSeed));
        const auto& path = it->second;
        if (!cache.contains(path)) {
            cache[path] = loadOrders(path, b.count, inputs);
        }
        b.orders = cache.at(path);
        blocks.push_back(std::move(b));
    }
    check(!blocks.empty() && cache.size() == files.size(), "Dataset and seed plan mismatch");
    return blocks;
}

// 一个 Job 指定一组参数、一种算法和一种调度策略。与一个 Block 组合后运行一场完整仿真。
struct Job {
    Trial trial;
    Strategy strategy;
    const char* name;
    PlanPolicy policy{PlanPolicy::Rolling};
    bool trace{};
};

// 混合算法实验在筛选和确认时运行 GA + N-PSA，最终测试才加入各项对照。
std::vector<Job> makeJobs(const std::vector<Trial>& trials, const std::string& stage,
                          const fs::path& root, std::string& inputs) {
    std::vector<Job> jobs;
    if (stage == "test") {
        check(trials.size() == 1, "Pass exactly one locked parameter row for test");
        const auto& t = trials.front();
        jobs = {{t, Strategy::Greedy, "E1"}, {t, Strategy::Ga, "E2"},
                {t, Strategy::GreedyNpsa, "E3"}, {t, Strategy::GaNpsa, "E4"},
                {t, Strategy::RandomNpsa, "E5"}};
        if (t.id != 11) {
            // 基准独立于当前默认值，使用经校验的第 11 组原始参数及评价次数。
            const auto matrix = loadTrials(root / "GA-L16.csv", true, inputs);
            const auto baseline = std::ranges::find(matrix, 11, &Trial::id);
            check(baseline != matrix.end(), "Missing baseline trial 11");
            jobs.push_back({*baseline, Strategy::GaNpsa, "E6"});
        }
    } else {
        for (const auto& t : trials) {
            jobs.push_back({t, Strategy::GaNpsa, "E4"});
        }
    }
    return jobs;
}

const char* rawHeader =
    "stage,orderCount,caseNumber,dataSeed,repeat,algorithmSeed,position,trial,strategy,"
    "A,B,C,D,E,gaPopulationSize,gaGenerations,gaCrossoverProbability,gaPermutationMutationProbability,"
    "gaAssignmentMutationProbability,gaEliteRate,gaEliteCount,actualEliteRate,gaTournamentSize,"
    "revenue,productionCost,laborCost,penalty,lateOrders,lateRate,finalProfit,gaEvaluations,"
    "neighborEvaluations,gaMs,initializationMs,npsaMs,totalMs\n";
const char* dailyHeader =
    "stage,orderCount,caseNumber,dataSeed,repeat,algorithmSeed,position,trial,strategy,"
    "time,optimizedOrders,initialForecast,finalForecast,gaEvaluations,neighborEvaluations,"
    "gaMs,initializationMs,npsaMs,afterMoveForecast,afterInsertionForecast,"
    "moveImprovements,insertionRounds,swapImprovements\n";

void simulate(std::ostream& out, const Block& block, const Job& job, const std::string& key) {
    auto config = job.trial.config;
    config.orderCount = block.count;
    const bool ga = job.strategy == Strategy::Ga || job.strategy == Strategy::GaNpsa;
    const RollingScheduler scheduler(config);
    const auto start = Clock::now();
    const auto result = scheduler.run(block.orders, job.strategy, block.algorithmSeed, job.policy, job.trace);
    const auto total = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    std::size_t evaluations = 0, neighbors = 0;
    double initialization = 0, search = 0;
    std::ostringstream days;
    days << std::fixed << std::setprecision(6);
    // 一次仿真可能跨多个计划日。只有本轮有待排订单且策略使用 GA 时，才累计一次 GA 求解的评价数。
    for (const auto& day : result.days) {
        const auto n = std::ranges::count(day.before, OrderStatus::Pending)
                     + (job.policy == PlanPolicy::Rolling ? std::ranges::count(day.before, OrderStatus::Scheduled) : 0);
        const auto calls = ga && n > 0 ? job.trial.evaluations : 0;
        evaluations += calls;
        neighbors += day.neighborEvaluations;
        initialization += day.initializationMs;
        search += day.npsaMs;
        days << key << day.time << ',' << n << ',';
        if (n > 0) {
            days << day.convergence.front() << ',' << day.convergence.back();
        } else {
            days << ',';
        }
        days << ',' << calls << ',' << day.neighborEvaluations << ','
             << (ga ? day.initializationMs : 0) << ',' << day.initializationMs << ',' << day.npsaMs << ',';
        ResultWriter::writeNpsaStages(days, day.stages);
        days << '\n';
        if (job.trace) {
            // 同场逐代数据和计划快照随检查点原子保存，重建汇总表时按行首标记分流。
            check(day.gaHistory.size() == (n ? config.gaGenerations + 1 : 0), "Incomplete GA history");
            for (std::size_t i = 0; i < day.gaHistory.size(); ++i) {
                const auto& point = day.gaHistory[i];
                days << '@' << key << day.time << ',' << i << ',' << point.best << ',' << point.mean << '\n';
            }
            for (std::size_t i = 0; i < day.timings.size(); ++i) {
                const auto& t = day.timings[i];
                days << '#' << key << day.time << ',' << result.orders[i].id << ','
                     << kOrderStatusNames[static_cast<int>(day.before[i])] << ',' << t.productionLine + 1
                     << ',' << t.startTime << ',' << t.completionTime << '\n';
            }
        }
    }
    // 一场仿真的利润取所有合同执行完毕后的结算值，逐日预测仅用于分析求解过程。
    const auto& a = result.actual;
    out << std::fixed << std::setprecision(6) << key;
    for (const auto level : job.trial.levels) {
        out << level << ',';
    }
    out << config.gaPopulationSize << ',' << config.gaGenerations << ','
        << config.gaCrossoverProbability << ',' << config.gaPermutationMutationProbability << ','
        << config.gaAssignmentMutationProbability << ",0.02," << config.gaEliteCount << ','
        << double(config.gaEliteCount) / config.gaPopulationSize << ',' << config.gaTournamentSize << ','
        << a.revenue << ',' << a.productionCost << ',' << a.laborCost << ',' << a.penalty << ','
        << a.lateOrderCount << ',' << a.lateOrderRate << ',' << a.profit << ',' << evaluations << ','
        << neighbors << ',' << (ga ? initialization : 0) << ',' << initialization << ','
        << search << ',' << total << '\n' << days.str();
}

// 正交试验入口。screen 筛选全部组合，confirm 用独立数据确认候选，test 用锁定参数比较策略。
void run(int argc, char** argv) {
    fs::path root = u8"论文/GA正交试验设计";
    fs::path output;
    fs::path params;
    std::string stage;
    bool resume = false, checkOnly = false, gaOnly = false, extended = false, algorithms = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help") {
            std::cout << "NPSA_orthogonal --stage screen|confirm|test [--check] [--resume]\n"
                         "  [--design DIRECTORY] [--output DIRECTORY] [--params CSV]\n"
                         "  --ga-only     GA screening/confirmation, rolling vs fixed GA test (default)\n"
                         "  --algorithms Rolling E1, E2, E5 (test only)\n"
                         "  --extended   Hybrid screening/confirmation and extended tests\n"
                         "  confirm/test require a candidate/locked CSV with the GA-L16 header.\n";
            return;
        } else if (arg == "--ga-only") {
            gaOnly = true;
        } else if (arg == "--extended") {
            extended = true;
        } else if (arg == "--algorithms") {
            algorithms = true;
        } else if (arg == "--resume") {
            resume = true;
        } else if (arg == "--check") {
            checkOnly = true;
        } else if (arg == "--stage" && i + 1 < argc) {
            stage = argv[++i];
        } else if (arg == "--design" && i + 1 < argc) {
            root = argv[++i];
        } else if (arg == "--output" && i + 1 < argc) {
            output = argv[++i];
        } else if (arg == "--params" && i + 1 < argc) {
            params = argv[++i];
        } else {
            throw std::invalid_argument("Unknown or incomplete option: " + arg);
        }
    }
    check(stage == "screen" || stage == "confirm" || stage == "test", "Specify --stage screen|confirm|test");
    check(stage == "screen" || !params.empty(), "Specify manually selected --params CSV");
    check(gaOnly + extended + algorithms <= 1, "Choose only one of --ga-only, --algorithms, --extended");
    check(!algorithms || stage == "test", "--algorithms requires --stage test");
    if (output.empty()) {
        output = extended ? "results/orthogonal" : algorithms ? "results/algorithms" : "results/ga";
    }
    output /= stage;
    std::string inputs = stage + "\nN-PSA L=" + std::to_string(Config{}.npsaMaxIterations)
                       + "\n" + rawHeader + dailyHeader;
    const auto trials = loadTrials(params.empty() ? root / "GA-L16.csv" : params, stage == "screen", inputs);
    std::vector<Job> jobs;
    // 论文第 5.4 节比较滚动求解算法，第 5.5 节固定 GA 参数后比较调度策略。
    if (extended) {
        jobs = makeJobs(trials, stage, root, inputs);
    } else if (algorithms) {
        inputs += "Rolling algorithms\n";
        check(trials.size() == 1, "Pass exactly one locked GA trial");
        const auto& t = trials.front();
        jobs = {{t, Strategy::Greedy, "E1"}, {t, Strategy::Ga, "E2"}, {t, Strategy::RandomNpsa, "E5"}};
    } else {
        inputs += "GA only\n";
        if (stage == "test") {
            check(trials.size() == 1, "Pass exactly one locked GA trial");
            jobs = {{trials.front(), Strategy::Ga, "E2", PlanPolicy::Rolling, true},
                    {trials.front(), Strategy::Ga, "Fixed", PlanPolicy::Fixed, true}};
        } else {
            for (const auto& t : trials) {
                jobs.push_back({t, Strategy::Ga, "E2"});
            }
        }
    }
    const auto blocks = loadBlocks(root, stage, inputs);
    const auto total = jobs.size() * blocks.size();
    std::cout << stage << ": " << blocks.size() << " seed groups x " << jobs.size()
              << " = " << total << " simulations\n";
    if (checkOnly) {
        return;
    }
    const auto parts = output / "checkpoints";
    const auto snapshot = output / "inputs.txt";
    if (fs::exists(snapshot)) {
        check(resume, "Results already exist. Use --resume or a fresh --output");
        std::ifstream file(snapshot, std::ios::binary);
        const std::string previous(std::istreambuf_iterator<char>(file), {});
        check(previous == inputs, "Inputs changed. Use a fresh --output");
    } else {
        check(!fs::exists(output) || fs::is_empty(output), "Output directory is not empty");
        fs::create_directories(parts);
        std::ofstream file(snapshot, std::ios::binary);
        file.exceptions(std::ios::badbit | std::ios::failbit);
        file << inputs;
        file.close();
    }
    std::ofstream raw(output / "raw_results.csv"), daily(output / "daily_results.csv");
    raw.exceptions(std::ios::badbit | std::ios::failbit);
    daily.exceptions(std::ios::badbit | std::ios::failbit);
    raw << rawHeader;
    daily << dailyHeader;
    std::ofstream generations, plans;
    if (jobs.front().trace) {
        generations.exceptions(std::ios::badbit | std::ios::failbit);
        plans.exceptions(std::ios::badbit | std::ios::failbit);
        generations.open(output / "generations.csv");
        plans.open(output / "plans.csv");
        const std::string prefix = "stage,orderCount,caseNumber,dataSeed,repeat,algorithmSeed,position,trial,strategy,time,";
        generations << prefix << "generation,best,mean\n";
        plans << prefix << "order_id,status,line,start,end\n";
    }
    std::size_t done = 0, reused = 0;
    const auto start = Clock::now();
    // 同一组内打乱运行顺序，减少固定先后次序对耗时比较的影响。用种子复现顺序，方便断点续跑。
    for (const auto& b : blocks) {
        auto batch = jobs;
        std::mt19937 random(b.dataSeed ^ b.algorithmSeed);
        std::shuffle(batch.begin(), batch.end(), random);
        int position = 0;
        for (const auto& job : batch) {
            std::ostringstream id;
            id << stage << ',' << b.count << ',' << b.caseNumber << ',' << b.dataSeed << ','
               << b.repeat << ',' << b.algorithmSeed << ',' << ++position << ','
               << job.trial.id << ',' << job.name << ',';
            const auto key = id.str();
            const auto path = parts / (std::to_string(done + 1) + ".csv");
            // 每场先写临时文件再改名。续跑只复用完整记录，按相同顺序重建两张汇总表。
            if (fs::exists(path)) {
                ++reused;
            } else {
                auto temp = path;
                temp += ".tmp";
                std::ofstream file(temp);
                file.exceptions(std::ios::badbit | std::ios::failbit);
                simulate(file, b, job, key);
                file.close();
                fs::rename(temp, path);
            }
            std::ifstream file(path);
            std::string summary;
            std::getline(file, summary);
            check(summary.starts_with(key), "Checkpoint does not match " + key);
            raw << summary << '\n';
            if (job.trace) {
                std::string row;
                while (std::getline(file, row)) {
                    if (row.starts_with('@')) {
                        generations << row.substr(1) << '\n';
                    } else if (row.starts_with('#')) {
                        plans << row.substr(1) << '\n';
                    } else {
                        daily << row << '\n';
                    }
                }
            } else {
                daily << file.rdbuf();
            }
            ++done;
            if (done % 10 == 0 || done == total || done == 1) {
                const double seconds = std::chrono::duration<double>(Clock::now() - start).count();
                std::cout << done << '/' << total << " | reused " << reused << " | "
                          << std::fixed << std::setprecision(1) << seconds << " s" << std::endl;
                raw.flush();
                daily.flush();
            }
        }
    }
    raw.close();
    daily.close();
    if (jobs.front().trace) {
        generations.close();
        plans.close();
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        run(argc, argv);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
}
