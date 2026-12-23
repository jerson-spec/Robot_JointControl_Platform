#include <stdio.h>
#include <errno.h>
#include <poll.h>
#include <ctype.h>
#include <stdint.h>
#include <time.h>
#include <string.h>
#include <stdlib.h>

#include "can.h"
#include "motor_protocol.h"

static double ts_to_ms(const struct timespec *ts)
{
    return ts->tv_sec * 1000.0 + ts->tv_nsec / 1000000.0;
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
*	./test_motor_position <id> <0/1> 
*	0/1 set for EFF frame judge; 
*/
int main(int argc, char** argv)
{
	can_t can;
	unsigned int id;
	unsigned long v;
	unsigned long max_id;
	unsigned long frame_type;
	struct can_frame rx_frame  = {0};
	
	int ret;
	struct pollfd fds;
	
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

	/* 发送字节 36     6B */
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
	    .data = {0x36, 0x6B},
	};
	tx_frame.can_id  = id;
	
	if(can_send_frame(&can, &tx_frame) < 0)
	{
		goto clean;
	}

	/* 计算截止时间 */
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
			/* 接收 */
			if (can_recv_frame(&can, &rx_frame) < 0) {
				goto clean;
			}
			if (rx_frame.can_id != tx_frame.can_id) {
			    /** CAN ID 或帧类型不匹配 **/
				fprintf(stderr,"rx frame id: %x != tx frme id: %x\n",
					rx_frame.can_id,tx_frame.can_id);
				continue;
			}

			/* 解析 */
			double angle = 0.0;
			ret = parse_motor_position(
					(const uint8_t*)rx_frame.data, rx_frame.can_dlc, &angle
				);
			
			/* 打印信息 */
			printf("ret   = %d\n", ret);
			if (ret < 0)
    			continue;
			
			printf("angle = %.1f°\n", angle);
			break;
		}
		else{
			fprintf(stderr, "Poll Revents Mismatch POLLIN!\n");
			goto clean;
		}
	}

	/* 退出 */
	can_close(&can);
	return 0;

clean:
	can_close(&can);
	return -1;
}
