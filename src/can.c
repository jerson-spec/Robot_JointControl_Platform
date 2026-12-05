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

void can_close(can_t *can)
{
	close(can->fd);

	memset(can, 0, sizeof(can_t));
	
	can->fd = -1;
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

static int can_write(can_t *can, const struct can_frame *frame)
{	
	int ret;
		
	/* write */	
	ret = write(can->fd, frame, sizeof(*frame));
	if(ret < 0){
		perror("write");
	}
	else if(ret != sizeof(*frame)){
		ret = -1;
		perror("short write");
	}
		
	return (ret < 0)? -1 : 0;
}

static int can_read(can_t *can, struct can_frame *frame)
{	
	int ret;
	unsigned char buf[buf_size];
	FILE* out = stdout;
	int n,i;
	
	/* read */
	ret = read(can->fd, frame, sizeof(*frame));
	if(ret < 0){
		perror("read");
		return -1;
	}
	if(ret == sizeof(*frame)){
		if(frame->can_id & CAN_EFF_FLAG)
			n = snprintf(buf, buf_size, "%08x  ", frame->can_id & CAN_EFF_MASK);
		else
			n = snprintf(buf, buf_size, "%08x  ", frame->can_id & CAN_SFF_MASK);

		if(frame->can_id & CAN_RTR_FLAG){
			snprintf(buf + n, buf_size - n, "remote frame");
			goto flush;
		}
		if(frame->can_id & CAN_ERR_FLAG){
			snprintf(buf + n, buf_size - n, "error frame");
			goto flush;
		}
		
		n += snprintf(buf + n, buf_size - n, "[%03d]  ", frame->can_dlc);
		
		for(i = 0; i < frame->can_dlc; i++){
			n += snprintf(buf + n, buf_size - n, "%02x ", frame->data[i]);
		}
flush:
		fprintf(out, "%s\n", buf);
		if(fflush(out) < 0){
			perror("fflush");
		}
	}
	else {
	    fprintf(stderr, "short read: got %d bytes, expected %zu\n",
	            ret, sizeof(*frame));
	    return -1;
	}

	return  0;
}

int can_open(can_t *can)
{	
	if(can_socket(can) < 0){
		/* 后续函数里 perror 替换为日志打印错误 */
		fprintf(stderr, "%s", "can socket error\n");
		return -1;
	}
	if(can_bind(can) < 0){
		fprintf(stderr, "%s", "can bind error\n");
		return -1;
	}
	return 0;
}

int can_send_frame(can_t *can, const struct can_frame *frame)
{
	int ret = 0;

	if(can_write(can, frame) < 0){
		fprintf(stderr, "%s", "can write error\n");
		ret = -1;
	}
	return ret;
}

int can_recv_frame(can_t *can, struct can_frame *frame)
{
	int ret = 0;

	if(can_read(can, frame) < 0){
		fprintf(stderr, "%s", "can read error\n");
		ret = -1;
	}

	return ret;
}
