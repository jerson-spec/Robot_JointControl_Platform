#ifndef MOTOR_PROTOCOL_H
#define MOTOR_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MOTOR_STATUS     0x3A
#define MOTOR_POSITION   0x36
#define MOTOR_SPEED 	 0x35
#define MOTOR_CHECK_BYTE 0x6B

typedef struct {
    bool enabled;
    bool reached;
    bool stalled;
    bool stall_protected;
} motor_status_t;

/* 输入为完整 CAN 数据区及其有效长度。成功返回 0，失败返回 -1 并保持输出不变。 */
int parse_motor_status(const uint8_t *data, size_t len, motor_status_t *motor);
int parse_motor_position(const uint8_t *data, size_t len, double *angle);
int parse_motor_speed(const uint8_t *data, size_t len, double *rpm);


#endif
