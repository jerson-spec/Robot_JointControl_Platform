# 机器人关节控制平台

当前版本在 RK3588 开发板与 PC 的 USB-CAN 转接器之间验证 SocketCAN 双向通信。`src/` 存放 CAN 收发实现，`include/` 存放头文件，`tests/` 存放两个上板测试程序。

## 编译

在 Ubuntu 虚拟机中打开项目根目录，先按厂商说明加载已验证的交叉编译工具链，再执行：

```sh
make clean
make CC=aarch64-buildroot-linux-gnu-gcc
```

如果你的安装包使用不同的编译器命令，请替换 `CC` 的值。生成的程序位于 `build/`。

## 上板验证

沿用已经跑通的板端 `can0` 和 USB-CAN 配置。两端使用相同的波特率，PC 上位机应能接收扩展帧。

```sh
adb push build/test_can_send /tmp/test_can_send
adb push build/test_can_recv /tmp/test_can_recv
adb shell 'chmod +x /tmp/test_can_send /tmp/test_can_recv'
```

1. 执行 `adb shell /tmp/test_can_send`。程序发送一帧后退出，PC 上位机应显示扩展帧 ID `0x00000001`，数据 `01 02`。
2. 执行 `adb shell /tmp/test_can_recv`，让 PC 上位机发送一帧。板端终端应显示对应的 ID 和数据，验证后按 `Ctrl+C` 结束。
