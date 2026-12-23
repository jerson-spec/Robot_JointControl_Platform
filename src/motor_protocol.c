#include <stdio.h>

#include "motor_protocol.h"

/*
*	motor position parse interface
*	eg: 36 01 00 00 01 23 6B -> -29.1°
*/
int parse_motor_position(const uint8_t *data, size_t len, double *angle)
{
	uint32_t value = 0;
	if(data == NULL || angle == NULL){
		fprintf(stderr, "null pointer!\n");
		return -1;
	}
	if(len != 7){
		fprintf(stderr, "len(%zu) error!, expected: 7\n",len);
		return -1;
	}

	if(*data != 0x36 || *(data + 6) != 0x6B){
		fprintf(stderr, "function(0x%x) or check(0x%x) byte error!\n", 
			*data, *(data + 6));
		return -1;
	}

	if(*(data + 1) != 0x00 && *(data + 1) != 0x01){
		fprintf(stderr, "sign byte(0x%x) error!\n", *(data + 1));
		return -1;
	}

	value = ((uint32_t)data[2] << 24) |
        ((uint32_t)data[3] << 16) |
        ((uint32_t)data[4] << 8)  |
         (uint32_t)data[5];

	*angle = (*(data + 1) == 0x01) ? -(double)value / 10.0 : (double)value / 10.0;

	return 0;
}

