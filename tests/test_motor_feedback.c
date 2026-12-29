#include <stdio.h>
#include <time.h>
#include <errno.h>
#include <string.h>

#include "motor_protocol.h"
#include "motor_query_cli.h"

static int time_after(struct timespec a, struct timespec b)
{
    return a.tv_sec > b.tv_sec ||
           (a.tv_sec == b.tv_sec && a.tv_nsec > b.tv_nsec);
}

int main(int argc, char **argv)
{
    canid_t id;
    if (parse_motor_query_args(argc, argv, &id) < 0)
        return -1;

    can_t can;
    can_init(&can);
    int ret = can_open(&can);

    if (ret == 0) {
        ret = -1;
        struct timespec next;
        if (clock_gettime(CLOCK_MONOTONIC, &next) != 0) {
            fprintf(stderr, "clock get time error!\n");
            goto close;
        }
        /* 10 轮顺序查询，共用同一个接收队列。 */
        for (int i = 0; i < 10; ++i) {
            int err;
            motor_status_t status;
            double position, speed;
            struct timespec cur;

            if (i > 0) {
                next.tv_sec += 1;

                if (clock_gettime(CLOCK_MONOTONIC, &cur) != 0) {
                    fprintf(stderr, "clock get time error!\n");
                    goto close;
                }
                while (time_after(cur, next))
                    next.tv_sec += 1;

                do {
                    err = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
                } while (err == EINTR);

                if (err != 0) {
                    fprintf(stderr, "clock sleep error: %s in round [%d]!\n",
                        strerror(err), i + 1);
                    goto close;
                }
            }

            if (motor_query(&can, id, MOTOR_STATUS, status_reply, &status) != 0 ||
                motor_query(&can, id, MOTOR_POSITION, position_reply, &position) != 0 ||
                motor_query(&can, id, MOTOR_SPEED, speed_reply, &speed) != 0) {
                fprintf(stderr, "round %d motor query error!\n", i + 1);
                goto close;
            }

            printf("round [%02d]: En:%d, Re:%d, St:%d, Sp:%d, angle:%.1f°, rpm:%.1f;\n",
                   i + 1, status.enabled, status.reached, status.stalled,
                   status.stall_protected, position, speed);
        }
        ret = 0;
    }
close:
    can_close(&can);
    return ret;
}
