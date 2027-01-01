# 机器人关节控制平台

RK3588 通过 Linux SocketCAN 查询 Y57 电机状态、实时位置和转速。静止时实测收到 `35 00 00 00 6B`，与驱动器屏幕的 0 rpm 一致。状态查询已通过正常应答、空闲地址无应答和持续收到错误功能码三项测试。位置查询已读到驱动器返回的 `0.0°`。在板端回环测试中，程序跳过 6 字节短帧，随后从 7 字节模拟回复中解析出 `-29.1°`。真实非零角度和运动中的转速仍待实机核对。

三条查询命令共用 [请求应答流程](docs/m2_motor_query.md)。状态和位置的 Makefile 和 CMake 两个版本均已通过 Ubuntu 离线测试、AArch64 交叉编译及 RK3588 板端回归，覆盖正常应答、空闲地址超时、持续干扰和短帧后恢复。实验细节见 [M2 状态查询与本地回环](docs/m2_motor_status.md)、[M2 实时位置查询](docs/m2_motor_position.md)、[M2 实时转速查询](docs/m2_motor_speed.md) 和 [开发记录](docs/record.md)。

## 实机验证进度

| 链路 | 实测结果 |
| --- | --- |
| RK3588 ↔ PC（ZDT_CANable 1.0） | 1 Mbit/s 下完成双向收发 |
| PC ↔ Y57_V3.0 | 读取状态和版本，使用厂家 X 上位机完成 8° 相对运动，电机转动且屏幕角度相应变化 |
| RK3588 ↔ Y57_V3.0 | 500 kbit/s 下查询状态收到 `3A 03 6B`，查询实时位置收到 `36 00 00 00 00 00 6B`，静止时查询转速收到 `35 00 00 00 6B` |
| RK3588 静止连续采集 | [1 Hz 在线汇总实测](docs/m2_motor_query.md#rk3588-在线汇总实测) 完成 10 轮，状态、位置、转速的平均应用层 RTT 分别为 0.679、0.726、0.696 ms。位置 `-0.0°`、转速 `0.0 rpm` |
| RK3588 板端双进程回环 | 状态查询在持续干扰下按时超时。位置查询跳过短帧。转速查询拒绝越界值 500.1 rpm 后接受下一帧，仅输出一次模拟转速 `-29.1 rpm` |

本次使用 57-76 长款步进电机（2 N·m）。驱动器屏幕确认运行 X 固件，设备地址为 `1`，校验字节为 `0x6B`。下文的 Y57 示例均为只读查询。

## 代码入口

| 文件 | 用途 |
| --- | --- |
| [include/can.h](include/can.h)、[src/can.c](src/can.c) | 管理 SocketCAN 套接字，在 `can0` 上收发经典 CAN 帧 |
| [tests/test_can_send.c](tests/test_can_send.c) | 从命令行解析帧参数，发送一帧后退出 |
| [tests/test_can_recv.c](tests/test_can_recv.c) | 阻塞接收并逐帧打印，按 `Ctrl+C` 退出 |
| [tests/test_motor_status.c](tests/test_motor_status.c) | 发送一次状态查询，匹配回复并解析状态，等待预算为 500 ms |
| [tests/test_motor_position.c](tests/test_motor_position.c) | 单进程发送 `36 6B`，按实际帧长解析位置，等待预算为 500 ms |
| [tests/test_motor_speed.c](tests/test_motor_speed.c) | 单进程发送 `35 6B`，从五字节回复中解析带符号的转速，单位为 rpm |
| [tests/test_motor_feedback.c](tests/test_motor_feedback.c) | 复用一个 CAN 句柄，按 1 Hz 执行 10 轮状态、位置和转速查询。逐轮输出完成时间戳与应用层 RTT，全部成功后[按命令汇总 RTT](docs/m2_motor_query.md#按命令在线汇总-rtt)，退出时报告[各命令查询结果](docs/m2_motor_query.md#查询结果分类与通信统计) |
| [tests/motor_query_cli.c](tests/motor_query_cli.c) | 共用 ID、帧类型和日志参数解析，管理单次查询的设备开关 |
| [include/motor_query.h](include/motor_query.h)、[src/motor_query.c](src/motor_query.c) | 发送一次请求，按固定截止时间等待，匹配完整 ID，将有效数据长度传给对应的解析回调 |
| [include/motor_protocol.h](include/motor_protocol.h)、[src/motor_protocol.c](src/motor_protocol.c) | 校验回复，解析四个状态标志、X 固件的实时角度和转速 |
| [tests/test_motor_position_parse.c](tests/test_motor_position_parse.c) | Ubuntu 本机离线解析样例，编译方法见 [位置查询记录](docs/m2_motor_position.md) |
| [tests/test_motor_speed_parse.c](tests/test_motor_speed_parse.c) | 离线检查 X 固件的全部合法转速幅值、符号和异常输入 |

## 选择构建方式

**Ubuntu 离线回归已通过 CTest 6/6。** 在查询分类与通信统计版（`01362e1`）的 43 项函数返回值检查和 38 个反馈场景基础上，新增了 [迟到帧实验](docs/m2_motor_query.md#同命令迟到帧离线复现)。Ubuntu 和 Windows 模拟均显示，超时后再次查询位置时，旧回复在新请求发送前、发送后到达都可能被当成本次结果。正式采集仍在首次失败时退出。

最新的板端实测对应 `m2.2-feedback`（RTT 在线汇总版）。该版通过 SHA-256 校验 6/6，完成 10 轮真实电机静止采集。各版本的环境和结果见[验收记录](docs/automation.md#连续反馈采集的验收进度)。

在 Ubuntu 项目根目录运行 [构建与部署脚本](docs/automation.md)。仅运行离线回归用 `bash scripts/build.sh host`。需要同时交叉编译和部署预检时运行以下命令。

```sh
bash scripts/build.sh all && bash scripts/deploy.sh --dry-run
```

预检只检查本地文件。确认目标板后运行 `bash scripts/deploy.sh`，程序会安装到 `/robot_platform/cmake/`。脚本不会启动程序。复用下文板端示例时，将程序路径中的 `/tmp/` 换成 `/robot_platform/cmake/`。

手工配置、构建和回归步骤见 [CMake 说明](docs/cmake.md)。下文保留 Makefile 的 `build/` 和 `/tmp/` 示例，便于对照。

## 在 Ubuntu 上离线检查单次查询和连续采集

使用 GNU Make、本机 C 编译器、Linux CAN 头文件和 Python 3.7 及以上版本。在项目根目录执行以下命令，无需连接开发板。

```sh
make check
```

位置和转速解析测试应通过，函数返回值、三条单次查询、连续采集和迟到帧检查均应报告 `OK`。迟到帧实验中的 `STALE reply reproduced` 表示成功复现误配风险。此目标将模拟收发和时钟链接到 `build/host/` 下的程序，不访问 `can0`。`test_query_results` 和 `test_late_reply` 仅供本机使用，部署清单仍为六个程序。

## 交叉编译

在 Ubuntu 虚拟机的项目根目录执行以下命令。Makefile 默认从 `/home/alientek/rk3588/toolchain-6.12` 查找交叉编译器和 sysroot。

```sh
make clean
make
```

若同一工具链安装在其他目录，将第二条命令换成 `make TOOLCHAIN_DIR=/实际安装路径`。该目录应包含 `bin/aarch64-buildroot-linux-gnu-gcc` 和 `aarch64-buildroot-linux-gnu/sysroot`。

## 部署到 RK3588

在能通过 ADB 连接开发板的主机上执行以下命令。

```sh
adb push build/test_can_send /tmp/test_can_send
adb push build/test_can_recv /tmp/test_can_recv
adb push build/test_motor_status /tmp/test_motor_status
adb push build/test_motor_position /tmp/test_motor_position
adb push build/test_motor_speed /tmp/test_motor_speed
adb push build/test_motor_feedback /tmp/test_motor_feedback
adb shell 'chmod +x /tmp/test_can_send /tmp/test_can_recv /tmp/test_motor_status /tmp/test_motor_position /tmp/test_motor_speed /tmp/test_motor_feedback'
```

## 在板端读取 Y57 状态、实时位置和转速

确认开发板与驱动器的 CAN_H、CAN_L 对应连接，终端电阻已配置。以下命令在板端执行，可通过 `adb shell` 进入。使用具有网络配置权限的账户，先将 `can0` 设为这台 Y57 的实测速率。

```sh
ip link set can0 down
ip link set can0 type can bitrate 500000
ip link set can0 up
ip -details link show can0
```

### 查询日志

[日志控制验收已通过](docs/m2_motor_query.md#rk3588-独立收帧与管道刷新已通过)。Ubuntu 三项 CTest 全部通过。RK3588 上已验证转速查询的两种输出模式，独立运行的 `test_can_recv | cat` 能立即显示请求和回复。

单次查询只在成功后输出读数。连续采集将完整轮次和统计写到标准输出，提前失败时仍报告已发生的查询和测量错误。超时、通信错误和参数错误始终写到标准错误。排查丢帧或拒帧时，在命令末尾加 `--debug`，例如 `/tmp/test_motor_speed 100 1 --debug`。原始接收帧、拒帧原因及解析返回值也写到标准错误。独立的 `test_can_recv` 始终逐帧显示并刷新。

### 单进程查询状态

在一个板端终端中执行以下命令。第一个参数 `100` 是十六进制 CAN ID，设备地址 `1` 左移 8 位得到 `0x100`。第二个参数 `1` 选择扩展帧。

```sh
/tmp/test_motor_status 100 1
echo $?
```

以实测回复 `3A 03 6B` 为例，默认输出如下。程序成功时退出码应为 `0`，超时或通信出错时应为非零。

```text
Enabled         : 1
Reached         : 1
Stalled         : 0
Stall protected : 0
```

状态字节随电机状态变化。匹配到目标扩展 ID、长度 3、数据 `3A XX 6B` 后才输出四个标志。若总线上只有地址 1 的驱动器，可用 `time /tmp/test_motor_status 200 1` 查询空闲地址 2，检查是否约 500 ms 后超时退出。

### 单进程查询实时位置

```sh
/tmp/test_motor_position 100 1
echo $?
```

一次零位实测收到 `36 00 00 00 00 00 6B`，当前默认输出 `angle = 0.0°`，进程退出码为 `0`。调试模式下的 `ret` 表示当前帧的解析结果。若收到同 ID 的无效帧，程序会继续等待，只有解析成功才打印角度。详见 [位置查询实测与长度错误排查](docs/m2_motor_position.md)。

### 单进程查询实时转速

```sh
/tmp/test_motor_speed 100 1
echo $?
```

回复格式为 `35 SS VH VL 6B`。`SS` 取 `00` 或 `01` 表示正负，后两字节按大端拼成幅值。X 固件以 0.1 rpm 为单位，解析器接受 `0x0000` 到 `0x1388`。静止时预期输出 `rpm = 0.0 rpm`，成功退出码为 `0`。真实非零转速仍待运动实验核对。

### 分开收发，核对状态原始帧

打开两个板端终端，先在终端 1 启动接收，再在终端 2 发送一次。任选一行即可复现实验。

| 工具 | 终端 1 接收 | 终端 2 发送 |
| --- | --- | --- |
| 项目测试程序 | `/tmp/test_can_recv` | `/tmp/test_can_send 100 1 2 3A 6B` |
| can-utils | `candump can0` | `cansend can0 00000100#3A6B` |

设备地址 `1` 对应这条单帧请求的扩展 ID `0x00000100`。项目接收程序的输出示例如下。

```text
00000100  [002]  3a 6b
00000100  [003]  3a 03 6b
```

第一行是本机发出的请求，第二行是驱动器回复。验收时检查是否收到同一 ID、长度为 3 的 `3A XX 6B`。中间的状态字节随电机状态变化，示例中的 `03` 表示已使能且已到位。若只看到两字节请求，仍需排查回包。

## 发送程序用法

```text
test_can_send <ID> <帧类型> <DLC> [数据字节...]
```

| 参数 | 格式 |
| --- | --- |
| ID | 十六进制，标准帧上限 `7FF`，扩展帧上限 `1FFFFFFF` |
| 帧类型 | `0` 为标准帧，`1` 为扩展帧 |
| DLC | 十进制，范围 0～8 |
| 数据字节 | 每个字节为十六进制 `00`～`FF`，以空格分隔，数量必须等于 DLC |

### 与 PC 双向测试

仅连接开发板和 PC 的 USB-CAN 适配器时，将上述配置命令中的速率换为 `1000000`，PC 端也设为 1 Mbit/s。

1. 板端执行 `/tmp/test_can_send 1 1 2 01 02`，PC 应收到扩展帧 `0x00000001`，数据为 `01 02`。
2. 板端执行 `/tmp/test_can_recv`，从 PC 连续发送多帧，核对板端打印的 ID、长度和数据。
