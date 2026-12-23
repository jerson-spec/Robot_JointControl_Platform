#include <stdio.h>

#include "motor_protocol.h"
#include "motor_query_cli.h"

static int status_reply(const uint8_t *data, size_t len, void *result)
{
    return parse_motor_status(data, len, result);
}

int main(int argc, char **argv)
{
    motor_status_t motor;
    if (run_motor_query(argc, argv, MOTOR_STATUS, status_reply, &motor) < 0)
        return -1;

    printf("Enabled         : %d\n", motor.enabled);
    printf("Reached         : %d\n", motor.reached);
    printf("Stalled         : %d\n", motor.stalled);
    printf("Stall protected : %d\n", motor.stall_protected);
    return 0;
}
