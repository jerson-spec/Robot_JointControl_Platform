#include <stdio.h>

#include "motor_protocol.h"
#include "motor_query_cli.h"

int main(int argc, char **argv)
{
    double angle;
    if (run_motor_query(argc, argv, MOTOR_POSITION, position_reply, &angle) < 0)
        return -1;

    printf("angle = %.1f°\n", angle);
    return 0;
}
