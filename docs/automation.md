# 构建、回归与板端部署

在 Ubuntu 项目根目录执行第 1～3 步。第 4 步由操作者在 RK3588 上单独执行。脚本不启动板端程序。

## 1. 本机离线回归

需要 Bash、CMake 3.16+、C 编译器、Linux CAN 和 poll 头文件、Python 3.7+。本机构建目录 `build-host/` 链接 [模拟器](../tests/offline/query_fixture.c)，无需连接 `can0`。

```sh
bash scripts/build.sh host
echo $?
# 查看逐场景结果
(cd build-host && ctest -V -R 'query_results|query_regression|feedback_regression|late_reply|control_regression')
```

[构建脚本](../scripts/build.sh) 先核对七项 CTest 是否齐全，全部通过应返回 0。缺少 Linux 头文件的非 Linux 主机可能仅构建两项解析测试。

| 测试 | 检查内容 |
| --- | --- |
| `position_parse` | [离线样例](../tests/offline/test_motor_position_parse.c) 验证解析返回值和 `-29.1°` |
| `speed_parse` | [转速解析测试](../tests/offline/test_motor_speed_parse.c) 遍历两种符号和 0～5000 的全部幅值，检查 8 组非法输入及失败时的输出保护 |
| `control_regression` | [控制回归](../tests/scripts/check_control.py) 核对使能、失能、停止及相对位置的完整帧、发送顺序、确认、拒绝、干扰、超时和收发错误。测试入口只链接本机模拟器 |
| `query_results` | [返回值检查](../tests/scripts/check_query_results.py) 通过[本机专用入口](../tests/offline/test_query_results.c) 对照公共查询、单次 CLI 辅助函数和带时间测量的查询，检查返回值、输出对象和收发次数 |
| `query_regression` | [自动化脚本](../tests/scripts/check_queries.py) 逐一执行状态、位置和转速程序，覆盖错误帧恢复、超时和异常退出 |
| `feedback_regression` | [连续采集回归](../tests/scripts/check_feedback.py) 核对请求顺序、等待目标、时间戳、RTT 和三项通信统计，覆盖中断、错过周期、异常恢复和取时失败退出 |
| `late_reply` | [迟到帧对照](../tests/scripts/check_late_reply.py) 使用[本机入口](../tests/offline/test_late_reply.c)复用同一套接字，核对两次请求的返回值、帧来源和未读回复。通过表示当前行为与[复现记录](m2_motor_query.md#同命令迟到帧离线复现)一致 |

## 2. 交叉编译与部署预检

```sh
bash scripts/build.sh arm && bash scripts/deploy.sh --dry-run
```

也可用 `bash scripts/build.sh all` 顺序执行 host 和 arm。默认工具链位于 `/home/alientek/rk3588/toolchain-6.12`，可用 `TOOLCHAIN_DIR=/实际工具链目录 bash scripts/build.sh arm` 覆盖。切换编译器时使用干净的构建目录。

脚本用 `file` 核对 AArch64 产物，检查 `build-arm/compile_commands.json` 包含 `src/can.c` 且排除模拟器。每次构建先作废旧清单，再为程序和相关构建输入生成 `build-arm/deploy.sha256`。预检不连接开发板。

预检应列出 `test_can_send`、`test_can_recv`、`test_motor_status`、`test_motor_position`、`test_motor_speed`、`test_motor_feedback` 和目标目录 `/robot_platform/cmake/`。缺少清单、程序架构不符或内容发生变化时，先重新运行 `bash scripts/build.sh arm`。仅执行手工 CMake 构建不会生成这份脚本清单。

## 3. 通过 ADB 部署

确认目标板已经连接，且没有其他人在更新同一目录。单设备直接运行以下命令。

```sh
bash scripts/deploy.sh
```

有多台设备时，先用 `adb devices` 确认序列号，再运行 `ANDROID_SERIAL=目标设备序列号 bash scripts/deploy.sh`。

[部署脚本](../scripts/deploy.sh) 锁定设备序列号，在 `/robot_platform/cmake/` 下新建临时目录。板端需支持 `mktemp -d`、`sha256sum -c -`、`chmod`、`mv` 和 `rmdir`。所有文件传输和内容校验成功后，才设置执行权限并移动到目标目录。脚本不配置 `can0`、不发送 CAN 帧，也不会启动任何测试程序。

若上传或校验失败，正式目录中的原程序保持不变，终端显示的临时目录可能保留以便排查。最后移动六个文件的步骤不是原子操作。如果该步骤中断，应先重新完成整次部署，再进行板端实验。

## 4. 板端静止连续采集

在板端用 `ip -details link show can0` 检查接口，确认已启用、速率为 500 kbit/s、没有 `BUS-OFF`。只在需要重新配置且接口空闲时，用有网络配置权限的账户执行以下命令。

```sh
ip link set can0 down
ip link set can0 type can bitrate 500000
ip link set can0 up
ip -details link show can0
```

保持 Y57 静止，暂停其他查询与模拟发送进程。进入部署目录后按需运行，需记录退出码时紧跟目标命令执行 `echo $?`。

```sh
cd /robot_platform/cmake/ || exit 1
./test_motor_status 100 1
./test_motor_position 100 1
./test_motor_speed 100 1
./test_motor_feedback 100 1
echo $?
```

- `100 1` 表示十六进制 ID `0x100` 和扩展帧。查询调试加 `--debug`，测时使用默认模式。
- 当前代码完整运行应有 10 行反馈、3 行 RTT、3 行查询统计，退出码 0。各命令均应为 `attempts=10 success=10`。记录驱动器屏幕读数，核对位置、转速、状态及完成时刻顺序。
- 首轮立即执行，共 9 个计划间隔。失败时保留已完成的轮次、统计、首条错误和退出码。详见 [查询规则与板端数据](m2_motor_query.md)。

## 连续反馈采集的验收进度

| 版本 | 已验证的范围 |
| --- | --- |
| M2.4.3 | Windows 兼容环境 CTest 7/7。模拟第二帧写入失败时返回 -6，不等应答也不重发。模拟第二帧写入耗时 5 ms 且无回复时，总计 505 ms 返回 -2。Ubuntu 和 Y57 控制实测待验证 |
| M2.4.2 | Windows 兼容环境 CTest 7/7，含单帧控制 |
| `04e046b` | Ubuntu 和 Windows 兼容环境 CTest 6/6。Ubuntu 的 host 与迟到帧专项命令均返回 0，含两组对照与两组误配复现 |
| `01362e1` | Ubuntu CTest 5/5，43 项返回值检查、38 个反馈场景通过 |
| `m2.2-feedback` | Ubuntu CTest 4/4，33 个反馈场景通过。六程序部署 SHA-256 校验 6/6，[板端静止 10 轮](m2_motor_query.md#rk3588-在线汇总实测) 有 3 行 RTT 汇总，尚无查询统计 |

最新离线结果与最近一次板端实测来自不同版本。新版 Makefile、交叉编译和板端运行尚未单独确认。

## 手工构建与排错

<details>
<summary>展开 CMake 和 Makefile 对照命令</summary>

```sh
cmake -S . -B build-host -DCMAKE_BUILD_TYPE=Debug
cmake --build build-host --parallel
(cd build-host && ctest --output-on-failure)

cmake -S . -B build-arm \
    -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/rk3588-toolchain.cmake" \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-arm --parallel
```

[Makefile](../Makefile) 另用 `make check` 做离线回归，输出到 `build/host/`。用 `make` 或 `make TOOLCHAIN_DIR=/实际工具链目录` 交叉编译，输出到 `build/`。这两种手工入口都不会刷新部署清单。

</details>

某些 Ubuntu 版本把带解释器的 PIE 可执行文件描述成 `shared object`。[产物检查](../scripts/arm_artifacts.sh) 兼容此格式，仍拒绝普通共享库和错误架构。可用 `bash tests/scripts/check_arm_artifacts.sh` 离线回放。清单失效时重新执行第 2 步。
