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



  

