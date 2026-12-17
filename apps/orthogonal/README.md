# GA 正交试验与论文复现

程序默认使用双层编码 GA。`--ga-only` 仍可显式指定。论文第 5.4 节的三算法对比使用 `--algorithms`，历史混合算法实验使用 `--extended`。三种选项互斥。

## 准备程序与输入

按[根目录说明](../../README.md)完成构建后，在项目根目录执行以下命令。每次重新构建后都需安装，才能更新 `dist` 中的程序。

```powershell
cmake --install build --config Release --prefix dist
./dist/NPSA_orthogonal.exe --help
```

默认设计目录为 `论文/GA正交试验设计/`，可用 `--design DIR` 指定其他目录。请保留以下文件的原始表头和小数格式。

| 输入 | 用途 |
|---|---|
| `GA-L16.csv` | 16 组正交表，含第 11 组基准 |
| `seed-plan.csv` | 各阶段的订单规模、算例、重复编号、数据种子和算法种子 |
| `动态数据集/index.csv` | 按阶段、规模和数据种子定位订单文件 |
| `动态数据集/` 下索引引用的 CSV | 每条订单流的合同、释放时刻和交期 |

`论文/`、`results/` 和 `dist/` 均未纳入 Git。复现论文需要另行准备上述设计资料。常规数据生成器输出的 `manifest.csv` 不能直接替代试验索引。只想运行自生成订单时，可直接使用 `./build/NPSA.exe --runs 1`。

## 1. 筛选与确认参数

```powershell
./dist/NPSA_orthogonal.exe --stage screen --check
./dist/NPSA_orthogonal.exe --stage screen
```

`--check` 只校验输入并显示场数，各阶段都可使用。筛选共 30 条订单流 × 3 个算法种子 × 16 组参数，合计 1,440 场 E2。程序校验五因素四水平正交性、2% 精英保留、锦标赛规模 3 和第 11 组基准。

在 `results/ga/screen/raw_results.csv` 中按 `orderCount`、`dataSeed`、`algorithmSeed` 配对。计算每组相对第 11 组的结算利润差并除以订单数。先对同一订单流的算法种子取均值，再对各规模求均值，最后将三个规模等权汇总。

确认文件 `results/ga/candidates.csv` 沿用 `GA-L16.csv` 的完整表头，放入第 11 组基准、第 16 组筛选最优和第 18 组主效应候选。第 18 组在原表之外，按以下行补充。

```csv
18,4,3,1,4,3,200,200,0.6,0.2,0.15,0.02,4,0.02,3,0,39400
```

```powershell
./dist/NPSA_orthogonal.exe --stage confirm --params results/ga/candidates.csv
```

确认集为 150 个配对块 × 3 组参数，共 450 场。按平均每单增利选优，同分时选平均耗时较短者。程序不自动选择或修改默认参数。论文表 5 选定第 16 组，将完整表头和第 16 组一行保存为 `results/ga/locked.csv`。仅复现正式测试时可直接从 `GA-L16.csv` 提取这两行。

## 2. 复现论文正式测试

以下两条命令先校验场数，去掉 `--check` 后执行。`--params` 必须指向仅含一组参数的 CSV，实际取值以该文件为准。

```powershell
./dist/NPSA_orthogonal.exe --stage test --algorithms --params results/ga/locked.csv --check
./dist/NPSA_orthogonal.exe --stage test --params results/ga/locked.csv --check
```

| 内容 | 策略 | 场数 | 默认输出 |
|---|---|---:|---|
| §5.4 滚动求解算法对比 | 全局贪心 E1、GA E2、随机初始化 N-PSA E5 | 1,350 | `results/algorithms/test/` |
| §5.3、§5.5 收敛性与策略对比 | 滚动 GA E2、固定计划 GA Fixed | 900 | `results/ga/test/` |

每种模式均使用 90 条订单流，每条 5 个算法种子。E1、E5 不调用 GA，参数列仅标记所属对照组。对比两种调度策略时，两组使用同一份参数、订单和种子，只有未开工旧单能否重排不同。

## 3. 输出与续跑

- `raw_results.csv` 每场一行，`trial` 是参数组号，`position` 是配对块内的实际执行顺序。`finalProfit` 是最终结算利润。
- `daily_results.csv` 记录每日优化数量、初末预测利润、耗时及可选的 N-PSA 分阶段指标。预测利润不能跨日相加。无优化任务的日期不参与求解延迟统计。
- 策略对比的 `generations.csv` 记录各代最优和平均适应度。复现第 5.3 节时筛选 `strategy=E2`、`time=48`，每种规模有 150 次第 3 日求解。`plans.csv` 保存两种策略的逐日订单快照。
- `gaEvaluations` 按非空 GA 调用次数与 `P + G × (P − K)` 计算。第 16 组每次 59,000 次评价。`initializationMs` 已包含 `gaMs`，`totalMs` 为整场仿真耗时，排除文件读写。时间单位为毫秒。

中断后用相同命令追加 `--resume`。保留 `inputs.txt` 和 `checkpoints/`，程序会核对输入、重建汇总表并补算缺失场次。每个目录只运行一个进程，运行前关闭占用 CSV 的表格软件。更换输入、程序版本或重新计时请指定新目录，如 `--output results/new-run`，程序会自动追加阶段名。旧版指定过输出目录时，续跑需传入同一路径。

## 扩展研究：混合算法

各阶段显式添加 `--extended`，输出到 `results/orthogonal/<阶段>/`。筛选与确认运行 GA + N-PSA（E4）。测试包含 E1～E5，另从正交表读取原始第 11 组作为 E6（GA + N-PSA，单次 GA 评价 19,700 次）。锁定第 11 组时省略重复的 E6。

```powershell
./dist/NPSA_orthogonal.exe --stage test --extended --params results/orthogonal/locked.csv --check
```

历史混合试验的 `results/orthogonal/locked.csv` 使用第 17 组，排列和分配变异概率分别为 0.20、0.15，共 2,700 场。该文件与论文的 `results/ga/locked.csv` 分开保管。
