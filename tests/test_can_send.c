#include <stdio.h>
#include <string.h>
#include "can.h"

int main(int argc,char**argv)
{
	can_t can;

	const struct can_frame frame = {
		.can_id = 0x01 | CAN_EFF_FLAG,
		.can_dlc = 2,
		.data = {0x01, 0x02},
	};

	can_init(&can);
	
	if(can_open(&can) < 0){
		can_close(&can);
		return -1;
	}
	
	if(can_send_frame(&can, &frame) < 0)
	{
		can_close(&can);
		return -1;
	}

	can_close(&can);
	return 0;
}

