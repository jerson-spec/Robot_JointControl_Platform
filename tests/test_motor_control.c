/* 只链接本机模拟器，以下参数仅用于核对报文字节。 */
#include <stdio.h>
#include <string.h>

#include "motor_control.h"

int main(int argc, char **argv)
{
    if (argc != 2)
        return 2;
    can_t can;
    can_init(&can);
    if (can_open(&can) < 0)
        return 2;

    const canid_t id = CAN_EFF_FLAG | 0x100;
    const motor_motion_t motion = {
        .direction = 0, .acceleration = 300, .deceleration = 500, .max_speed = 120, .angle = 900,
    };
    int rc;
    if (strcmp(argv[1], "enable") == 0)
        rc = motor_set_enabled(&can, id, true);
    else if (strcmp(argv[1], "disable") == 0)
        rc = motor_set_enabled(&can, id, false);
    else if (strcmp(argv[1], "stop") == 0)
        rc = motor_stop(&can, id);
    else if (strcmp(argv[1], "move") == 0)
        rc = motor_move_relative(&can, id, &motion);
    else if (strcmp(argv[1], "move_bytes") == 0) {
        const motor_motion_t sample = {
            .direction = 1, .acceleration = 0xffff, .deceleration = 0x1234,
            .max_speed = 30000, .angle = 0x89abcdefU,
        };
        rc = motor_move_relative(&can, CAN_EFF_FLAG | 0x200, &sample);
    } else if (strcmp(argv[1], "invalid_move") == 0) {
        motor_motion_t bad = motion;
        bad.direction = 2;
        if (motor_move_relative(&can, id, NULL) != MOTOR_CONTROL_ERROR ||
            motor_move_relative(&can, id | 1, &motion) != MOTOR_CONTROL_ERROR ||
            motor_move_relative(&can, id, &bad) != MOTOR_CONTROL_ERROR)
            return 1;
        bad = motion;
        bad.max_speed = 30001;
        rc = motor_move_relative(&can, id, &bad);
    } else if (strcmp(argv[1], "invalid") == 0) {
        const canid_t bad[] = {0x100, CAN_EFF_FLAG, id | 1, id | CAN_RTR_FLAG, id | CAN_ERR_FLAG};
        for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
            if (motor_stop(&can, bad[i]) != MOTOR_CONTROL_ERROR)
                return 1;
        rc = motor_set_enabled(NULL, id, true);
    } else {
        return 2;
    }
    can_close(&can);
    printf("%d\n", rc);
    return 0;
}
