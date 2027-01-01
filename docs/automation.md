# 第三阶段：构建和部署脚本

从 Ubuntu 项目根目录运行。脚本使用 Bash，并按脚本路径找到项目根目录。命令都可以从其他目录用绝对路径调用。手工构建和板端回归步骤见 [CMake 验收记录](cmake.md)。

| 命令 | 作用 | 是否连接开发板 |
| --- | --- | --- |
| `bash scripts/build.sh host` | 配置 `build-host/`，编译并运行六项 CTest。省略参数时默认执行此项 | 否 |
| `bash scripts/build.sh arm` | 交叉编译到 `build-arm/`，检查 SocketCAN 源文件和六个 ELF，生成校验清单 | 否 |
| `bash scripts/build.sh all` | 先跑本机测试，成功后才执行交叉编译 | 否 |
| `bash scripts/deploy.sh --dry-run` | 检查本地产物、源码与清单，输出计划部署的文件及目录 | 否 |
| `bash scripts/deploy.sh` | 通过 ADB 上传、校验并替换六个程序，不运行程序 | 是 |

脚本使用已有的 [CMake 目标](../CMakeLists.txt)。Ubuntu 端另需 `file` 和 `sha256sum`，实际部署还需 `adb`。本机测试需要 Python 3.7 或更高版本。只用 `build.sh host` 时无需配置 RK3588 工具链。

## 连续反馈采集的验收进度

### 迟到帧离线复现

Ubuntu 离线验收通过。`bash scripts/build.sh host` 通过 CTest 6/6，在 `build-host/` 中运行 `ctest -V -R '^late_reply$'`，两组 `control` 和两组 `STALE reply reproduced` 均报告 `OK`。两条命令退出码均为 0。

