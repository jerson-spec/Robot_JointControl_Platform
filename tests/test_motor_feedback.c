#include <stdint.h>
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

static double elapsed_ms(struct timespec start, struct timespec end)
{
    int64_t elapsed_ns = (end.tv_sec - start.tv_sec) * 1000000000LL
                         + (end.tv_nsec - start.tv_nsec);

    return elapsed_ns / 1000000.0;
}

static int motor_query_timed(can_t *can, canid_t id, uint8_t command,
                             motor_reply_fn parse_reply, void *result,
                             struct timespec t0, double *t_elapsed_ms, 
                             double *t_rtt_ms, int round)
{
    struct timespec t_now;
    struct timespec t_start;
    if (clock_gettime(CLOCK_MONOTONIC, &t_start) != 0) {
        fprintf(stderr, "round %d clock_gettime failed before 0x%02X: %s\n",
                round + 1, command, strerror(errno));
        return -1;
    }
	
    if (motor_query(can, id, command, parse_reply, result) != 0) {
        fprintf(stderr, "round %d motor query error(0x%x)!\n", round + 1, command);
        return -1;
    }

    if (clock_gettime(CLOCK_MONOTONIC, &t_now) != 0) {
        fprintf(stderr, "round %d clock_gettime failed after 0x%02X: %s\n",
                round + 1, command, strerror(errno));
        return -1;
    }

    *t_elapsed_ms = elapsed_ms(t0, t_now);
	*t_rtt_ms = elapsed_ms(t_start, t_now);
	
    if (*t_elapsed_ms < 0 || *t_rtt_ms < 0) {
        fprintf(stderr, "round %d invalid timestamp after 0x%02X: "
				"elapsed = %.3f ms, rtt = %.3f ms\n",
                round + 1, command, *t_elapsed_ms, *t_rtt_ms);
        return -1;
    }
    return 0;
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
            fprintf(stderr, "clock get time error!in line(%d)\n", __LINE__);
            goto close;
        }
        const struct timespec t0 = next;

        /* 10 轮顺序查询，共用同一个接收队列。 */
        for (int i = 0; i < 10; ++i) {
            int err;
            motor_status_t status;
            double position, speed;
            struct timespec cur;
            double t_status_ms, t_position_ms, t_speed_ms;
            double status_rtt_ms, position_rtt_ms, speed_rtt_ms;

            if (i > 0) {
                next.tv_sec += 1;

                if (clock_gettime(CLOCK_MONOTONIC, &cur) != 0) {
                    perror("clock_gettime during scheduling");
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

            /** status **/
            if (motor_query_timed(&can, id, MOTOR_STATUS, status_reply, &status,
                                  t0, &t_status_ms, &status_rtt_ms, i) != 0)
                goto close;

            /** position **/
            if (motor_query_timed(&can, id, MOTOR_POSITION, position_reply, &position,
                                  t0, &t_position_ms, &position_rtt_ms, i) != 0)
                goto close;

            /** speed **/
            if (motor_query_timed(&can, id, MOTOR_SPEED, speed_reply, &speed,
                                  t0, &t_speed_ms, &speed_rtt_ms, i) != 0)
                goto close;

            printf("round [%02d]: En:%d, Re:%d, St:%d, Sp:%d, angle:%.1f°, rpm:%.1f, "
                   "t_status_ms:%.3f, t_position_ms:%.3f, t_speed_ms:%.3f, "
                   "status_rtt_ms:%.3f, position_rtt_ms:%.3f, speed_rtt_ms:%.3f;\n",
                   i + 1, status.enabled, status.reached, status.stalled,
                   status.stall_protected, position, speed,
                   t_status_ms, t_position_ms, t_speed_ms,
                   status_rtt_ms, position_rtt_ms, speed_rtt_ms);
        }
        ret = 0;
    }
close:
    can_close(&can);
    return ret;
}
