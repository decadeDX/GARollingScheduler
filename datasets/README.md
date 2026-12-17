# 实验数据集

在项目根目录执行以下命令。生成的 CSV 不提交到 Git。`--seed` 指定第一组数据种子，后续每组加 1。重复使用相同输出目录会覆盖同名文件，不同规模可分别指定 `--output`。

## 五日动态订单流

```powershell
./build/NPSA_dataset_generator.exe --dynamic --orders 90 --count 50 --seed 20261207 --output datasets
```

文件位于 `datasets/dynamic/`，包括 `dataset_0001.csv` 到 `dataset_0050.csv` 及 `manifest.csv`。`--orders` 是每条订单流五天累计订单数。论文的低、中、高负载工况分别为 30、60、90 单。

清单中每组数据按释放日记录 5 行。`order_count` 和 `pieces` 是当日新增订单数与件数，`line_hours` 是加工所需生产线工时，`capacity_ratio` 为工时除以三条线合计的 72 小时，不含积压和换型等待。

常规实验程序用相同生成器在内存中生成订单。相同订单规模和数据种子可复现同一批订单。正式试验另需正交表、种子表和订单流索引，见[正交试验说明](../apps/orthogonal/README.md)。

## 静态数据集（扩展实验）

```powershell
./build/NPSA_dataset_generator.exe --count 500 --seed 20261207 --output datasets
```

省略参数时默认生成 `datasets/dataset_0001.csv` 至 `dataset_0500.csv` 和 `datasets/manifest.csv`。每组 30 单，三类产品各 10 单，首日可排产和次日释放的订单各 15 单，截止时间为 1～5 天的订单各 6 单。件数按均值 175、标准差 50 的正态分布抽样，取整后保留 50～300 件。清单汇总每组的种子、件数统计、产品计数、释放时间和交期分布。
