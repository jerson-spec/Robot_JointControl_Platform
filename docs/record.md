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
   tag: m1-can
  ```



# [ motor status query with response validation and timeout handling ] ——26_12_22

- 手写电机状态查询程序，其中“初始化 CAN 设备”、“socket 和 bind”、“发送字节数据”等流程可直接复用上面的代码，之后就到“poll 接收数据”的处理，设置超时时间并判断接收数据、解析接收数据（这一块查手册知道对应我们发送的 3A 6B 两字节数据电机会回包的数据的格式及其含义，之后根据这个信息解包、 printf 打印电机参数信息）。这部分我先按自己常规的理解写出常规 poll 的程序，之后交由 ai 审查改进，一些语法错误和没注意到的地方，这里忽略不讲，除此之外：一是多电机时 poll 到数据后判断设备 id poll 到的设备 id 未必等于我们发送目标电机的 id，那这种情况下直接当作失败来处理并不合适：因为可能随后就能等到真正目标电机的 id，于是需要增加 poll 剩余时间的处理：poll 到不同设备，continue 跳出去，在剩余 poll 时间内继续等待设备回包直到 id 吻合，逻辑如下：

  <img src="D:\Desktop\.hidden\WorkSpace\ChatGPT\Robot_JointControl_Platform\docs\pic\motor_status_poll_structure.png" alt="image-20261222201452531" style="zoom: 50%;" />

- 在一些细节方面，经 ai 审查后也对应修改过来：例如截止时间，剩余时间的计算方式（对于截止时间，把他固定下来不要动，之后对剩余时间作处理判断、判断出超时时机）、以上两个时间对应是浮点数，poll 函数中参数对应是整数，二者不一致需要做一个类型转换并增加“向上取整”的处理、fds.revents 在 &  POLLIN 之前先判断一下 & POLLERR | POLLHUP | POLLNVAL 这些错误情况，没问题再继续往下走、rx_frame.can_id，rx.can_dlc，rx.data[0]（功能码）, rx.data[2] （校验字节)  这些处理中：一是 can_id 判断失败后仍可能继续往下执行，二是各项判断判断失败后直接走 goto 提前结束一次查询，都不合适，调整为 continue 跳出去再重新执行、poll ret < 0 没有处理` if (errno == EINTR) continue; ` 的情况、clock_gettime 没检查返回值等；

- 总的来说正确设计并校准完一些细节错误后程序能正确运行，分别在三种情况下产生对应的三种结果：`./test_motor_status 100 1` （正确发送、回复）（结果：

  ```bash
  00000100  [003]  3a 03 6b
  Enabled         : 1
  Reached         : 1
  Stalled         : 0
  Stall protected : 0
  ```

  ）、`time ./test_motor_status 200 1`（发送目标不匹配、无目标回复）（结果：约 500 ms 后超时退出，打印：

  ```bash
  Timeout!
  
  real    0m0.505s
  user    0m0.001s
  sys     0m0.003s
  root@ATK-DLRK3588:/robot_platform# echo $?
  255											#255 表示 -1，这里的含义见 obsidian；
  ```

  ）、无关帧干扰（利用 Linux SocketCAN 本地回环的特性（具体见 obsidian）在一个终端:
  ```bash
  while sleep 0.02; do
      ./test_can_send 200 1 3 1F 03 6B || break	#shell 命令解释见 obsidian；
  done
  ```

  ，另一个终端：
  ```bash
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



#  [ real-time position query and angle parsing ]——26_12_23

- 电机状态查询程序做完后，下一步到电机位置查询程序，先用 cansend 简单实验了一下，发送 0x36, 0x6B，candump 收到结果 36 00 00 00 00 00 6b，解析出来结果是 0 °（36 是功能码，接下来 00/01 表示正负号，接下来四组表示数据，算出来除以 10 换算成角度值，最后 6B 校验码，具体见手册 73 页），电机屏幕也显示 0,0,0rpm，即当前电机位置位于 0 ，接下来我的想法是再引一根线接 PC 和电机，上位机控制电机转到别的角度，这样写的程序再测，测到多种情况。但 ai 推荐的是可以先不用接线，先写位置解析的程序 test_motor_position_parse.c，再 Vm 上离线测试，重点看不同数据情况解析是否正确，正确了再直接接入真实 test_motor_position 函数应用到实际电机测试，不用想也只能测到 0 这一种情况，其余的真机测试留到之后再做，当前先不动接线引入不必要的麻烦；

- 位置解析程序按照一定的设计结构来写，比较简单：
  ```
  1. 检查 data 和 angle 是否为空指针
  2. 检查 len 是否等于 7
  3. 检查功能码是否为 0x36
  4. 检查校验字节是否为 0x6B
  5. 检查符号是否为 0x00 或 0x01
  6. 将四字节拼接为 uint32_t
  7. 除以 10.0
  8. 根据符号决定正负
  9. 写入 angle 指向的变量
  10. 返回成功
  ```

  写完后交给 ai 审查完善一些细节问题，这里不赘述，之后再添加 main 函数简单测试一下，结果符合预期： 0x36, 0x01, 0x00, 0x00, 0x01, 0x23, 0x6B -> -29.1；

- 解析函数和简单测试程序通过后，接下来接入真机测试 test_motor_position.c 中，这部分 can 初始化、socket、发送数据、poll 等待（包括超时处理）、can 接收、判断 id 等逻辑均与之前的 test_motor_status.c 程序中的实现一致，仅最后读到数据解析、打印的部分存在区别，这里把上面实现的 test_motor_position_parse.c 文件中数据解析的函数拿过来直接用，再打印、break，即可；—— status 和 position 测试程序中存在如此多的代码重复，之后还会再增加，再重复，于是重构就显得十分必要了，另外程序数量增多、情况增多（离线 Vm 上用、板子上用），CMakelists 也比较适合引入了；

