#  [ SocketCan Tests ]——26_12_19

- 先去了解 CAN 通信、其协议格式，结合北京讯为的视频讲解初步掌握了这方面知识，再仿照他的代码写了 CAN 软件收发的实现，在验证软件实现之前先通过 ip 命令（设置波特率、使能 CAN 口）结合 candump，cansend （收、发）工具、利用 PC 上上位机实现了 PC 和 板子的 CAN 通信直观理解了这个过程，再用交叉编译工具链编译写的代码、上板运行，结果没问题，之后再上电机和 PC 的连接，再到电机和板子的连接；

- 电机和 PC 通过 CANable 连接后，一开始想用其 Emm 上位机软件实现直接读取电机参数、控制电机，尝试后连接显示连接成功，读取参数也成功，但下发指令失败，读取驱动参数数据也不全。后面借助 ai 帮助结合电机厂家提供的电机参数 PDF 文件知晓了查询电机参数等常用电机指令，于是改用 CAN 通信上位机软件 cangaroo 手动向他发 3A 6B 两个字节查询指令，接到 3A 03 6B 回包，03 系电机状态字节，这表示通信没问题，说明是电机上位机软件选错了。这时才想起可以通过电机按钮结合 LCD 屏查看电机参数，左 Next, 右 Enter,打到**`FWType`**页面查看固件原来是 X，于是切换为 X 上位机版本（之前试过，连接不成功于是没继续尝试，实际上当时连接不成功是 Emm 这个上位机软件把 CAN 口占了的缘故），查询参数、下发指令均能得到正确响应；

- 电机和板子再连接，把之前 can 发送的程序改造了一下，运行时指定 id 、id 标准/扩展帧格式、数据发送位数、待发送数据，之后新开一个终端沿用之前的 can 接收程序，编译、上板运行发送程序，发送两个字节 3A 6B 查询电机状态，新开终端上接收到电机回发的三字节数据，实验成功；

- Add SocketCAN send and receive tests、Separate SocketCAN socket lifecycle from frame I/O、Add configurable CAN frame transmission and cross-compilation support；

  code -> git:

  ```
   以上三个 commit ;
  ```

  ```
   tag: milestone/m1-can-communication
  ```



# [ motor status query with response validation and timeout handling ] ——26_12_22

- 手写电机状态查询程序，其中“初始化 CAN 设备”、“socket 和 bind”、“发送字节数据”等流程可直接复用上面的代码，之后就到“poll 接收数据”的处理，设置超时时间并判断接收数据、解析接收数据（这一块查手册知道对应我们发送的 3A 6B 两字节数据电机会回包的数据的格式及其含义，之后根据这个信息解包、 printf 打印电机参数信息）。这部分我先按自己常规的理解写出常规 poll 的程序，之后交由 ai 审查改进，一些语法错误和没注意到的地方，这里忽略不讲，除此之外：一是多电机时 poll 到数据后判断设备 id poll 到的设备 id 未必等于我们发送目标电机的 id，那这种情况下直接当作失败来处理并不合适：因为可能随后就能等到真正目标电机的 id，于是需要增加 poll 剩余时间的处理：poll 到不同设备，continue 跳出去，在剩余 poll 时间内继续等待设备回包直到 id 吻合，逻辑如下：

  <img src="D:\Desktop\.hidden\WorkSpace\ChatGPT\Robot_JointControl_Platform\docs\pic\motor_status_poll_structure.png" alt="image-20261222201452531" style="zoom: 50%;" />

- 在一些细节方面，经 ai 审查后也对应修改过来：例如截止时间，剩余时间的计算方式（对于截止时间，把他固定下来不要动，之后对剩余时间作处理判断、判断出超时时机）、以上两个时间对应是浮点数，poll 函数中参数对应是整数，二者不一致需要做一个类型转换并增加“向上取整”的处理、fds.revents 在 &  POLLIN 之前先判断一下 & POLLERR | POLLHUP | POLLNVAL 这些错误情况，没问题再继续往下走、rx_frame.can_id，rx.can_dlc，rx.data[0]（功能码）, rx.data[2] （校验字节)  这些处理中：一是 can_id 判断失败后仍可能继续往下执行，二是各项判断判断失败后直接走 goto 提前结束一次查询，都不合适，调整为 continue 跳出去再重新执行、poll ret < 0 没有处理` if (errno == EINTR) continue; ` 的情况、clock_gettime 没检查返回值等；

- 总的来说正确设计并校准完一些细节错误后程序能正确运行，分别在三种情况下产生对应的三种结果：`./test_motor_status 100 1` （正确发送、回复）（结果：

  ```
  00000100  [003]  3a 03 6b
  Enabled         : 1
  Reached         : 1
  Stalled         : 0
  Stall protected : 0
  ```

  ）、`time ./test_motor_status 200 1`（发送目标不匹配、无目标回复）（结果：约 500 ms 后超时退出，打印：

  ```
  Timeout!
  
  real    0m0.505s
  user    0m0.001s
  sys     0m0.003s
  root@ATK-DLRK3588:/robot_platform# echo $?
  255											#255 表示 -1，这里的含义见 obsidian；
  ```

  ）、无关帧干扰（利用 Linux SocketCAN 本地回环的特性（具体见 obsidian）在一个终端:
  ```
  while sleep 0.02; do
      ./test_can_send 200 1 3 1F 03 6B || break	#shell 命令解释见 obsidian；
  done
  ```

  ，另一个终端：
  ```
  time ./test_motor_status 200 1
  echo $?
  ```

  ）（结果：忽略无关帧，总超时仍约为 500 ms，在此期间:

  - 持续收到 `1F 03 6B`。

  - 持续提示 `rx frame data0(1f) error`。

  - 不打印四个电机状态。

  - 约 500 ms 后超时退出，返回 `255`。

  )；
  
  code -> git:
  
  ```
   Add motor status query with response validation and timeout handling
  ```
  
  
