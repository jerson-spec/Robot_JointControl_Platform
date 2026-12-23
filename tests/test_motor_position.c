#include <stdio.h>

#include "motor_protocol.h"
#include "motor_query_cli.h"

static int position_reply(const uint8_t *data, size_t len, void *result)
{
    int ret = parse_motor_position(data, len, result);
    printf("ret   = %d\n", ret);
    return ret;
}

int main(int argc, char **argv)
{
    double angle;
    if (run_motor_query(argc, argv, MOTOR_POSITION, position_reply, &angle) < 0)
        return -1;

    printf("angle = %.1f°\n", angle);
    return 0;
}