- 接入真机测试后上机运行：

  ```bash
  00000100  [007]  36 00 00 00 00 00 6b
  len(8) error!, expected: 7
  ```

  这是之前离线测试中没有出现的，问题就在于：

  ```c
  int ret = parse_motor_position(
      (const uint8_t*)rx_frame.data, sizeof(rx_frame.data), &angle
  );
  ```

  这里的 sizeof(rx_frame.data)，可以看 struct can_frame 的定义中 data 成员的部分:

  ```c
  struct can_frame {
      canid_t can_id;
      __u8 can_dlc;
      // 其他字段
      __u8 data[8];
  };
  ```

  经典 CAN 帧的数据数组固定分配了 8 字节空间，而我们这里当前帧的有效数据长度为 7，即 rx_frame.can_dlc 为 7，两者不一致造成错误，这里改为 sizeof（rx_frame.can_dlc） 即可，运行 `./test_motor_position 100 1`; `echo $?`，结果：

  ```bash
  00000100  [007]  36 00 00 00 00 00 6b
  ret   = 0
  angle = 0.0°
  0
  ```

  之后进行 “先收到错误帧，再收到正确帧” 的测试：
  ```bash
  (
      sleep 0.10
      ./test_can_send 200 1 6 36 01 00 00 01 6B
      sleep 0.05
      ./test_can_send 200 1 7 36 01 00 00 01 23 6B
  ) &
  
  sender=$!
  
  ./test_motor_position 200 1
  query_rc=$?
  
  wait "$sender"
  sender_rc=$?
  
  printf 'query=%d sender=%d\n' "$query_rc" "$sender_rc" #脚本解释见 obsidian；
  ```

  结果：
  ```bash
  00000200  [006]  36 01 00 00 01 6b
  len(6) error!, expected: 7
  ret   = -1
  00000200  [007]  36 01 00 00 01 23 6b
  ret   = 0
  angle = -29.1°
  ```

  query=0  sender=0；

  将来随着程序的增多、要考虑的测试情况的增多，一次性离线测试脚本就比较适合引入了；

  code -> git:

  ```
  Add real-time position query and angle parsing
  ```

  

#  [ refactor(motor):  share CAN query handling for status and position ]——26_12_23

- 之后就进行上面说的重构，交给 ai 实现，具体的改变：
  ```
  Robot_JointControl_Platform/
  ├── include/
  │   ├── can.h
  │   ├── motor_protocol.h          修改
  │   └── motor_query.h             新增
  ├── src/
  │   ├── can.c
  │   ├── motor_protocol.c          修改
  │   └── motor_query.c             新增
  ├── tests/
  │   ├── motor_query_cli.c         新增
  │   ├── motor_query_cli.h         新增
  │   ├── test_motor_status.c       重构
  │   ├── test_motor_position.c     重构
  │   ├── test_motor_position_parse.c
  │   ├── query_fixture.c           新增
  │   └── check_queries.py          新增
  └── Makefile                      修改
  ```

  模块的划分结构为：
  ```
    test_motor_status       test_motor_position
            │                        │
            └───────────┬────────────┘
                        ▼
                motor_query_cli
                参数解析、设备管理
                        │
                        ▼
                  motor_query
             请求发送、超时、应答匹配
                   │          │
                   ▼          ▼
                 can.c    motor_protocol
                硬件通信     协议解析
  ```

  具体代码改变自己去看一眼程序就懂了，关键在于函数指针的运用（这一部分之前就已经了解了，所以代码阅读起来并不困难）；

  **这里做简要概述：**
  `test_motor_*.c` 等各电机相关参数查询程序，只需要在其中调用 `motor_query_cli` 文件中的 `run_motor_query` 函数接口并提供协议解析函数接口（用一个函数例如`position_reply`包裹住协议解析函数例如 `parse_motor_position`（统一放在 `motor_protocol.c`），将该函数作为参数传给 `run_motor_query` ）即可，`run_motor_query`  的形式：`int run_motor_query(int argc, char **argv, uint8_t command, motor_reply_fn parse_reply, void *result)`，之后函数中根据传入的 argc,argv 对应解析 id 并完成 can 设备的初始化、socket 工作，之后调用查询函数 `motor_query` （位于 `motor_query.c`），`motor_query`的形式：`motor_query(&can, id, command, parse_reply, result)`，分别对应：做好相应工作的 can 结构体、处理后的 id，原封不动的希望发送的功能码、封装协议解析函数的函数的接口、承载结果的 void* 指针， `motor_query` 函数中负责（根据处理后的 id 和我们希望发送的查询功能码）拼接发送帧、调用 `can_send_frame`（不管是真机的还是我们伪造测试提供的）发送数据、poll 接收数据、判断接收数据 id 、调用我们提供的协议解析函数 `parse_reply`，形式（由我们定义，但一般：`parse_reply(rx.data, rx.can_dlc, result)`)，之后调用到具体的位于`motor_protocol.c` 下的解析函数完成数据解析，将结果返给 result，`test_motor_*` 主函数中再将结果（处理完的 result ）对应打印出来；
  
  code -> git:
  
  ```
  refactor(motor): share CAN query handling for status and position
  ```



#  [ offline regression tests for timeout handling and invalid frame recovery ]——26_12_24

- 上一轮修改除了重构还做了自动化回归测试的处理，新增了 query_fixture.c 文件（模拟 CAN 设备、电机回复以及时间的流逝），check_queries.py 脚本（自动安排各种测试场景，运行程序并判断结果是否正确）并修改 Makefile 本机程序与板端程序分开构建，从而不会互相干扰，这样在 Vm 里只要执行 make check  就能实现本机自动化回归测试：

  ```
  这个命令会使用 Ubuntu 本机编译器生成：
  build/host/
  ├── test_motor_status
  └── test_motor_position
  随后自动运行 Python 测试脚本，无需连接电机或开发板。
  验收标准
  预期最后输出：
  build/host/test_motor_status: OK
  build/host/test_motor_position: OK
  紧接着执行：
  echo $?
  预期返回 0。
  ```

  这一块的具体解释见 obsidian，总的来说，利用 ai 的帮助实现的脚本功能能很好地实现一次性自动化回归测试避免每次都手工验证多种情况，很好地提高了效率；

  code -> git:

  ```
  Add offline regression tests for timeout handling and invalid frame recovery...
  ```
  
  

