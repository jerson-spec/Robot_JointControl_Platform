#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <ctype.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "can.h"

typedef struct {
    bool enabled;
    bool reached;
    bool stalled;
    bool stall_protected;
} motor_status_t;

static double ts_to_ms(const struct timespec *ts)
{
    return ts->tv_sec * 1000.0 + ts->tv_nsec / 1000000.0;
}


static void parse_motor_status(uint8_t status, motor_status_t *motor)
{
	/* 使能状态标志 */
    motor->enabled         = (status & 0x01) != 0;
	/* 位置到达标志 */
    motor->reached         = (status & 0x02) != 0;
	/* 堵转标志 */
    motor->stalled         = (status & 0x04) != 0;
	/* 堵转保护标志 */
    motor->stall_protected = (status & 0x08) != 0;
}

/*
 * 严格解析无符号整数：
 *  - 拒绝空串、前导 '+'/'-'、无数字、尾随字符（"3AZ" 会因尾随 'Z' 被拒）
 *  - 检查 errno == ERANGE（溢出）
 *  - 检查 v <= max（范围）
 * 返回 0 成功，-1 失败。
 */
static int parse_ul(const char *s, int base, unsigned long max, unsigned long *out)
{
    char *end = NULL;
    unsigned long v;

    if (s == NULL || *s == '\0')
        return -1;
    if (isspace((unsigned char)*s) 
		|| *s == '-' || *s == '+')      /* strtoul 接受符号；"-1" 会得 ULONG_MAX */
        return -1;

    errno = 0;
    v = strtoul(s, &end, base);
    if (errno == ERANGE)             /* 超出 unsigned long */
        return -1;
    if (end == s)                    /* 一个数字都没读到（如 "GG"） */
        return -1;
    if (*end != '\0')                /* 尾随垃圾（如 "3AZ" 的 'Z'） */
        return -1;
    if (v > max)                     /* 超出目标类型范围 */
        return -1;

    *out = v;
    return 0;
}


/*
*	./test_motor_status <id> <0/1>
*	0/1 set for EFF frame judge; 
*/
int main(int argc, char** argv)
{
	can_t can;
	motor_status_t motor = {0};
	struct can_frame rx_frame  = {0};
	unsigned int id;
	unsigned long v;
	unsigned long frame_type;
	unsigned long max_id;
	struct pollfd fds;
	int ret;
	
	if(argc != 3){
		printf("Usage: %s <id> <0/1>\n",argv[0]);
		return -1;
	}
	
	/* can 初始化 */
	can_init(&can);

	/* 打开  socket */
	if(can_open(&can) < 0){
		goto clean;
	}

	/* 发送字节 */
	 /** 帧类型：仅 0 或 1，base 用 10 **/
    if (parse_ul(argv[2], 10, 1, &frame_type) < 0) {
        fprintf(stderr, "invalid frame type: %s (expect 0=std, 1=ext)\n", argv[2]);
		goto clean;
    }
	
	/** ID：标准帧 0x000~0x7FF，扩展帧 0x00000000~0x1FFFFFFF。base 16 **/
	max_id = frame_type ? CAN_EFF_MASK : CAN_SFF_MASK;
	if (parse_ul(argv[1], 16, max_id, &v) < 0) {
		fprintf(stderr, "invalid CAN id: %s (std 0x000-0x7FF, ext 0x0-0x1FFFFFFF)\n", argv[1]);
		goto clean;
	}
	id = (unsigned int)v;
	if (frame_type)
		id |= CAN_EFF_FLAG; 	

	struct can_frame tx_frame = {
	    .can_dlc = 2,
	    .data = {0x3A, 0x6B},
	};
	tx_frame.can_id  = id;
	
	if(can_send_frame(&can, &tx_frame) < 0)
	{
		goto clean;
	}
	
	struct timespec ts;
	double deadline_ms;
	double remaining_ms;
	
	if (clock_gettime(CLOCK_MONOTONIC, &ts) < 0) {
	    perror("clock_gettime");
	    goto clean;
	}
	deadline_ms = ts_to_ms(&ts) + 500.0;
	
	/* 等待接收 */
	fds.fd 	   = can.fd;
	fds.events = POLLIN;
	
	while(1)
	{
		/** 计算剩余时间 **/
		if (clock_gettime(CLOCK_MONOTONIC, &ts) < 0) {
		    perror("clock_gettime");
		    goto clean;
		}
		remaining_ms = deadline_ms - ts_to_ms(&ts);

		if (remaining_ms <= 0) {
		    fprintf(stderr, "Timeout!\n");
		    goto clean;
		}
		
		/** 向上取整 **/
		int wait_ms = (int)remaining_ms;
		if (wait_ms < remaining_ms)
		    ++wait_ms;

		ret = poll(&fds, 1, wait_ms);
		if (ret < 0) {
			if (errno == EINTR)
				continue;
		
			perror("poll");
			goto clean;
		}
		if (ret == 0)
			continue;

		if (fds.revents & (POLLERR | POLLHUP | POLLNVAL)) {
		    fprintf(stderr, "CAN poll error: 0x%x\n",
		            fds.revents);
		    goto clean;
		}
		if(fds.revents & POLLIN){
			/* 解析接收 */
			if (can_recv_frame(&can, &rx_frame) < 0) {
				goto clean;
			}
			if (rx_frame.can_id != tx_frame.can_id) {
			    /** CAN ID 或帧类型不匹配 **/
				fprintf(stderr,"rx frame id: %x != tx frme id: %x\n",
					rx_frame.can_id,tx_frame.can_id);
				continue;
			}

			if (rx_frame.can_dlc != 3) {
			    /** 数据长度错误 **/
				fprintf(stderr,"rx frame nums(%d) error\n",rx_frame.can_dlc);
				continue;
			}

			if (rx_frame.data[0] != 0x3A) {
			    /** 功能码错误 **/
				fprintf(stderr,"rx frame data0(%x) error\n",rx_frame.data[0]);
				continue;
			}

			if (rx_frame.data[2] != 0x6B) {
			    /** 校验字节错误 **/
				fprintf(stderr,"rx frame data2(%x) error\n",rx_frame.data[2]);
				continue;
			}
			
			parse_motor_status(rx_frame.data[1], &motor);

			printf("Enabled         : %d\n", motor.enabled);
			printf("Reached         : %d\n", motor.reached);
			printf("Stalled         : %d\n", motor.stalled);
			printf("Stall protected : %d\n", motor.stall_protected);
			break;
		}
		else{
			fprintf(stderr, "Poll Revents Mismatch POLLIN!\n");
			goto clean;
		}
	}
	
	/* 关闭 socket */
	can_close(&can);
	return 0;
	
clean:
	can_close(&can);
	return -1;
}
