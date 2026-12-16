# GA 初始化与 NPSA 优化的多生产线生产调度系统

本项目使用 C++20 实现三条同构生产线上的订单调度实验。GA、全局贪心和随机算法负责生成初始解，NPSA 使用四类插入/交换邻域进行 Best Improvement 局部搜索。所有算法共用同一个 `ScheduleEvaluator`。

## 建模约定

- 时间原点是首个计划日 8:00，计划自然日为 `[0, 24)`、`[24, 48)` 等。
- 到达时间 `<= 0` 的订单在时间 0 释放；时间 0 后到达的首批订单在时间 24 释放。
- 第一个订单无需等待产品切换边界。相邻订单产品不同时，从“上一订单完成时间”和“本订单释放时间”的较大值等待到下一个 4 小时边界。
- 跨自然日的实际加工区间按日拆分计薪；产品切换等待不计入工资。
- 加班工时指标是每条生产线每天超过 8 小时的实际加工时长；工资仍按题目给出的 4 小时块公式计算。
- 随机数据中恰好一半订单可进入首日计划，另一半在首日 8:00 后到达；截止时间仍按总要求从首个计划时刻起 1～5 天生成。

## 构建

```powershell
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## 运行实验

默认对同一订单数据使用 30 个固定种子运行 E1～E5：

```powershell
./build/NPSA.exe
```

也可以先用较小次数试运行：

```powershell
./build/NPSA.exe --runs 1 --seed 20261207 --output results
```

输出文件：

- `orders.csv`：本次实验的统一订单数据。
- `summary.csv`：五组实验的利润、延期、加班、负载、耗时和 NPSA 搜索指标。
- `schedules.csv`：每次实验最终计划中每个订单的生产线、位置、开始与完成时间。
- `convergence.csv`：各次 NPSA 的利润收敛序列。

## 生成批量测试数据集

独立程序 `NPSA_dataset_generator` 默认在 `datasets/` 中生成 500 组数据，每组包含 30 个订单：

```powershell
./build/NPSA_dataset_generator.exe
```

订单数量使用 `[50, 300]` 范围内的截断正态分布，均值为 175，标准差为 50。每组数据都包含三种产品各 10 个订单、15 个首日可排产订单、15 个次日释放订单，以及截止时间为 1～5 天的订单各 6 个。

生成参数可以调整：

```powershell
./build/NPSA_dataset_generator.exe --count 500 --seed 20261207 --output datasets
```

目录中的 `manifest.csv` 汇总每组数据的随机种子、数量均值/标准差和各类覆盖计数。