#    [ build(cmake): add native testing and RK3588 cross-compilation support ]——26_12_24

- 引入 CMakelists 和对应的编译工具链配置文件 rk3588-toolchain.cmake，可以替代之前的 Makefile，同样能实现分开构建本机程序与板端程序；

  这一块文件的具体解释与实现、与 Makefile 的对照见 obsidian；

  code -> git:

  ```
  build(cmake): add native testing and RK3588 cross-compilation support
  ```

  ```
  docs: document CMake builds and record update
  ```
  ```
  docs: record successful CMake build and RK3588 regression validation
  ```
   ```
   tag: m2.1-status-position
   ```




#  [ build(scripts): automate native testing, RK3588 cross-compilation and verified ADB deployment ] ——26_12_25

- 引入脚本文件 arm_artifacts.sh（针对 build-arm 检查构建出来的文件类型（是否为 ARM aarch64）并生成全部文件哈希校验的一个模块脚本，由其他程序（下面的 build.sh 里的 build_arm 情况、deploy.sh 、tests 目录下的 check_arm_artifacts.sh 脚本）引入）、build.sh（构建脚本，可选择 host、arm、all 构建，并提供 --help 打印帮助信息）、deploy.sh （部署脚本，可选择 --dry-run（只再检查一遍推送前文件哈希，不实际创建板端 cmake 文件和执行推送）和 --help 打印帮助信息，默认执行推送：推送前检查完哈希后检查连接板端，检查完后创建板端 cmake 文件，执行推送将可执行文件推送到临时目录下，再次检查哈希校验，通过后添加可执行文件执行权限，再移动到 cmake 目录下，删除临时目录）；——关于 tests 目录下的 check_arm_artifacts.sh 脚本，可以认为是验证 arm-artifacts.sh （检查文件类型）脚本作用的脚本，对实际项目没有直接性的帮助，可以不过度关注，具体解释见 obsidian；

  code -> git:
  ```
  build(scripts): automate native testing, RK3588 cross-compilation and verified ADB deployment
  ```



# [ Add real-time speed query with range validation and regression coverage ]——26_12_25

- 接下来进入 0x35 0x6B 转速查询，首先先用 test_can_send，recv 函数简单测一下，发送 35 6B 收到 35 00 00 00 6b，接下来编写程序：这部分受益于之前的重构：直接在 motor_protocol.c 中添加对应的 parse_motor_speed 解析函数，查找手册，实现对应将 0x35, 0x01, 0x01, 0x23, 0x6B -> -29.1 rpm 的程序处理，同时注意 range: 0x0000～0x1388，所以要在代码里限定一下，做完这些工作就完成一大半了。剩下的是：motor_protocol.h 增加声明；修改 CMakelists 和 Makefile（前者我修改的，后者交给 ai ，因为后者基本是半弃用了）；修改离线测试脚本 check_queries.py 和  query_fixture.c （这部分 ai 实现）增加对 0x35 这种命令码情况的处理；修改 arm_artifacts.sh、build.sh 脚本把 test_motor_speed 增加进去使得可以自动编译、adb 推到板子；之后再注意一些细节问题即可，例如 uint32_t 改成 uint16_t 更合适、打印信息单位改成 rpm 等，编译上板，实验现象符合预期，打印出 0 rpm, ret = 0 ,echo $? 为 0，另外像之前一样再在板端做发送查询非电机地址响应超时、持续无关帧干扰（查询非电机地址、功能码错误）先打印错误，后超时、错误帧后接收正确帧（后台模拟从非电机地址分别发送越界数据帧、正确帧，与此同时运行 test_motor_speed 接收解析这个非电机地址发来的数据）先错误后成功解析几组板端回归实验，均通过；

- 接下来 ai 又给我添加了一个协议解析验证的程序 test_motor_speed_parse.c ，分别针对 0x0000~0x1388 全部 5000 种情况（实际正负号的情况都考虑到，一共是 10000 种情况）的解析验证、特意构造的几组错误数据的解析、解析失败后的处理、传的各个参数错误等多种情况进行验证，验证我们的程序是否能针对这些情况都作出正确的处理判断；之后将这个测试程序像之前的 test_motor_position_parse.c 程序一样写进 CMakelists 中，add_executable() 后再写进 add_test() 中，之后在 Vm 上执行 make host，调用到 ctest 命令验证这两个程序的功能，如果最后成功 return 0，则两项均显示 passed；

  code -> git:

  ```
  Add real-time speed query with range validation and regression coverage
  ```



#  [ feat(logging): add runtime debug control for CAN and motor queries ]——26_12_25

- 接下来增加日志消息的处理，其实就是用 `MOTOR_DEBUG ` 封装了 fprintf(stderr, ...); 的实现，之后将原来的无关紧要的部分错误信息打印 fprintf(stderr,....) 替换成`MOTOR_DEBUG（...）`，再根据命令行参数是否传入 `--debug` 决定是否开启`MOTOR_DEBUG（...）`中的 fprintf 打印 （`MOTOR_DEBUG（...）`函数在替换 ... 为 fprintf(stderr, ...)之前还有一个 `if (motor_debug_enabled())`的判断，仅当命令行中指定传入了 `--debug`时才设置布尔值 debug 为 TRUE，之后`    motor_set_debug(debug);`根据这个 debug 设置 `motor_log.c`文件内的布尔值 debug_enabled，之后程序中调用`motor_debug_enabled()`时对这个文件作用域布尔值 debug_enabled 作判断），若没有开启，则这些错误信息被过滤掉并不显示；

