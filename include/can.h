#ifndef __CAN_H_
#define __CAN_H_

typedef struct{
	int fd;
	
	/* device */
	char name[10];
	int index;
	
}can_t;


int can_send(can_t *can);
int can_recv(can_t *can);


#endif
