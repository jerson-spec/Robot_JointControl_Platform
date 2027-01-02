/* 仅本机实验。正式采集在首次失败时退出，这里特意复用同一个接收队列。 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "motor_log.h"
#include "motor_protocol.h"
#include "motor_query.h"

static int wait_until(struct timespec start, long offset_ms)
{
    start.tv_sec += offset_ms / 1000;
    start.tv_nsec += (offset_ms % 1000) * 1000000L;
    start.tv_sec += start.tv_nsec / 1000000000L;
    start.tv_nsec %= 1000000000L;
    int rc;
    do {
        rc = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &start, NULL);
    } while (rc == EINTR);
    return rc;
}

static int observe(can_t *can, char label, struct timespec start)
{
    double angle = -999.0;
    int rc = motor_query(can, CAN_EFF_FLAG | 0x100, MOTOR_POSITION,
                         position_reply, &angle);
    struct timespec end;
    if (clock_gettime(CLOCK_MONOTONIC, &end) != 0)
        return -1;
    long ms = (long)(end.tv_sec - start.tv_sec) * 1000L
              + (end.tv_nsec - start.tv_nsec) / 1000000L;
    printf("%c rc=%d end=%ld angle=%.1f\n", label, rc, ms, angle);
    return 0;
}

int main(int argc, char **argv)
{
    const char *mode = getenv("QUERY_CASE");
    if (!mode || strcmp(mode, "late_reply") != 0 || !getenv("QUERY_FAULT") ||
        argc > 2 || (argc == 2 && strcmp(argv[1], "--debug") != 0)) {
        fprintf(stderr, "Run via ctest -V -R late_reply or tests/scripts/check_late_reply.py\n");
        return 2;
    }
    motor_set_debug(argc == 2);
    can_t can;
    can_init(&can);
    if (can_open(&can) != 0)
        return 2;

    struct timespec start;
    /* B 提前返回时，继续推进时钟到 1200 ms，观察 B 自己的回复是否仍未读。 */
    int failed = clock_gettime(CLOCK_MONOTONIC, &start) != 0 ||
                 observe(&can, 'A', start) != 0 ||
                 wait_until(start, 1000) != 0 ||
                 observe(&can, 'B', start) != 0 ||
                 wait_until(start, 1200) != 0;
    can_close(&can);
    return failed;
}