- 另外还有原始数据的打印 `can_print_frame(stderr, &rx)`（位于 `can_print.c`），仅当 `if (motor_debug_enabled())`为真也就是我们手动设置了 `--debug`时才执行，解析、排版并打印接收到的原始数据包（这个数据包 id 解析、排版、最后打印干的事和原来写在 `test_can_recv `中的实现一模一样，这里相当于把他抽出来单独成一个函数供其他程序调用。这样进一步解耦，有助于我们在实现接收数据的同时拒绝打印出原始数据包）；另外这里可以看到数据包最后和上面的错误信息处理一样也是打印到 stderr，是一种约定（我们希望 stdout 只打印出我们想要的解析后的数据结果，至于其余的无关紧要的报错、原始数据包等信息就放到 stderr 里（放到 stderr 里未必就表示是错误信息），这样分工二者的职责更加明确和清晰）；

- 另外顺便改造了一下 `test_can_recv.c` 函数，如上把接收数据包解析、排版、打印的部分抽出来，之后只调用 `can_print_frame(stdout, &frame); `这个函数接口即可（注意这里没有 `if（motor_debug_enabled()`）判断，因为这是专为“接收”而设计的测试程序；这同时解释了为什么这里把数据打印到 stdout），之后 `if (fflush(stdout) == EOF) perror("fflush");` 刷新 stdout——（`fflush(stdout)`：强制刷新标准输出流 `stdout` 的缓冲区，把缓冲区里还没写出的数据立即写到对应的文件/终端/管道；`stdout` 在终端通常是行缓冲，在文件或管道中通常是全缓冲，所以有些输出可能还留在缓冲区里，`fflush(stdout)` 就是强制把它写出去）；

- 做了以上这些个修改后结构发生变化，需要修改 CMakelists、Makefile；另外由于引入了`--debug`的情况，check_queries.py 也需要做一番修改。以上这些文件修改均交由 ai 完成，并不困难，具体细节可查看 diff 了解； 

  code -> git:

  ```
  feat(logging): add runtime debug control for CAN and motor queries
  ```

  

	#  [ Add sequential motor feedback acquisition with offline regression tests passed ]——26_12_27

- 以上做的都是单次查询，接下来要实现**设备生命周期与单次查询生命周期分离**，即从：
  ```
  打开 CAN → 发送请求 → 等待回复 → 解析 → 关闭 CAN
  ```

  转变为：
  ```
  打开 CAN
      │
      ├── 第 1 轮：状态 → 位置 → 转速
      │
      ├── 第 2 轮：状态 → 位置 → 转速
      │
      ├── ...
      │
      └── 第 10 轮：状态 → 位置 → 转速
      │
  关闭 CAN
  ```

  思想：

  ```
  test_motor_feedback
      │
      ├── can_open()
      │
      ├── 采集循环
      │     ├── motor_query(MOTOR_STATUS)
      │     ├── motor_query(MOTOR_POSITION)
      │     ├── motor_query(MOTOR_SPEED)
      │     ├── 输出本轮结果
      │     └── 等待下一周期
      │
      └── can_close()
  ```

  于是动手去写，有几个问题：

  一是`motor_query(&can, id, MOTOR_STATUS, parse_motor_status, &status)`，`motor_status_t status;`其中的第三个参数定义：

  ```c
  typedef int (*motor_reply_fn)(
      const uint8_t *data,
      size_t len,
      void *result
  );
  ```

  要求的结果参数是 `void*`，而我们提供的：`int parse_motor_status(const uint8_t *data, size_t len, motor_status_t *motor);`我们用来承载结果的参数是 `motor_status_t*`类型，`void*`和`motor_status_t*;`在普通情况下（对象指针之间的转换）确实可以兼容，但这里不是普通情况（函数指针类型之间的兼容性），因此这样写会报错，这说明了之前多包装一层的原因：
  ```c
  static int status_reply(const uint8_t *data, size_t len, void *result)
  {
      return parse_motor_status(data, len, result);
  }
  ```

  之后把 `status_reply` 传给 `run_motor_query(...)`再进一步传给 `motor_query(...)`作为参数，目的就是为了实现函数指针类型之间的兼容。于是这里我们先把`motor_query(&can, id, MOTOR_STATUS, parse_motor_status, &status)`改为`motor_query(&can, id, MOTOR_STATUS, status_reply, &status)`：但是还不行，一是这个`status_reply`是`test_motor_status.c`下的 static 函数我们的 `test_motor_feedback.c `访问不到，二是就算把 static 去掉了 `test_motor_feedback.c`要想使用这个 `status_reply`函数也得先包含到这个`test_motor_status.c`文件才行，这太麻烦了，于是把他抽出来，抽到 `motor_query.c`函数里再在`motor_query.h`函数里声明，这样`test_motor_feedback.c `本来就要包含`motor_query.h `，之后就可以直接替换使用这个`status_reply`以消掉兼容性报错了；

  二是我们的 `test_motor_feedback.c`函数又重复实现了 can 初始化、id 解析那一堆逻辑，原因在于直接拿 `run_motor_query(...)`函数不行，因为`int run_motor_query(int argc, char **argv, uint8_t command,motor_reply_fn parse_reply, void *result)`，在can 初始化、id 解析之后就会调用到 `motor_query(...)`函数，而我们在 `test_motor_feedback.c`中只需要can 初始化、id 解析的部分，因此只能先单独实现，这样还需要把`parse_ul`函数一并引过来，非常累赘，于是把他也抽出来：单独把`run_motor_query(...)`中can 初始化、id 解析的部分抽成 `int parse_motor_query_args(int argc, char **argv, canid_t *id)` 函数抽到 `motor_query_cli.c`同文件下，这样不仅下面的 `run_motor_query(...)`能够直接使用也能给外部 tests 目录下包含 `motor_query_cli.h` 的文件使用，这样我们重复实现的问题就解决了；

  三是每轮打印信息太多、打印轮次不直观，简化为一轮打印一行汇总后的数据、打印轮次 i + 1，当然这是细节/交互问题了；

  以上抽离的部分都由 ai 实现；

