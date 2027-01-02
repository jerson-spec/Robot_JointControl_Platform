#ifndef MOTOR_CONTROL_H
#define MOTOR_CONTROL_H

#include <stdbool.h>
#include <stdint.h>


#include "can.h"

enum motor_control_result {
    MOTOR_CONTROL_ACK        =  0,  /* 仅确认接收，不能证明动作完成 */
    MOTOR_CONTROL_ERROR      = -1,  /* 参数无效，未发送 */
    MOTOR_CONTROL_TIMEOUT    = -2,
    MOTOR_CONTROL_REJECTED   = -3,  /* E2 或 EE */
    MOTOR_CONTROL_SEND_ERROR = -4,
    MOTOR_CONTROL_WAIT_ERROR = -5,
    MOTOR_CONTROL_PARTIAL_SEND = -6, /* 首帧已写入，第二帧写入失败，执行结果未知 */
};

typedef struct {
	uint8_t direction;
	uint16_t acceleration;
	uint16_t deceleration;
	uint16_t max_speed;
	uint32_t angle;
}motor_motion_t;

/* 已打开的句柄，调用期间独占接收队列。id 为带 CAN_EFF_FLAG 的单轴首包 ID。
 * 每帧只发一次。部分发送、超时或等待出错时执行结果未知，不自动重发。 */
int motor_set_enabled(can_t *can, canid_t id, bool enabled);
int motor_stop(can_t *can, canid_t id);

/* X 固件 FD，相对当前实测位置。方向 0/1 为 CW/CCW，加减速度单位 rpm/s，
 * 速度单位 0.1 rpm，角度单位 0.1°（S_PosTDP 关闭）。 */
int motor_move_relative(can_t *can, canid_t id, const motor_motion_t *motion);

#endif
