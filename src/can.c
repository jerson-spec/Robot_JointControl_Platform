#include <stdio.h>
#include <sys/types.h>			/* See NOTES */
#include <sys/socket.h>
#include <unistd.h>

#include <linux/can.h>
#include <linux/can/raw.h>
#include <net/if.h>

#include <sys/ioctl.h>
#include <string.h>

#include "can.h"

#define can_device "can0"
#define buf_size 255

void can_init(can_t *can)
{
	memset(can, 0, sizeof(can_t));
	
	can->fd = -1;
	
	snprintf(can->name, sizeof(can->name), "%s", can_device);
}

static int can_socket(can_t *can)
{
	/* socket */
	can->fd = socket(AF_CAN, SOCK_RAW, CAN_RAW);  
	if(can->fd < 0){
		perror("socket");
		return -1;
	}
	return 0;
}

static int can_bind(can_t *can)
{
	struct sockaddr_can addr;
	struct ifreq ifr;
	int ret;
	
	if (!can || can->fd < 0)
        return -1;
	
	memset(&addr, 0, sizeof(addr));
	memset(&ifr, 0, sizeof(ifr));

	snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", can->name);
	
	if(ioctl(can->fd, SIOCGIFINDEX, &ifr) < 0){
		perror("ioctl");
		return -1;
	}
	can->index = ifr.ifr_ifindex;
	
	addr.can_family = AF_CAN;
	addr.can_ifindex = can->index;
	
	/* bind */
	ret = bind(can->fd, (const struct sockaddr *)&addr, sizeof(addr));
	if(ret < 0){
		perror("bind");
		return -1;
	}
	return 0;
}

static int can_write(can_t *can)
{	
	int ret;
	struct can_frame frame;
	unsigned char data[] = {0x01, 0x02};
	
	memset(&frame, 0, sizeof(frame));

	frame.can_id  = 0x01 | CAN_EFF_FLAG;
	frame.can_dlc = 2;
	//strcpy(frame.data, data);
	memcpy(frame.data, data, sizeof(data));
		
	/* write */	
	ret = write(can->fd, &frame, sizeof(frame));
	if(ret < 0){
		perror("write");
	}
	else if(ret != sizeof(frame)){
		ret = -1;
		perror("short write");
	}
	
	/* close */
	
	return (ret < 0)? -1 : 0;
}

static int can_read(can_t *can)
{	
	int ret;
	struct can_frame frame;
	unsigned char buf[buf_size];
	FILE* out = stdout;
	int n,i;
	
	/* read */
	while(1)
	{
		ret = read(can->fd, &frame, sizeof(frame));
		if(ret == sizeof(frame)){
			if(frame.can_id & CAN_EFF_FLAG)
				n = snprintf(buf, buf_size, "%08x  ", frame.can_id & CAN_EFF_MASK);
			else
				n = snprintf(buf, buf_size, "%08x  ", frame.can_id & CAN_SFF_MASK);

			if(frame.can_id & CAN_RTR_FLAG){
				snprintf(buf + n, buf_size - n, "remote frame");
				goto flush;
			}
			if(frame.can_id & CAN_ERR_FLAG){
				snprintf(buf + n, buf_size - n, "error frame");
				goto flush;
			}
			
			n += snprintf(buf + n, buf_size - n, "[%03d]  ", frame.can_dlc);
			
			for(i = 0; i < frame.can_dlc; i++){
				n += snprintf(buf + n, buf_size - n, "%02x ", frame.data[i]);
			}
	flush:
			fprintf(out, "%s\n", buf);
			if(fflush(out) < 0){
				perror("fflush");
			}

		}
		else{
			perror("read");
		}
		
	}

	/* 暂时永远无法执行到这,先这么用 */
		
	/* close */

	return (ret < 0)? -1 : 0;
}

int can_send(can_t *can)
{
	int ret = 0;
	can_init(can);
	if(can_socket(can) < 0){
		/* 后续函数里 perror 替换为日志打印错误，并删除这里的重复打印 */
		fprintf(stderr, "%s", "can socket error\n");
		ret = -1;
	}
	if(can_bind(can) < 0){
		fprintf(stderr, "%s", "can bind error\n");
		ret = -1;
	}

	/* 当前向固定对象发送固定长度的固定值 */
	/* 后续 write 函数新增一个参数，用来衡量发送帧数量以及对应的 id、length、data */
	if(can_write(can) < 0){
		fprintf(stderr, "%s", "can write error\n");
		ret = -1;
	}
	return ret;
}

int can_recv(can_t *can)
{
	int ret = 0;
	can_init(can);
	if(can_socket(can) < 0){
		fprintf(stderr, "%s", "can socket error\n");
		ret = -1;
	}
	if(can_bind(can) < 0){
		fprintf(stderr, "%s", "can bind error\n");
		ret = -1;
	}

	/* 当前没有处理循环退出条件 */
	if(can_read(can) < 0){
		fprintf(stderr, "%s", "can write error\n");
		ret = -1;
	}
	return ret;
}