- 另外又新增了 `check_feedback.py`自动化检测脚本文件和修改了`query_fixture.c`环境模拟文件，用来在 Vm 上离线测试程序对各种普遍或特殊情况的处理是否正确以确保程序的健壮和安全，也同时防止直接部署到电机上运行可能会由于程序考虑边界情况的欠缺带来机子运转的异常甚至损坏。这一部分倒逼着我去学习了一下 python 的知识，现在能看懂这两个 python 脚本的逻辑以及 `query_fixture.c`的实现，但老实说离能做到以后根据新的测试要求或新的测试环境对应修改脚本文件或环境模拟文件还有一段距离；——这一部分脚本文件、环境文件的解释以及涉及到的 python 用法见 obsidian；——python 对于嵌入式学习、以后的项目功能的丰富与运维是非常重要的，和 shell、Makefile、 c++ 等一样都是非常值得学习掌握的语言——一个重要的感悟是要用好 python 这种解释器的特性，这种特性能实现“所见即所得”：也就是说输入一段命令敲到 python 里按两下回车能立马得到运行结果，这样就能制定出去针对性地根据项目程序学习对应 python 语法、之后再在终端上举一反三对应实现的学习路径，这样的路径在我看来是非常有正反馈、记忆得能较为深刻、（最关键的是）路径最短，效率最高的（至少比去看完一整个系列视频再动手的效率高不少）；

- 新增和修改好离线测试脚本、环境模拟文件后修改 Makefile、CMakelists，CMakelists 中 add_executable() 增加 test_motor_feedback，add_test() 增加 feedback_regression ( /tests/check_feedback.py  $<TARGET_FILE:test_motor_feedback>))，之后再修改 arm_artifacts.sh 、build.sh 部署脚本文件即可，上 Vm 实验（./build.sh host）：显示 ctest 四组实验全部通过（第一次由于 `check_feedback.py`第 31 行也即 expected_row（...）函数格式中缺一个“；”号导致构造预期输出与程序实际输出不匹配并未通过，之后修改过来即可）；

  code -> git:

  ```
  Add sequential motor feedback acquisition with offline regression tests passed
  ```

  

#  [ feat(feedback): schedule motor queries at 1 Hz using absolute deadlines ]——26_12_28

- 成功实现十轮连续采集后接下来设置每轮绝对采集时间为 1s：

  ```
  时间    0ms          1000ms       2000ms       3000ms
          │              │            │            │
          ├──采集──等待───┤            │            │
                         ├─采集─等待───┤            │
                                      ├──采集─等待──┤
  ```

  如果第一轮采集耗时 300 ms，就等待剩余的 700 ms；如果第二轮采集耗时 400 ms，就等待剩余的 600 ms，计划开始时间始终保持固定。

  要想实现这点关键在于引入两个函数：一是 `clock_gettime`获得系统当前时间，一是 `clock_nanosleep`指定休眠，前者已经用过，后者用 man 手册查看使用，之后正确处理代码逻辑便可实现每轮绝对采集时间 1s；

- 有几个需要注意的点，一是 clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL）可能被外部中断打断，对于这种情况简单地用 continue 退出会影响当前及以后的采集轮次而不是“仅退出、重试本轮次”的效果，正确的做法是用 do while：

  ```c
  do {
      err = clock_nanosleep(
          CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL
      );
  } while (err == EINTR);
  ```

  二是某轮实际的采集时间可能超过 1s，对于这种实际时间已经超过设置等待时间的情况，会直接不等待进行下面的数据处理，这样新的轮次就没有等待，与我们“每轮绝对采集时间 1s”的目标不符，于是进行一个判断和处理：若某轮实际时间已经超过设置等待时间，则  while (time_after(cur, next)) next.tv_sec += 1; 重新设置预期等待时间直到其大于当前时间，注意这里用 while 不用 if，因为当前时间超出预期时间可能不止一秒；

  三是首轮的处理，首轮就不设置休眠直接进行数据处理和打印了：这里的实现很简单，if（i > 0）才执行下面休眠部分的代码，即可；

  四是结构的优化，之前我设计的结构是：检查是否过期 -> 等待 -> 推进下一周期时间 -> 执行查询，结构不够清晰；优化后的结构是：

  ```
  初始化时间基准
  
  进入循环
      │
      ├── 第一轮直接采集
      │
      ├── 后续轮次
      │     ├── 推进计划时间
      │     ├── 获取当前时间
      │     ├── 循环跳过过期时刻
      │     └── 绝对等待及 EINTR 重试
      │
      ├── 执行三项查询
      └── 打印结果
  ```

  <img src="pic/1Hz 周期调度程序设计示意.png" alt="1Hz 周期调度程序设计示意" style="zoom:80%;" />

  五是错误的处理，某一处错误可能遗漏没处理到 ret = -1 ，改为先统一设置 ret = -1，正常路径退出时再设置他为 0 ，错误路径下直接 goto 退出，最终主程序 return ret；

- 之后修改 CMakelists、Makefile，新增新的宏定义替换替换掉 clock_nanosleep；修改 query_fixture.c 增加九组新的情况的处理判断、以及对应修改 check_feedback.py 新增检查这九组新的情况的处理判断，这一部分由 ai 实现；

- 最后 Vm 上 ./build host，编译四组全通过；之后进入 build_host 目录，执行 ctest -V -R feedback_regression，结果：18 个场景均显示 `OK`；实验通过；

  code -> git:

  ```
  feat(feedback): schedule motor queries at 1 Hz using absolute deadlines
  ```



#  [ feat(feedback): add per-query completion timestamps to motor feedback ]——26_12_29

- 以上代码三项查询 motor_query(...) 我们用 "|" 做的一次性是否成功的判断，接下来我们要实现把每一轮每一项查询的耗时都单独统计打印出来的目的就必须作拆分，之后对每一项作成功性判断并 clock_gettime(...) 取得时间，之后几段时间相减便是各段耗时，结构如下：

  ```
  状态查询
      ├── 失败 → 报告错误并退出
      └── 成功 → 记录 t_status
  
  位置查询
      ├── 失败 → 报告错误并退出
      └── 成功 → 记录 t_position
  
  转速查询
      ├── 失败 → 报告错误并退出
      └── 成功 → 记录 t_speed
  
  计算三个相对时间
  输出本轮完整结果
  ```

