#include <stdio.h>

#include "motor_control.h"
#include "motor_exchange.h"
#include "motor_protocol.h"

struct control_reply {
    uint8_t command;
    uint8_t code;
};

static int parse_control_reply(const uint8_t *data, size_t len, void *result)
{
    struct control_reply *reply = result;
    if (len != 3 || data[0] != reply->command || data[2] != MOTOR_CHECK_BYTE)
        return -1;
    if (data[1] != 0x02 && data[1] != 0xE2 && data[1] != 0xEE)
        return -1;

    reply->code = data[1];
    return 0;  /* 明确拒绝也是有效应答，立即结束等待。 */
}

static int send_control(can_t *can, const struct can_frame *tx, size_t count)
{
    /* 只允许非零单字节地址、包号 0 的扩展数据帧。 */
    if ((tx->can_id & ~0xFF00U) != CAN_EFF_FLAG || !(tx->can_id & 0xFF00U))
        return MOTOR_CONTROL_ERROR;

    struct control_reply reply = {.command = tx->data[0]};
    switch (motor_exchange_frames(can, tx, count, parse_control_reply, &reply)) {
    case MOTOR_EXCHANGE_OK:
        if (reply.code == 0x02)
            return MOTOR_CONTROL_ACK;
        fprintf(stderr, "Motor rejected 0x%02X (0x%02X)\n", reply.command, reply.code);
        return MOTOR_CONTROL_REJECTED;
    case MOTOR_EXCHANGE_SEND_ERROR:
        return MOTOR_CONTROL_SEND_ERROR;
    case MOTOR_EXCHANGE_PARTIAL_SEND:
        return MOTOR_CONTROL_PARTIAL_SEND;
    case MOTOR_EXCHANGE_TIMEOUT:
        return MOTOR_CONTROL_TIMEOUT;
    case MOTOR_EXCHANGE_WAIT_ERROR:
        return MOTOR_CONTROL_WAIT_ERROR;
    default:
        return MOTOR_CONTROL_ERROR;
    }
}

int motor_set_enabled(can_t *can, canid_t id, bool enabled)
{
    const struct can_frame tx = {
        .can_id = id, .can_dlc = 5,
        .data = {0xF3, 0xAB, enabled, 0x00, MOTOR_CHECK_BYTE},
    };
    return send_control(can, &tx, 1);
}

int motor_stop(can_t *can, canid_t id)
{
    const struct can_frame tx = {
        .can_id = id, .can_dlc = 4,
        .data = {0xFE, 0x98, 0x00, MOTOR_CHECK_BYTE},
    };
    return send_control(can, &tx, 1);
}

/*
*	Trapezoidal Curve Acceleration and Deceleration Position Mode Control
*/
int motor_move_relative(can_t *can, canid_t id, const motor_motion_t *motion)
{
    struct can_frame tx[2] = {0};

    /* 参数检查 */
	if (!motion)
    	return MOTOR_CONTROL_ERROR;
	if((motion->direction != 0 && motion->direction != 1) ||
		motion->max_speed > 30000){
        fprintf(stderr, "Motor move wrong params: "
			"direction=%d max speed=%u\n",
			motion->direction, motion->max_speed);
		return MOTOR_CONTROL_ERROR;
	}

    /* 构造第一帧 */
	tx[0].can_id = id;
	tx[0].can_dlc = 8;
	tx[0].data[0] = 0xFD;
	tx[0].data[1] = motion->direction;
	tx[0].data[2] = (motion->acceleration >> 8) & 0xFF;
	tx[0].data[3] = motion->acceleration & 0xFF;
	tx[0].data[4] = (motion->deceleration >> 8) & 0xFF;
	tx[0].data[5] = motion->deceleration & 0xFF;
	tx[0].data[6] = (motion->max_speed >> 8) & 0xFF;
	tx[0].data[7] = motion->max_speed & 0xFF;

    /* 构造第二帧 */
	tx[1].can_id = id | 0x01;
	tx[1].can_dlc = 8;
	tx[1].data[0] = 0xFD;
	tx[1].data[1] = (motion->angle >> 24) & 0xFF;
	tx[1].data[2] = (motion->angle >> 16) & 0xFF;
	tx[1].data[3] = (motion->angle >> 8) & 0xFF;
	tx[1].data[4] = motion->angle & 0xFF;
	tx[1].data[5] = 0x02;
	tx[1].data[6] = 0x00;
	tx[1].data[7] = MOTOR_CHECK_BYTE;

    return send_control(can, tx, 2);
}

