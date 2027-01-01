# CMake 构建与 CTest 验收

项目保留两套独立的构建入口。[Makefile](../Makefile) 已通过 [重构后的板端回归](m2_motor_query.md)，继续作为对照。[CMakeLists.txt](../CMakeLists.txt) 用不同的构建目录隔离本机模拟测试与板端程序。

| 目录 | 编译环境 | CAN 实现 | 用途 |
| --- | --- | --- | --- |
| `build-host/` | Ubuntu 本机 C 编译器 | `tests/query_fixture.c` | 模拟收发和时钟，仅运行离线测试 |
| `build-arm/` | RK3588 AArch64 工具链 | `src/can.c` | 六个可部署的 SocketCAN 程序 |

两个目录的查询程序同名。部署时只从 `build-arm/` 取 CMake 产物。不要在同一构建目录切换编译器，CMake 会缓存工具链和依赖路径。

## 1 Hz 周期采集验收结果

**迟到帧实验版**已通过 Ubuntu CTest 6/6。新增的 `late_reply` 使用独立入口在超时后继续查询，复现两种误配。正式采集仍在首次失败时退出。详见[离线验收记录](automation.md#迟到帧离线复现)。

**查询分类与通信统计版**已通过 Ubuntu CTest 5/5。新增的 `query_results` 覆盖 43 项函数返回值检查。原有 `feedback_regression` 保留 33 个场景并新增 5 个，全部 38 个场景均通过默认与调试模式。[验收命令和版本范围](automation.md#查询分类与通信统计版)单独记录。仅本机构建新增 `test_query_results`，板端程序清单仍为六项。

**RTT 在线汇总版**通过 Ubuntu CTest 4/4，总耗时 0.71 s。`feedback_regression` 耗时 0.25 s，33 个场景均通过，覆盖默认和调试模式。新增首个样本延迟、末次越界恢复、末次超时及统计精度四项检查。[六程序部署校验通过](automation.md#rtt-在线汇总版)，[板端汇总](m2_motor_query.md#rk3588-在线汇总实测)已与逐轮数据对照。

**单次查询耗时版**通过 Ubuntu CTest 4/4。`feedback_regression` 在 0.22 s 内完成 29 个场景的默认与调试模式检查。0.22 s 是测试进程的运行时间，各场景使用独立的模拟时钟。六个程序已部署并通过板端 SHA-256 校验。参见 [RTT 回归](m2_motor_query.md#单次查询耗时回归) 和 [板端数据](m2_motor_query.md#rk3588-单次查询耗时实测)。

时间戳版已通过 Ubuntu 本机 CTest **4/4**。`position_parse`、`speed_parse`、`query_regression` 保持通过。[`feedback_regression`](m2_motor_query.md#连续反馈采集) 的 22 个场景全部通过，正常、跳过一个及跳过两个计划时刻的模拟总时间分别为 9300、10300、11300 ms。

六个 AArch64 程序交叉编译和部署预检通过，退出码为 0。[正式部署](automation.md#连续反馈采集的验收进度)完成，板端 SHA-256 校验 6/6 通过。部署目录中的 `test_motor_feedback` 完成 [10 轮板端静止采集](m2_motor_query.md#rk3588-静止连续采集实测)，读数与驱动器显示一致，退出码为 0。

## 加入转速查询后的验收结果

Ubuntu 实测 `position_parse`、`speed_parse` 和 `query_regression` 全部通过，CTest 为 3/3，退出码 `0`。详细日志中 `test_motor_status`、`test_motor_position` 和 `test_motor_speed` 分别显示 `OK`，确认三条查询入口都参与了回归。

五个 AArch64 程序已完成交叉构建和 [正式部署](automation.md)，板端校验 5/5 通过，部署后运行符合预期。[板端转速回环](m2_motor_speed.md) 已通过。程序在同一次查询中拒绝越界帧，随后从有效模拟回复中解析出 `-29.1 rpm`。

## 首轮验收结果（加入转速查询前）

首轮 CMake 构建迁移已通过验收。RK3588 使用 `RelWithDebInfo` 构建产物，各场景的行为与 [Makefile 版回归结果](m2_motor_query.md) 一致。

| 环节 | 实测结果 |
| --- | --- |
| Ubuntu 离线测试 | `position_parse` 和 `query_regression` 均通过，CTest 报告 2/2，合计 0.18 s，退出码 `0` |
| RK3588 交叉编译 | 四个程序均为 64 位 AArch64 ELF。编译命令使用 `src/can.c`，未包含 `tests/query_fixture.c`，未生成本机专用的解析测试程序 |
| 板端正常通信 | 两条查询命令均正常启动，状态标志解析正确，实时角度与驱动器屏幕一致。各打印一次结果，无超时报错，退出码均为 `0` |
| 地址 2 无应答 | 状态、位置查询均在约 500 ms 后报告 `Timeout!`，退出码均为 `255`，未输出状态或角度 |
| 持续错误功能码 | 状态查询连续收到 `1F 03 6B` 并拒绝解析。干扰仍在持续时约 500 ms 超时，未输出状态，退出码为 `255` |
| 短帧后恢复 | 位置查询拒绝 6 字节短帧，随后接受 7 字节模拟回复，只打印一次 `-29.1°`，未报超时，`query=0 sender=0` |

`-29.1°` 来自板端本地回环的模拟回复。实机已核对零位读数。后续 `0x35` 查询收到 `35 00 00 00 6B`，与屏幕的 0 rpm 一致。真实非零角度和运动中的转速仍待验证。

## 第一步：Ubuntu 离线回归

准备 CMake 3.16 及以上版本、本机 C 编译器、构建工具、Linux CAN 头文件和 Python 3.7 及以上版本。在项目根目录执行，不需要连接开发板。

```sh
cmake -S . -B build-host -DCMAKE_BUILD_TYPE=Debug
cmake --build build-host --parallel
(cd build-host && ctest --output-on-failure)
echo $?
```

加入迟到帧实验后应看到六项测试通过，最后的退出码为 `0`。

| 测试 | 检查内容 |
| --- | --- |
| `position_parse` | [离线样例](../tests/test_motor_position_parse.c) 验证解析返回值和 `-29.1°` |
| `speed_parse` | [转速解析测试](../tests/test_motor_speed_parse.c) 遍历两种符号和 0～5000 的全部幅值，检查 8 组非法输入及失败时的输出保护 |
| `query_results` | [返回值检查](../tests/check_query_results.py) 通过[本机专用入口](../tests/test_query_results.c) 对照公共查询、单次 CLI 辅助函数和带时间测量的查询，检查返回值、输出对象和收发次数 |
| `query_regression` | [自动化脚本](../tests/check_queries.py) 逐一执行状态、位置和转速程序，覆盖错误帧恢复、超时和异常退出 |
| `feedback_regression` | [连续采集回归](../tests/check_feedback.py) 核对请求顺序、等待目标、时间戳、RTT 和三项通信统计，覆盖中断、错过周期、异常恢复和取时失败退出 |
| `late_reply` | [迟到帧对照](../tests/check_late_reply.py) 使用[本机入口](../tests/test_late_reply.c)复用同一套接字，核对两次请求的返回值、帧来源和未读回复。通过表示当前行为与[复现记录](m2_motor_query.md#同命令迟到帧离线复现)一致 |

在 `build-host/` 运行 `ctest -V -R query_regression` 可查看三个程序各自的 `OK`。转速测试包含 ±29.1 rpm、零速、±500.0 rpm，以及先收到 `0x1389` 越界幅值再收到有效回复的场景。

在没有 Linux 头文件的非 Linux 主机上，默认只构建位置和转速解析测试。仅通过这两项不足以验收 Ubuntu 的完整构建。

## 第二步：RK3588 交叉编译

在 Ubuntu 项目根目录执行。首次配置时指定 [工具链文件](../cmake/rk3588-toolchain.cmake)。

```sh
cmake -S . -B build-arm \
    -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/rk3588-toolchain.cmake" \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-arm --parallel
file build-arm/test_can_send build-arm/test_can_recv \
     build-arm/test_motor_status build-arm/test_motor_position build-arm/test_motor_speed \
     build-arm/test_motor_feedback
```

工具链默认目录为 `/home/alientek/rk3588/toolchain-6.12`。如安装在其他位置，在配置命令中加上 `-DTOOLCHAIN_DIR=/实际安装路径`。工具链目录下需有 `bin/aarch64-buildroot-linux-gnu-gcc` 和 `aarch64-buildroot-linux-gnu/sysroot`。

六个程序均应为 AArch64 的 64 位 ELF。交叉构建不需要 Python。可用下面的命令核对收发模块，输出应包含 `src/can.c`，不应包含 `tests/query_fixture.c`。

```sh
grep -E 'src/can\.c|tests/query_fixture\.c' build-arm/compile_commands.json
```

## 第三步：独立部署与正常通信验证

在 Ubuntu 项目根目录执行。CMake 程序单独放在板端 `/robot_platform/cmake/`，保留原目录中的 Makefile 程序供对照。

```sh
adb shell mkdir -p /robot_platform/cmake
for bin in test_can_send test_can_recv test_motor_status test_motor_position test_motor_speed test_motor_feedback; do
    adb push "build-arm/$bin" /robot_platform/cmake/ || break
done
```

确认六次传输都成功后，用 `adb shell` 进入板端。沿用地址 1 的 Y57 驱动器和 500 kbit/s 的 `can0`，检查接口已启动，再执行三次查询。

```sh
cd /robot_platform/cmake
chmod +x test_can_send test_can_recv test_motor_status test_motor_position test_motor_speed test_motor_feedback
ip -details link show can0
./test_motor_status 100 1
echo $?
./test_motor_position 100 1
echo $?
./test_motor_speed 100 1
echo $?
```

状态标志、角度和转速随电机实际状态变化。核对回复内容、输出次数和各自的退出码，不要求固定角度。

## 第四步：复现板端异常通信回归

先确认地址 2 空闲，并停止其他循环发帧程序。在板端运行 CMake 版本，分别记录 `time` 的 `real` 和紧随其后的退出码。

```sh
cd /robot_platform/cmake
time ./test_motor_status 200 1
echo $?
time ./test_motor_position 200 1
echo $?
time ./test_motor_speed 200 1
echo $?
```

三次查询都应在约 500 ms 后报告 `Timeout!`，退出码均为 `255`，不输出状态、角度或转速。通过后，再在同一目录分别复现 [持续错误功能码](m2_motor_status.md)、[位置短帧恢复](m2_motor_position.md) 和 [转速越界帧恢复](m2_motor_speed.md) 实验。双终端测试时，两个终端都应进入 CMake 部署目录。

## 如何检查构建依赖

`motor_query_cli` 依赖 `motor_query`。后者使用 `motor_protocol` 和 `can_transport`。本机与板端共用查询和解析代码，只有 `can_transport` 的实现随目标环境切换。使用 Makefiles 或 Ninja 生成器时，可在对应构建目录的 `compile_commands.json` 中检查编译命令，确认交叉构建使用的编译器、sysroot 和源文件。