- 一开始直接以这样的结构写出来像写日记一样一行行写下来，但发现太长了，并且重复性也很高，对于这种情况不把他封装成一个函数调用说不过去：抽出一个 motor_query_timed 函数里面封装 motor_query(...)、clock_gettime(...)、elapsed_ms(...)（这个也是手工实现的函数，`elapsed_ms(struct timespec start, struct timespec end) `，旨在把 clock_gettime(...) 获得的时间结构体先统一转成 ns 形式，之后对两个传入的参数作相减，再化成 ms 形式返回）的实现，这样之后三个查询只需要调用这个函数并传入相应参数即可，大大简化代码量，唯一有点诟病的是 motor_query_timed 这个封装函数设计的形参个数太多了，八个（can 结构体、id、对应控制命令、对应解析函数指针、承载程序运行结果的 void*、程序开始运行时间结构体 const struct timespec t0、经elapsed_ms(...) 计算后的时间戳信息 double *（传回给调用方）、当前运行轮次 i），不过这也是没有办法的办法，想简化的话还得弄个结构体或者说想其他办法，暂时没必要；

- 实现的时间戳结构示意图如下：

  <img src="./pic/timestamp_design_map.png" alt="timestamp_design_map.png" style="zoom:80%;" />

- 之后由 ai 对应修改 query_fixture.c 、check_feedback.py ，增加了 "timestamp_error" 和 "fractional" 两种情况并对其他情况的 check 参数作了相应的修改；——这里注意理解 query_fixture.c 里新引入的 clocks_after_rx 参数，具体见 obsidian；

- 之后 ./build.sh host ,4 项都通过，再 cd ../build_host , ctest -V，22 种情况全部 OK；之后 ./build.sh arm，编译成功，./deploy.sh --dry-run 和 ./deploy.sh 文件校验成功、部署成功，板子上执行 ./test_motor_feedback 100 1 [--debug]，现象符合预期，一轮耗时一秒左右，具体结果见  [m2_motor_query.md](./m2_motor_query.md)；

  code -> git:

  ```
  feat(feedback): add per-query completion timestamps to motor feedback
  ```

  

#  [ feat(feedback): measure per-query RTT for motor feedback acquisition ]——26_12_29

- 上面实现的时间戳结构设计还存在缺陷，也就是：我们当前只是获得了一轮中每次查询结束后的时间戳信息，而无法确定每一次查询的具体耗时是多久：

  ```
  时间 ────────────────────────────────────►
  
  状态查询       位置查询          转速查询
  ┌───────┐     ┌────────┐      ┌───────┐
  │       │     │        │      │       │
  └───────┘     └────────┘      └───────┘
          ↑     ↑        ↑
          A     B        C
  
  A  状态查询完成
  B  位置查询开始
  C  位置查询完成
  ```

  当前能够计算的是 `C - A`，接下来我们需要测量的是 **`C - B`**；

- 先测量应用层单次查询耗时，也可以称为应用层 RTT（Round-Trip Time），实现起来很简单：

  ```
  记录开始时刻
      ↓
  motor_query()
      ├── 发送 CAN 请求
      ├── poll 等待
      ├── 接收回复
      ├── 过滤异常帧
      └── 协议解析
      ↓
  记录结束时刻
  ```

  只需要在 motor_query_timed(...) 函数中调用 motor_query(...) 之前 clock_gettime(...) 获得起始时间并用一个新变量  struct timespec t_start;  存住，之后 	*t_rtt_ms = elapsed_ms(t_start, t_now); 即可得到耗时，给 motor_query_timed(...) 函数新增一个 double * 形参把这里我们计算出来的 t_rtt_ms 耗时结果返回给调用者，调用方这边再对应新增 double status_rtt_ms, position_rtt_ms, speed_rtt_ms; 变量接回处理后的数据，最后打印信息中添加打印，即可；

- 如上，之后修改 query_fixture.c 、check_feedback.py ，./build.sh host、./build.sh arm、./deploy.sh、上板运行，实验结果符合预期，具体见  [m2_motor_query.md](./m2_motor_query.md)；

  code -> git:

  ```
  feat(feedback): measure per-query RTT for motor feedback acquisition
  ```



 #   [ feat(feedback): add per-command RTT statistics for motor feedback ]——26_12_30

- 接下来统计这十轮下来三项查询每个查询对应消耗时间的统计：包括最小值、最大值和平均值。只需要用一个结构体囊括这些表示（最小值、最大值、总和值、轮次），在每一轮即将结束之前调用一个函数将当前计算得到的 *_rtt_ms 值与结构体里的值进行比较并更新最小值，最大值、更新轮次和总和值，最后在 for 循环退出后将三项查询最小值、最大值、平均值打印出来即可，因为涉及到三项查询都要打印，因此也用一个函数封装打印操作；——（注意初始时结构体里成员均为 0 ，所以不能直接比较最小值，正确的做法是拿第一轮计算得到的对应查询的初始 rtt 数据赋给结构体成员里的最小值、最大值，之后的轮次再来比较更新它）；

- 如上，修改测试文件和脚本，上机实验，实验结果符合预期，三项查询的耗时均在一毫秒内（0.5,0.6,0.7不等，具体见文档 [m2_motor_query.md](./m2_motor_query.md)）;

  code -> git:

  ```
  feat(feedback): add per-command RTT statistics for motor feedback
  ```

  ```
  tag: m2.2-feedback
  ```

  

#   [ communication: classify query results and track communication statistics ]——27_01_01

- `motor_query.c` 中 motor_query 函数里的错误现在都是返回 -1，我们作一个区分：`motor_query.h`里用一个 enum 定义两种错误 MOTOR_QUERY_ERROR 和 MOTOR_QUERY_TIMEOUT、正常返回值定义为 MOTOR_QUERY_OK，之后程序中原有的都是返回 -1 就可以改成：left <= 0 超时处改为 return MOTOR_QUERY_TIMEOUT，其余 return MOTOR_QUERY_ERROR ，最后正常位置 return MOTOR_QUERY_OK；——（这里注意**枚举常量可以直接作为整数返回，无须先声明一个枚举类型变量。**因此我一开始先定义一个枚举变量之后再使用的做法是多此一举的）；

