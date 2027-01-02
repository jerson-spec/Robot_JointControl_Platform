# 机器人关节控制平台

RK3588 通过 Linux SocketCAN 读取 Y57_V3.0 闭环步进电机的状态、位置和转速。[使能、失能、立即停止和双帧相对位置指令](docs/roadmap.md#当前任务) 已通过离线模拟。已核对 X 固件手册与驱动器菜单，现场条件待验收，RK3588 尚未自主控制电机运动。

| 要做什么 | 从这里开始 |
| --- | --- |
| 查看当前任务、待办和暂缓事项 | [项目路线](docs/roadmap.md) |
| 在 Ubuntu 测试、交叉编译、部署或排错 | [构建与部署](docs/automation.md) |
| 查协议、查询时序、故障实验和板端原始数据 | [M2 查询与实测](docs/m2_motor_query.md) |
| 回看实现过程与学习笔记 | [个人开发记录](docs/record.md) |

## 快速开始

在 Ubuntu 项目根目录运行离线回归，无需连接硬件。

```sh
bash scripts/build.sh host
```

预期 CTest 7/7 通过。其中 `late_reply` 成功表示复现了旧回复误配风险。正式采集仍在首次失败时退出。查看 [各测试的含义和版本范围](docs/automation.md#连续反馈采集的验收进度)。

## 实机验证进度

| 链路 | 实测结果 |
| --- | --- |
| RK3588 ↔ PC（ZDT_CANable 1.0） | 1 Mbit/s 下完成双向收发 |
| PC ↔ Y57_V3.0 | 读取状态和版本，使用厂家 X 上位机完成 8° 相对运动，电机转动且屏幕角度相应变化 |
| RK3588 ↔ Y57_V3.0 | 500 kbit/s 下查询状态收到 `3A 03 6B`，查询实时位置收到 `36 00 00 00 00 00 6B`，静止时查询转速收到 `35 00 00 00 6B` |
| RK3588 静止连续采集 | [1 Hz 在线汇总实测](docs/m2_motor_query.md#rk3588-在线汇总实测) 完成 10 轮，状态、位置、转速的平均应用层 RTT 分别为 0.679、0.726、0.696 ms。位置 `-0.0°`、转速 `0.0 rpm` |
| RK3588 板端双进程回环 | 状态查询在持续干扰下按时超时。位置查询跳过短帧。转速查询拒绝越界值 500.1 rpm 后接受下一帧，仅输出一次模拟转速 `-29.1 rpm` |

Y57 采用 57-76 长款电机（2 N·m），X 固件，地址 1，扩展 ID `0x100`，固定校验 `0x6B`。最新静止采集对应 `m2.2-feedback`。后续的查询统计和迟到帧实验已完成离线验证。

## 代码入口

- [SocketCAN 收发](src/can.c) 与 [帧打印](src/can_print.c) 负责设备和原始帧。
- [只读查询](src/motor_query.c) 和 [电机控制](src/motor_control.c) 共用 [收发逻辑](src/motor_exchange.c)，末帧写入后等待应答最多 500 ms。[协议解析](src/motor_protocol.c) 校验和换算反馈。
- [单次命令入口](tests/board/motor_query_cli.c) 管理参数与设备，[连续采集](tests/board/test_motor_feedback.c) 管理调度、计时和统计。
- [离线入口和模拟器](tests/offline/) 只用于本机。板端入口在 [tests/board/](tests/board/)，其中查询与采集程序也会在本机链接模拟器参加回归。
- [回归脚本](tests/scripts/) 负责检查结果与产物，构建和部署命令仍在 [scripts/](scripts/)。
