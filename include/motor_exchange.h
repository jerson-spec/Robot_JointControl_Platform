#ifndef MOTOR_EXCHANGE_H
#define MOTOR_EXCHANGE_H

#include <stddef.h>
#include <stdint.h>

#include "can.h"

/* 返回 0 表示已解析出有效应答（包括驱动器拒绝）。否则保持输出不变并继续等待。 */
typedef int (*motor_reply_fn)(const uint8_t *data, size_t len, void *result);

enum motor_exchange_result {
    MOTOR_EXCHANGE_OK,
    MOTOR_EXCHANGE_INVALID,
    MOTOR_EXCHANGE_SEND_ERROR,
    MOTOR_EXCHANGE_TIMEOUT,
    MOTOR_EXCHANGE_WAIT_ERROR,
    MOTOR_EXCHANGE_PARTIAL_SEND,
};

/* 调用期间独占接收队列。只发送一次，发送成功后共用 500 ms 应答预算。 */
enum motor_exchange_result motor_exchange(can_t *can, const struct can_frame *tx,
                                          motor_reply_fn parse_reply, void *result);

/* 同一条命令按数组顺序发送，末帧写入成功后按首帧 ID 等待一次应答。 */
enum motor_exchange_result motor_exchange_frames(can_t *can, const struct can_frame *tx,
                                                 size_t count, motor_reply_fn parse_reply,
                                                 void *result);

#endif