- 这样 `test_motor_feedback.c `中调用 motor_query  函数的 motor_query_timed 就可以接到这几种处理结果并进一步返回给下面调用 motor_query_timed 函数的 main 中。除此之外，motor_query_timed 函数中本身也存在额外的“获取当前时间”、“解析 elapsed 时间”的错误，于是我们在这个文件中照猫画虎也用一个 enum 列出这几种错误 FEEDBACK_START_TIME_ERROR、FEEDBACK_END_TIME_ERROR、FEEDBACK_INVALID_TIME，并在 motor_query_timed 函数中判断失败后直接返回，成功就 return 0。注意主函数 main 中最后的返回值目前还是只有 -1 和 0 两种情况，即失败和成功；

- 上面 motor_query、motor_query_timed 作了错误的细分后下面可以进一步应用：应用到**通信统计成功率**上：在 `test_motor_feedback.c `中新建一个结构体 query_stats_t 统计各种指标，包括 attempts、success、timeouts、errors、time_errors:

  | 返回值 | 查询尝试 | 查询成功 | 超时 | 其他查询错误 | 测量错误 |
  | ------ | -------- | -------- | ---- | ------------ | -------- |
  | `0`    | +1       | +1       | —    | —            | —        |
  | `-1`   | +1       | —        | —    | +1           | —        |
  | `-2`   | +1       | —        | +1   | —            | —        |
  | `-3`   | —        | —        | —    | —            | +1       |
  | `-4`   | +1       | +1       | —    | —            | +1       |
  | `-5`   | +1       | +1       | —    | —            | +1       |

  之后在 main 中调用 motor_query_timed 的位置之后判断返回值，再根据返回值修改结构体里的各项数据（利用到我们编写的 query_stats_update 函数，里面是一连串 switch case 的判断；注意FEEDBACK_END_TIME_ERROR 和 FEEDBACK_INVALID_TIME 的情况下不要忘记把 success 变量 ++——能够执行到 `-4` 和 `-5` 的位置，说明电机查询已经成功），最后在 goto 的位置（即程序即将退出之前的位置）利用打印通信统计成功率的函数（也是我们提供，做的事很简单：把对应三种情况（status,position,speed）各自的 query_stats_t 结构体里的各项成员值打印出来；这里注意对应 attempts = 0 的情况不能简单滤掉：

  考虑一个场景：程序启动后，第一次状态查询前取时就失败了。

  ```
  attempts    = 0
  success     = 0
  timeouts    = 0
  errors      = 0
  time_errors = 1
  ```

  此时虽然尚未发起查询，却已经发生了一次测量错误。

  因此正确的做法是区分两种情况：

  | 条件            | 处理方式                   |
  | --------------- | -------------------------- |
  | `attempts > 0`  | 正常计算并打印成功率       |
  | `attempts == 0` | 打印计数，成功率显示 `N/A` |

  ）计算并打印结构体各项成员、 success / attempts （即 rate ）的值（结果以浮点数、百分比的形式），即可；

- 之后由 ai 修改测试文件和脚本，新增两个文件：
  
  - [tests/test_query_results.c](D:/Desktop/.hidden/WorkSpace/ChatGPT/Robot_JointControl_Platform/tests/test_query_results.c)
  - [tests/check_query_results.py](D:/Desktop/.hidden/WorkSpace/ChatGPT/Robot_JointControl_Platform/tests/check_query_results.py)

  增加了独立的本机测试入口，直接获取函数返回值，检查错误码在不同调用层之间的传播；并将连续反馈场景从 33 个增加到 38 个，增加通信统计检查；
  
  之后 Vm 上验收，ctest 5/5 通过，`query_results` 共 43 项返回值检查通过，`feedback_regression` 共 38 个场景通过，默认和 `--debug` 两种模式通过；

  具体解释见 obsidian；

  
  code -> git:
  
  ```
  communication: classify query results and track communication statistics
  ```
  
  
  

#  [ test(communication): reproduce stale CAN replies after query timeouts ]——27_01_01

- 上面的通信完成基础一版后，接下来考虑到长时间运行情况下、只要出现一次 timeout 程序就整体退出的情况；如果我们不希望这样而是说出现一次超时不打紧、再自动重试接收新的帧，那么就需要扩展现在程序的功能、考虑到更多的情况，首先是一个测试，针对这样一种情况：前一次查询确实是超时了，接下来重试、进行新的查询，在这新的查询的 poll 等待时间前一次查询的结果突然返回了，之后新的查询的结果也返回，两次查询的结果混在一起，能产生多种情况对实验造成不同程度的影响，想出来的初步的解决办法例如在接收新查询结果前清空队列等能起到一定效果，但还不是完整的考虑：

  ```
  时间        RK3588                         电机
  
     0 ms     发送位置查询 A ────────────────→
  
   500 ms     A 等待超时
  
   700 ms                  ←──────────────── A 的迟到回复
              旧回复进入接收队列
  
  1000 ms     发送位置查询 B ────────────────→
  
  1000 ms     读取队列中的旧回复 A
              ID 正确
              功能码正确
              长度正确
              校验正确
              解析成功
  
  1100 ms                  ←──────────────── B 的真正回复
  ```

  假设连续发送两次位置查询 A、B。

  - A 在 0 ms 发送，500 ms 超时。
  - B 在 1000 ms 发送，正常回复应在 1100 ms 到达。
  - A 的位置为 1.0°，B 的位置为 2.0°。

  如果 A 的回复迟到了，当前 `motor_query()` 能否正确区分两次回复？

  以下均为 **Windows 本机离线模拟结果**。

  | 场景              | 干扰帧到达时间 | B 返回时刻 | B 读取位置 | 结果     |
  | ----------------- | -------------- | ---------- | ---------- | -------- |
  | 正常对照          | 无             | 1100 ms    | 2.0°       | 正确     |
  | 不同命令干扰      | 700 ms         | 1100 ms    | 2.0°       | 正确过滤 |
  | A 在 B 发送前到达 | 700 ms         | 1000 ms    | 1.0°       | 误配     |
  | A 在 B 发送后到达 | 1050 ms        | 1050 ms    | 1.0°       | 误配     |

  四组实验中，B 的返回值均为 `0`。

  其中最后两组，B 自己的回复直到 1200 ms 仍留在接收队列中;

  之后即使利用零等待检查实现“发送前清理接收队列”仍不能完全解决问题：

  | 场景             | 清理前 | 清理后（预期） |
  | ---------------- | ------ | -------------- |
  | 正常回复         | 正确   | 正确           |
  | 不同命令干扰     | 正确   | 正确           |
  | 发送前旧回复到达 | 误配   | 正确           |
  | 发送后旧回复到达 | 误配   | 仍然误配       |

  即最后一种情况还是无可奈何，还得作进一步处理；

