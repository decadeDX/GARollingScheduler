# GA 正交试验运行说明

在项目根目录打开 PowerShell。程序从 `论文/GA正交试验设计` 读取 GA-L16.csv、seed-plan.csv 和动态数据集/index.csv。使用项目生成的简单 CSV，保留列名和小数格式。要重新构建时，可用 `cmake --build build --config Release --target NPSA_orthogonal`，可执行文件位于对应的构建目录。

## 运行筛选

```powershell
.\dist\NPSA_orthogonal.exe --stage screen --check
.\dist\NPSA_orthogonal.exe --stage screen
```

第一行只校验输入并显示场数，第二行才执行。当前设计共 30 个算例、每例 3 次算法重复、每次 16 组参数，共 1,440 场 E4。每个配对块按数据种子和算法种子生成执行顺序，position 表示实际顺序，trial 表示参数编号。核对 2% 精英保留、锦标赛规模 3、第 11 组基准和五因素四水平正交性。

中断后用下面的命令继续。请关闭打开输出 CSV 的 Excel 窗口，同一目录只运行一个进程。

```powershell
.\dist\NPSA_orthogonal.exe --stage screen --resume
```

结果在 `results/orthogonal/screen/`。完成每场后先保存独立检查点。续跑会核对输入快照，再按原顺序从检查点重建汇总表，仅重算未完成场次。保留 `inputs.txt` 和 `checkpoints/`。换输入、程序版本或重新计时请用新的 `--output results/another-run`，程序会在下面自动加阶段名。替代输入根目录用 `--design` 指定。

## 手动筛选

- `raw_results.csv` 每场一行。以 orderCount、dataSeed、algorithmSeed 配对，对每组计算 (finalProfit − 同块第 11 组 finalProfit) / orderCount。先对同一算例的算法种子取均值，再求各规模均值，30、60、90 单三个规模等权。
- `daily_results.csv` 保存每日优化数量、初末预测利润和耗时。N-PSA 另记录跨线和插入后的预测利润、跨线改进次数、插入轮数和相邻交换改进次数。预测利润不能跨日相加。无优化任务的日期不参与求解延迟统计。输入快照包含 N-PSA 的插入轮数上限，旧版检查点需另存，不能混用。
- `gaEvaluations` 按非空 GA 调用次数与 P + G × (P − K) 计算。初始化时间 initializationMs 已含 gaMs，不能重复相加。totalMs 为整场滚动仿真时间，排除文件读写。耗时单位为毫秒。

## 手动指定确认和测试参数

在项目根目录创建 `candidates.csv`，保留 GA-L16.csv 的完整表头及自己选定的候选行，建议包含第 11 组。若另拼主效应推荐组合，请使用新编号，五个水平与对应参数值一致，精英数 K = P / 50，单次评价数为 P + G × (P − K)，defaultBaseline 填 0。重复组合只保留一份。确认后另存 `locked.csv`，只保留表头和最终选定的一行。

```powershell
.\dist\NPSA_orthogonal.exe --stage confirm --params candidates.csv
.\dist\NPSA_orthogonal.exe --stage test --params locked.csv
```

确认阶段只运行指定的 E4 候选。独立测试对锁定参数运行 E1～E5。E1、E3、E5 不调用 GA，参数列仅标记所属对照组。程序不自动选择参数，也不修改项目默认值。

当前默认参数为第 17 组。正式测试时 E2 和 E4 读取 `results/orthogonal/locked.csv`，单次非空 GA 求解评价 59,000 次。E6 直接从设计目录的 `GA-L16.csv` 读取原始第 11 组，单次评价 19,700 次。正交表随锁定参数一同写入测试输入快照。锁定第 11 组时省略重复的 E6。

```powershell
.\dist\NPSA_orthogonal.exe --stage test --params results/orthogonal/locked.csv --check
.\dist\NPSA_orthogonal.exe --stage test --params results/orthogonal/locked.csv
```

正式独立测试包含 90 条订单流，每条使用 5 个算法种子，每个配对块运行 6 种策略，共 2,700 场。已有完整输出时可用 `--resume` 校验后重建汇总表，重新计时请另设输出目录。