[四组实验](m2_motor_query.md#同命令迟到帧离线复现)各覆盖默认和调试模式，保留原有 43 项返回值检查和 38 个反馈场景。Windows 兼容环境也通过 CTest 6/6。以上结果仅验证模拟收发和时钟下的行为，未连接硬件。

### 查询分类与通信统计版

Ubuntu 离线验收已通过。以下三条命令均返回 0，详细回归沿用本机模拟收发和时钟。

| 在项目根目录执行 | 已确认的结果 |
| --- | --- |
| `bash scripts/build.sh host` | CTest 5/5 通过 |
| `(cd build-host && ctest -V -R query_results)` | 43 项返回值检查全部通过 |
| `(cd build-host && ctest -V -R feedback_regression)` | 38 个反馈场景全部通过，各覆盖默认和 `--debug` 两种模式 |

Windows 使用 MSVC、Ninja 和本地兼容头也通过了这五项测试。此版尚未单独确认 `make check`、交叉编译、部署或 RK3588 实测。下文的 4/4 和部署校验 6/6 均对应此前版本。

### RTT 在线汇总版

Ubuntu CTest 4/4 通过，反馈回归的 33 个场景均为 `OK`，覆盖默认和 `--debug` 两种模式。第 30 次请求先收到越界回复时，10 轮在模拟时间 9400 ms 完成。相同请求无回复时，9700 ms 退出，保留 9 行且不输出汇总。

`deploy.sh` 完成本地清单核对、六程序上传、板端 SHA-256 校验 6/6 和正式安装。脚本未启动程序。操作者手动执行 [10 轮板端采集](m2_motor_query.md#rk3588-在线汇总实测)，取得三行汇总。本次日志未单列采集程序退出码。下方其他版本各自保留当时的结果。

### 单次查询耗时版

Ubuntu CTest 4/4 通过，[反馈回归](m2_motor_query.md#单次查询耗时回归) 的 29 个场景均报告 `OK`。默认和 `--debug` 两种模式均已覆盖。正常场景模拟时间为 9300 ms，位置无回复或持续干扰时均在 4600 ms 退出。

`deploy.sh` 通过本地产物与清单检查，六个程序全部上传并通过板端 SHA-256 校验（6/6），随后完成安装。脚本没有启动程序。操作者在 `/robot_platform/cmake/` 手动执行 `./test_motor_feedback 100 1`，取得 [10 轮 RTT 实测数据](m2_motor_query.md#rk3588-单次查询耗时实测)。本次日志没有单独记录采集程序的退出码。

### 反馈时间戳版

此前 Ubuntu 本机 CTest 4/4 通过，[连续采集回归](m2_motor_query.md#连续反馈采集) 的 22 个场景全部通过，模拟时间符合预期。下方历史记录中的 5/5 仅覆盖加入 `test_motor_feedback` 前的五个程序。

时间戳版的构建、部署和板端静止采集均已验收。交叉编译和预检的退出码与板端程序的退出码分别记录。

| 环节 | 通过依据 | 当前状态 |
| --- | --- | --- |
| [交叉编译与预检](#2-交叉编译与部署预检) | 六个 AArch64 程序构建成功，部署预检符合预期 | 已通过，退出码 0 |
| [ADB 部署](#3-通过-adb-部署) | 六项 SHA-256 校验全部通过，脚本完成安装 | 已通过，包含 `test_motor_feedback` 的六个程序均校验成功（6/6） |
| [板端静止采集](#4-板端静止连续采集) | 完整 10 轮、时间顺序正确、与驱动器显示一致、退出码 0 | 已通过，[10 轮输出及节拍](m2_motor_query.md#rk3588-静止连续采集实测)已核对，屏幕显示 0°、0 rpm，程序退出码 0 |

## 加入日志开关前的验收结果（含转速查询）

| 环节 | 实测结果 |
| --- | --- |
| Ubuntu 离线回归 | CTest 3/3 通过，状态、位置、转速三个查询程序均显示 `OK`，退出码 `0` |
| ARM 交叉构建 | `build.sh arm` 输出 `Verified 5 AArch64 programs in build-arm/` |
| ADB 正式部署 | `deploy.sh` 完成五项板端 SHA-256 校验，将程序安装到 `/robot_platform/cmake/` |
| 部署后运行 | 脚本未自动启动程序。随后手动运行板端测试程序，结果符合预期 |

板端校验输出如下。

```text
test_can_send: OK
test_can_recv: OK
test_motor_status: OK
test_motor_position: OK
test_motor_speed: OK
```

以上五项 `OK` 确认上传内容与本机产物一致。实机零转速与板端越界帧恢复均已验证，详见 [M2 实时转速查询](m2_motor_speed.md)。

## 首轮验收结果（加入转速查询前）

首轮四个程序已通过从 Ubuntu 构建到 RK3588 正式部署的验收。下表保留当时的实测记录。

| 环节 | 实测结果 |
| --- | --- |
| Ubuntu 本机测试 | `position_parse` 和 `query_regression` 均通过 |
| 交叉编译与预检 | 修正 PIE 识别问题后，四个 AArch64 程序均通过检查，生成非空的 `build-arm/deploy.sha256`，`deploy.sh --dry-run` 返回 0 |
| 正式部署 | 运行 `deploy.sh` 经 ADB 部署到 `/robot_platform/cmake/`。板端对 `test_can_send`、`test_can_recv`、`test_motor_status`、`test_motor_position` 逐一进行 SHA-256 校验，4/4 通过 |
| 部署后运行 | 在 RK3588 上分别运行 `test_motor_status 100 1` 和 `test_motor_position 100 1`，两项查询均符合预期 |

文件校验确认板端收到的程序与本机构建产物一致。最后两项查询由操作者单独运行，用来确认部署后的程序能通过 `can0` 与电机通信。完整的超时、干扰和短帧恢复回归见 [CMake 验收记录](cmake.md)。

## 1. 先验证本机入口

```sh
bash scripts/build.sh host
echo $?
```

脚本会检查 `position_parse`、`speed_parse`、`query_results`、`query_regression`、`feedback_regression` 和 `late_reply` 是否齐全。六项均应通过，退出码为 `0`。进入 `build-host/` 后可用 `ctest -V -R '^late_reply$'` 查看四组迟到帧对照，用 `ctest -V -R 'query_results|feedback_regression'` 查看[函数返回值和逐场景结果](m2_motor_query.md#查询结果分类与通信统计)。部署脚本不会读取模拟程序。

加入转速查询前，Ubuntu 已通过 `host` 验收。另一次从 `scripts/` 执行 `./build.sh all` 时，两个测试也都通过，CTest 共耗时 0.17 s。随后 ARM 分支完成四个目标的链接，在检查第一个文件时遇到下述格式兼容问题。

## 2. 交叉编译与部署预检

```sh
bash scripts/build.sh arm && bash scripts/deploy.sh --dry-run
```

默认工具链与 [手工交叉编译](cmake.md) 一致。若 SDK 不在默认路径，可运行 `TOOLCHAIN_DIR=/实际工具链目录 bash scripts/build.sh arm`。已有 CMake 构建目录会缓存路径，切换编译器时应使用干净的构建目录。

[构建脚本](../scripts/build.sh) 在每次 ARM 构建开始时使旧清单失效。编译通过后，检查 `compile_commands.json` 包含 `src/can.c` 且排除 `tests/query_fixture.c`，并确认六个文件都是 AArch64 的 64 位小端可执行文件。[共用检查函数](../scripts/arm_artifacts.sh) 为程序、相关源码、头文件和构建配置计算 SHA-256，结果保存在 `build-arm/deploy.sha256`。

预检应列出 `test_can_send`、`test_can_recv`、`test_motor_status`、`test_motor_position`、`test_motor_speed`、`test_motor_feedback` 和目标目录 `/robot_platform/cmake/`。缺少清单、程序架构不符或内容发生变化时，先重新运行 `bash scripts/build.sh arm`。仅执行手工 CMake 构建不会生成这份脚本清单。

### 排查链接成功后出现的架构报错

一次 Ubuntu 实测中，`file -b build-arm/test_can_send` 输出了 `ELF 64-bit LSB shared object, ARM aarch64`，后面带有 `interpreter /lib/ld-linux-aarch64.so.1`。原脚本只接受含 `executable` 的描述，因此在生成清单之前退出。随后的部署因清单为空而停止，没有访问开发板。

位置无关可执行文件（PIE）和共享库都可能使用 `ET_DYN` 类型。脚本现兼容上述带解释器路径的 AArch64 描述，继续拒绝不带解释器的普通共享库、错误架构和可重定位目标文件。这个检查只用于筛选构建产物，程序能否加载仍以板端运行为准。参考 [GNU ld 对 PIE 的说明](https://sourceware.org/binutils/docs/ld/Options.html) 和 [ELF 的 PT_INTERP 定义](https://man7.org/linux/man-pages/man5/elf.5.html)。

可在项目根目录执行 `bash tests/check_arm_artifacts.sh` 回放不同的 `file` 输出。修复后应重新运行 `arm` 构建和 `--dry-run`，确认清单非空且预检成功。无需改变 PIE 编译选项或手工填写校验清单。

## 3. 通过 ADB 部署

确认目标板已经连接，且没有其他人在更新同一目录。单设备直接运行以下命令。

```sh
bash scripts/deploy.sh
```

有多台设备时，先用 `adb devices` 确认序列号，再运行 `ANDROID_SERIAL=目标设备序列号 bash scripts/deploy.sh`。

[部署脚本](../scripts/deploy.sh) 锁定设备序列号，在 `/robot_platform/cmake/` 下新建临时目录。板端需支持 `mktemp -d`、`sha256sum -c -`、`chmod`、`mv` 和 `rmdir`。所有文件传输和内容校验成功后，才设置执行权限并移动到目标目录。脚本不配置 `can0`、不发送 CAN 帧，也不会启动任何测试程序。

若上传或校验失败，正式目录中的原程序保持不变，终端显示的临时目录可能保留以便排查。最后移动六个文件的步骤不是原子操作。如果该步骤中断，应先重新完成整次部署，再进行板端实验。

## 4. 板端静止连续采集

完成部署后，在 RK3588 终端查看接口。保持 Y57 静止，使用已验证的 X 固件、地址 1 和校验字节 `0x6B`。暂停其他向同一设备发请求的程序和模拟回复程序。

```sh
ip -details link show can0
```

确认接口已启用、速率为 `bitrate 500000`，且没有 `BUS-OFF`。若配置不符，先核对 [Y57 接口配置](../README.md#在板端读取-y57-状态实时位置和转速)。首次采集使用默认模式，直接运行部署目录中的程序。

```sh
cd /robot_platform/cmake && ./test_motor_feedback 100 1
echo $?
```

保留完整输出、退出码和驱动器屏幕读数，按下列标准核对。

- 从 `round [01]` 到 `round [10]` 连续输出 10 行，每行包含四个状态位、角度、转速、三个完成时间戳和三个 RTT。无超时、通信或取时错误，退出码为 `0`。
- 全部成功后，按 `status`、`position`、`speed` 顺序打印三行 RTT 汇总，各有 `count=10` 和 `min/avg/max`。平均值按未舍入样本计算。提前失败时保留此前完整行，跳过 RTT 汇总。
- 最后按相同顺序打印三行查询统计。正常完成时每条命令均为 `attempts=10 success=10` 和 `rate=100.00%`。采集中途失败时也要核对已发起的查询、超时、其他错误和测量错误，未发起查询的命令显示 `rate=N/A`。
- 转速与静止读数一致，位置与驱动器显示相符。静止时角度可以非零，状态位按实际工况核对。
- 每轮满足 `0 ≤ t_status_ms ≤ t_position_ms ≤ t_speed_ms`，下一轮状态时间不早于上一轮转速时间。相邻两轮同一字段通常相差约 1000 ms。首轮立即开始，10 轮只有 9 个计划间隔。若出现约 2 秒或更长的间隔，保留原始数据排查跳周期或调度延迟。

三个时间戳记录主机完成查询的时刻。板端无需匹配模拟器的 100 ms 间隔或 9300 ms 总耗时。若程序非零退出，保留已完成的行和第一条错误，先核对失败轮次、命令和接口状态。
