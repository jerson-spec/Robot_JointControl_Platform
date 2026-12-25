#include <stdio.h>
#include <string.h>
#include "can_print.h"

int main(int argc,char**argv)
{
	(void)argc;
	(void)argv;
	can_t can;
	struct can_frame frame;
	
	memset(&frame, 0, sizeof(frame));
	
	can_init(&can);

	if(can_open(&can) < 0){
		can_close(&can);
		return -1;
	}

	while(1)
	{
		if(can_recv_frame(&can, &frame) < 0)
		{
			can_close(&can);
			return -1;
		}
		can_print_frame(stdout, &frame);
		if (fflush(stdout) == EOF)
			perror("fflush");
	}
	
	return 0;
}
