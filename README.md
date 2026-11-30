# TJU Cache Simulator

天津大学计算机科学与技术学院《系统能力综合实践 / 计算机体系结构》实验工程一：**可配置单级 Cache 与两级非包含 Cache + Victim Cache 仿真器**，以及基于强制缺失下界剪枝的完整设计空间探索（DSE）与性能分析报告。

## 目录结构

```text
tju-cache-simulator/
├── proj1-1/src/           # 实验一（单级通用 Cache：LRU / 动态老化 LFU × WBWA / WTNA）
│   ├── main.cc
│   ├── cache.h
│   ├── cache.cc
│   ├── sim_input.h
│   └── Makefile
├── proj1-2/src/           # 实验二（两级非包含 L1 + Victim Cache + L2）
│   ├── main.cc
│   ├── cache.h
│   ├── cache.cc
│   ├── sim_input.h
│   └── Makefile
├── analysis/              # 批量并行回放驱动与下界剪枝 DSE 脚本
│   ├── batch.cc
│   └── search.py
├── data/                  # 5,756 组单级设计空间仿真原始数据与搜索计数
│   ├── experiments.csv
│   └── search_counts.csv
└── report/                # 完整实验报告（23 页 PDF）
    └── Cache存储体系设计与性能分析实验报告.pdf
```

## 核心功能与特性

- **单级通用 Cache（`proj1-1`）**
  - 支持任意正整数相联度（如 1、2、3、4、8 路等，仅要求块大小与组数为 2 的幂次）
  - 支持 **LRU** 与 **动态老化 LFU（LFU with Dynamic Aging）** 两种替换策略
  - 支持 **WBWA**（写回 + 写分配）与 **WTNA**（写直达 + 写不分配）两种写策略
- **两级非包含 Cache + Victim Cache（`proj1-2`）**
  - 支持 `L1 + L2`、`L1 + VC`、`L1 + VC + L2` 灵活开关配置（`VC_SIZE=0` 或 `L2_SIZE=0` 关闭对应结构）
  - 严格遵循非包含写回优先顺序（先驱逐/写回脏块，再向下一级发出读请求）与 LRU 次序输出
- **输入健壮性与跨位宽兼容**
  - `sim_input.h` 对参数合法性、组数为 2 的幂次及逐行轨迹格式做完整检查
  - 采用 `-std=gnu++98 -O3 -Wall -Wextra` 与定宽整数 `uint32_t`/`uint64_t`，32 位与 64 位 Ubuntu 均零警告通过全部 10 组官方验证集（`ValidationRun1~5` 与 `Validation6~10_PartB`，`diff -iw` 零差异）

## 编译与运行

在 Linux / WSL Ubuntu 环境下编译：

```bash
# 单级 Cache 仿真器
cd proj1-1/src
make clean && make
./sim_cache <L1_BLOCKSIZE> <L1_SIZE> <L1_ASSOC> <REPL_POLICY> <WRITE_POLICY> <trace_file>
# 示例：./sim_cache 16 16384 1 0 0 gcc_trace.txt

# 两级 Cache + Victim Cache 仿真器
cd proj1-2/src
make clean && make
./sim_cache <BLOCKSIZE> <L1_SIZE> <L1_ASSOC> <VC_SIZE> <L2_SIZE> <L2_ASSOC> <trace_file>
# 示例：./sim_cache 64 8192 2 1024 16384 4 perl_trace.txt
```

其中单级策略参数：`REPL_POLICY`（`0` = LRU，`1` = 动态老化 LFU），`WRITE_POLICY`（`0` = WBWA，`1` = WTNA）。

## 设计空间探索（DSE）核心结论

在数据容量 $\le 512\text{ KB}$ 的面积约束下，结合强制缺失下界剪枝（全整数精确算术）在每条轨迹 `8,388,520` 个合法配置中证明了全局最优 L1 配置（实测数据见 [`data/experiments.csv`](data/experiments.csv)）：

| 基准测试 | 完整合法空间全局最优配置 | 组数 | 缺失率 | $HT_{L1}$ (ns) | AAT (ns) | 常规 2 的幂次网格最优 AAT |
| :--- | :--- | :---: | :---: | :---: | :---: | :---: |
| `gcc_trace` | **24 KB, 3-way, 64 B** (LRU + WBWA) | 128 | 1.775% | 0.54219 | **0.93269** | 0.94901 (32 KB, 4-way, 64 B) |
| `perl_trace` | **24 KB, 3-way, 64 B** (LRU + WBWA) | 128 | 1.082% | 0.54219 | **0.78023** | 0.80645 (32 KB, 4-way, 64 B) |
| `go_trace` | **6 KB, 3-way, 128 B** (LRU + WBWA) | 16 | 1.532% | 0.55430 | **0.92198** | 0.92925 (16 KB, 2-way, 128 B) |

### 复现设计空间实验

将课程提供的 `gcc_trace.txt`、`perl_trace.txt`、`go_trace.txt` 放入 `proj1-1/traces/` 目录后，在仓库根目录运行：

```bash
python3 analysis/search.py proj1-1
```

脚本会自动编译基于 OpenMP 的批量驱动 `analysis/batch.cc`（直接链接 `proj1-1/src/cache.cc`），重新生成 `data/experiments.csv` 与 `data/search_counts.csv`。
