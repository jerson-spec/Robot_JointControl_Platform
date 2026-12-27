#include <stdio.h>

#include "motor_protocol.h"
#include "motor_query_cli.h"

int main(int argc, char **argv)
{
    canid_t id;
    if (parse_motor_query_args(argc, argv, &id) < 0)
        return -1;

    can_t can;
    can_init(&can);
    int ret = can_open(&can);
    if (ret == 0) {
        /* 10 轮顺序查询，共用同一个接收队列。 */
        for (int i = 0; i < 10; ++i) {
            motor_status_t status;
            double position, speed;
            if (motor_query(&can, id, MOTOR_STATUS, status_reply, &status) != 0 ||
                motor_query(&can, id, MOTOR_POSITION, position_reply, &position) != 0 ||
                motor_query(&can, id, MOTOR_SPEED, speed_reply, &speed) != 0) {
                fprintf(stderr, "round %d motor query error!\n", i + 1);
                ret = -1;
                break;
            }

            printf("round [%02d]: En:%d, Re:%d, St:%d, Sp:%d, angle:%.1f°, rpm:%.1f;\n",
                   i + 1, status.enabled, status.reached, status.stalled,
                   status.stall_protected, position, speed);
        }
    }

    can_close(&can);
    return ret;
}