- 这一块的测试都是由 ai 编写代码、我再上 Vm 验证，代码部分说实话看得有点晕，了解个整体就差不多了，并且当前还并没有接入主代码，这里只是一个离线测试复现当前代码对上面这些个情况的处理结果而已；

- 后面考虑到这一块其实属于“提前考虑”的板块，当前我们并没有碰到这样的实际问题，并且真按“发送前清理接收队列“ -> 进一步解决的方案做下去的话会很枯燥，于是这一块的工作打算当作“代办项”放到后面来做；

  code -> git:

  ```
  test(communication): reproduce stale CAN replies after query timeouts
  ```

  ```
  tag: m2.3-communication-reliability
  ```

  

#  [ Add motor control commands and multi-frame CAN support ]——27_01_02

- 首先是要实现电机的使能，失能（F3）（5.3.2 51 页）、立即停止（FE）（5.3.15 61 页），这一块先查阅手册了解具体发送命令、预期接收命令，之后写代码实现。这一部分代码与之前的“查询”有诸多重复之处，例如构造 can 结构体，id、发送、接收等，区别就在于解析和返回数据的处理这些地方，于是想到代码复用：把 motor_query 函数里的“判断参数、发送、poll、接收”等公共逻辑部分进一步抽成一个函数 motor_exchange ，把他放到 `motor_exchange.c/h`里供这里的 motor_query 调用（从而对我们之前已经完成的“查询”的功能没有半分影响，除了改一下 Makefile，CMakelists ，多一层包含关系之外），又可以供我们新增的 `motor_control.c/h`电机控制模块文件调用，这样我们的电机控制模块里只需要1. 构造要发送的包、2. 调用”发送、接收“的公共模块、3. 判断返回结果 即可，之后 ai 修改 `test_motor_control.c `、`check_control.py`测试文件和脚本离线验证程序在不同情况下的返回值是否符合程序设计预期，以及修改了 `query_fixture.c` 给测试环境引入一些新的处理情况（reject_e2、reject_ee、unexpected_code）；

- 之后实现简单的运动控制： X 固件的“梯形曲线加减速位置模式控制”（FD）(5.3.10 56页)，与上面的步骤大同小异，最主要的区别在于这要分两包发送：

  <img src="./pic/Trapezoidal_Curve_Control.png" alt="Trapezoidal_Curve_Contro" style="zoom:80%;" />

  于是先实现“待发送两包”的部分：

  | 下标 | `tx[0].data`        | `tx[1].data`       |
  | ---- | ------------------- | ------------------ |
  | 0    | `0xFD`              | `0xFD`             |
  | 1    | direction           | angle 第 31～24 位 |
  | 2    | acceleration 高字节 | angle 第 23～16 位 |
  | 3    | acceleration 低字节 | angle 第 15～8 位  |
  | 4    | deceleration 高字节 | angle 第 7～0 位   |
  | 5    | deceleration 低字节 | `0x02`             |
  | 6    | max_speed 高字节    | `0x00`             |
  | 7    | max_speed 低字节    | `MOTOR_CHECK_BYTE` |

  （“运动模式”的 02 表示相对当前实时位置进行相对位置运动、“同步模式”的 00 表示立即执行 ）

  实现完就到了“调用公共模块”的阶段，这里必须要是“发两次一帧、等待接收一次回复”而不能是简单的“发一帧，等待一次回复、再发一帧，等待一次回复”，为了实现这点，即要在 motor_exchange 这个公共模块中做一定的修改： poll 之前利用 for 循环根据我们需要发包的个数选择调用几次 can_send_frame（这里我们设置成调用两次），之后还像之前一样的 poll、等待接收回复、返回结果；

  这里注意由于“查询”这一块 motor_query 里我们调用了 `motor_exchange(can, &tx, parse_reply, result)`，为了兼容这里的接口，我们在他原来实现的基础上作上面所述的修改后给他换一个名字，改造成一个新的 `motor_exchange_frames(can, tx, count, parse_control_reply, &reply)`（多了一个 count 参数表示发几包）函数，同时为了保留 motor_exchange 这个壳，新建一个 `motor_exchange(can, &tx, parse_reply, result)`函数里面包住`motor_exchange_frames(can, tx, 1, parse_reply, result);`的实现，这样即能实现兼容了（兼容之前的“查询”功能和这里的“发送多包”需求）；

  至于“返回结果的判断”这里，不需要担心第二包 id | 0x01 进入 send_control （封装“检查各项参数”、“调用公共模块”、“判断返回结果”各项操作的函数）后 id 检查不通过的问题，具体原因见 obsidian；

  之后还像之前一样 ai 修改 `test_motor_control.c `、`check_control.py`测试文件和脚本离线验证程序在不同情况下的返回值是否符合程序设计预期，以及修改 `query_fixture.c` 给测试环境引入一些新的处理情况（second_send_error, delayed_slient）；

  并未做实际上板上机实验，受限于尚未有“电机固定与轴端防护”，以及对急停、继电器的引入时机的考虑等，当前只有一个已安装 2 A 保险片作为供电保护；

  code -> git:

  ```
  Add motor control commands and multi-frame CAN support
  ```

  

