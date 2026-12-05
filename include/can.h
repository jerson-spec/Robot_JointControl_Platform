#ifndef __CAN_H_
#define __CAN_H_

#include <linux/can.h>

typedef struct{
	int fd;
	
	/* device */
	char name[10];
	int index;
	
}can_t;


void can_init(can_t *can);
void can_close(can_t *can);
int can_open(can_t *can);


int can_send_frame(can_t *can, const struct can_frame *frame);
int can_recv_frame(can_t *can, struct can_frame *frame);


#endif
