# 第三阶段：构建和部署脚本

从 Ubuntu 项目根目录运行。脚本使用 Bash，并按脚本路径找到项目根目录。命令都可以从其他目录用绝对路径调用。手工构建和板端回归步骤见 [CMake 验收记录](cmake.md)。

| 命令 | 作用 | 是否连接开发板 |
| --- | --- | --- |
| `bash scripts/build.sh host` | 配置 `build-host/`，编译并运行四项 CTest。省略参数时默认执行此项 | 否 |
| `bash scripts/build.sh arm` | 交叉编译到 `build-arm/`，检查 SocketCAN 源文件和六个 ELF，生成校验清单 | 否 |
| `bash scripts/build.sh all` | 先跑本机测试，成功后才执行交叉编译 | 否 |
| `bash scripts/deploy.sh --dry-run` | 检查本地产物、源码与清单，输出计划部署的文件及目录 | 否 |
| `bash scripts/deploy.sh` | 通过 ADB 上传、校验并替换六个程序，不运行程序 | 是 |

脚本使用已有的 [CMake 目标](../CMakeLists.txt)。Ubuntu 端另需 `file` 和 `sha256sum`，实际部署还需 `adb`。本机测试需要 Python 3.7 或更高版本。只用 `build.sh host` 时无需配置 RK3588 工具链。

## 连续反馈采集的验收进度

1 Hz 调度版本已通过 Ubuntu 本机 CTest 4/4。[连续采集回归](m2_motor_query.md#1-hz-模拟时钟验收) 的 18 个场景全部通过，正常模拟时间为 9300 ms。当前清单包含六个程序，新增 `test_motor_feedback`。六程序的 AArch64 构建、正式部署和板端采集尚未验收。下方 5/5 是加入连续采集前的板端文件校验记录。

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

应看到 `position_parse`、`speed_parse`、`query_regression` 和 `feedback_regression` 四项通过，退出码为 `0`。脚本会核对 CTest 是否发现全部四项测试。进入 `build-host/` 后可用 `ctest -V -R feedback_regression` 查看[各场景预期](m2_motor_query.md#连续反馈采集)。部署脚本不会读取模拟程序。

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
