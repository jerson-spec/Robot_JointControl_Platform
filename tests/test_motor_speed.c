#include <stdio.h>

#include "motor_protocol.h"
#include "motor_query_cli.h"

int main(int argc, char **argv)
{
    double rpm;
    if (run_motor_query(argc, argv, MOTOR_SPEED, speed_reply, &rpm) < 0)
        return -1;

    printf("rpm = %.1f rpm\n", rpm);
    return 0;
}

