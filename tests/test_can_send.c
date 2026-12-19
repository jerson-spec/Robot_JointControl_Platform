#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <ctype.h>

#include "can.h"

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


/* Usage:
* 	./test_can_send <id> <0/1> <n> <data1 data2...datan>
* 	0/1 set for EFF frame judge; n for num;
*/
int main(int argc,char**argv)
{
	unsigned char i;
	unsigned int id;
	unsigned char num;
	unsigned long v;
    unsigned long frame_type;
	unsigned long max_id;
	
	can_t can;
	struct can_frame frame = {0};

	/* Usage */
	if(argc < 4){
		printf("Usage: %s <id> <0/1> <n> <data1 data2...datan>\n",argv[0]);
		return -1;
	}

	/* frame format */
	 /** 帧类型：仅 0 或 1，base 用 10 **/
    if (parse_ul(argv[2], 10, 1, &frame_type) < 0) {
        fprintf(stderr, "invalid frame type: %s (expect 0=std, 1=ext)\n", argv[2]);
        return -1;
    }
	
	/** ID：标准帧 0x000~0x7FF，扩展帧 0x00000000~0x1FFFFFFF。base 16 **/
	max_id = frame_type ? CAN_EFF_MASK : CAN_SFF_MASK;
	if (parse_ul(argv[1], 16, max_id, &v) < 0) {
		fprintf(stderr, "invalid CAN id: %s (std 0x000-0x7FF, ext 0x0-0x1FFFFFFF)\n", argv[1]);
		return -1;
	}
	id = (unsigned int)v;
	if (frame_type)
		id |= CAN_EFF_FLAG; 		 

	/* num of data and judgement */
	/** DLC：0~8，base 10 **/
    if (parse_ul(argv[3], 10, CAN_MAX_DLEN, &v) < 0) {
        fprintf(stderr, "invalid dlc: %s (expect 0-8)\n", argv[3]);
        return -1;
    }
	num = (unsigned char)v;

	if (argc != 4 + (int)num) {  
		if(argc < 4 + (int)num)
	    	fprintf(stderr, "not enough data!\n");
		else
	    	fprintf(stderr, "%d data(s) cross the line!\n",argc - 4 - num);
	    return -1;
	}

	/* set frame */
	for(i = 0; i < num; i++){
		/** 数据字节：0x00~0xFF，base 16 **/
		if (parse_ul(argv[4 + i], 16, 0xFF, &v) < 0) {
			fprintf(stderr, "invalid data[%d]: %s (expect 00-FF)\n", i, argv[4 + i]);
			return -1;
		}
		frame.data[i] = (unsigned char)v;
	}
	
	frame.can_id  = id;
	frame.can_dlc = num;

	/* can send program */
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

