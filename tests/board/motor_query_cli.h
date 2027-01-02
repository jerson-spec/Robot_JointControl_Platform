#ifndef MOTOR_QUERY_CLI_H
#define MOTOR_QUERY_CLI_H

#include "motor_query.h"

/* 校验 ID、帧类型和 --debug，设置日志开关，返回含帧标志的 ID。 */
int parse_motor_query_args(int argc, char **argv, canid_t *id);

/* 单次查询负责打开和关闭设备。连续采集只复用上面的参数解析。 */
int run_motor_query(int argc, char **argv, uint8_t command,
                    motor_reply_fn parse_reply, void *result);

#endif
