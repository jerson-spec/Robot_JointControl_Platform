#include <stdio.h>
#include "can.h"

int main(int argc,char**argv)
{
	can_t can;
	
	if(can_recv(&can) < 0)
	{
		return -1;
	}

	return 0;
}
