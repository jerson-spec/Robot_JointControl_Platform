#ifndef MOTOR_QUERY_H
#define MOTOR_QUERY_H

#include "motor_exchange.h"

enum motor_query_result {
	MOTOR_QUERY_OK		=  0,
	MOTOR_QUERY_ERROR 	= -1,
	MOTOR_QUERY_TIMEOUT = -2,
};

/* 公共解析回调。result 分别指向 motor_status_t、double（°）、double（rpm）。 */
int status_reply(const uint8_t *data, size_t len, void *result);
int position_reply(const uint8_t *data, size_t len, void *result);
int speed_reply(const uint8_t *data, size_t len, void *result);

/* 单帧只读查询。调用方持有已打开的 CAN 句柄，查询期间独占其接收队列。
*	return value:
*		MOTOR_QUERY_OK		(0):	success!
*		MOTOR_QUERY_ERROR	(-1):	error!
*		MOTOR_QUERY_TIMEOUT	(-2):	timeout!
*/
int motor_query(can_t *can, canid_t id, uint8_t command,
                motor_reply_fn parse_reply, void *result);

#endif
