#include "motor_protocol.h"
#include "motor_query.h"

int status_reply(const uint8_t *data, size_t len, void *result)
{
    return parse_motor_status(data, len, result);
}

int position_reply(const uint8_t *data, size_t len, void *result)
{
    return parse_motor_position(data, len, result);
}

int speed_reply(const uint8_t *data, size_t len, void *result)
{
    return parse_motor_speed(data, len, result);
}

int motor_query(can_t *can, canid_t id, uint8_t command,
                motor_reply_fn parse_reply, void *result)
{
    const struct can_frame tx = {
        .can_id = id,
        .can_dlc = 2,
        .data = {command, MOTOR_CHECK_BYTE},
    };
    enum motor_exchange_result ret = motor_exchange(can, &tx, parse_reply, result);
    if (ret == MOTOR_EXCHANGE_OK)
        return MOTOR_QUERY_OK;
    if (ret == MOTOR_EXCHANGE_TIMEOUT)
        return MOTOR_QUERY_TIMEOUT;
    return MOTOR_QUERY_ERROR;
}
