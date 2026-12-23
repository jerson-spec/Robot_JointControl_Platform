#ifndef MOTOR_QUERY_CLI_H
#define MOTOR_QUERY_CLI_H

#include "motor_query.h"

/* 两个板端程序共用参数校验、设备生命周期和退出码约定。 */
int run_motor_query(int argc, char **argv, uint8_t command,
                    motor_reply_fn parse_reply, void *result);

#endif
