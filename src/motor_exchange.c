#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <time.h>

#include "can_print.h"
#include "motor_log.h"
#include "motor_exchange.h"

#define REPLY_TIMEOUT_MS 500
#define NS_PER_MS 1000000LL

static int64_t monotonic_ns(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) < 0) {
        perror("clock_gettime");
        return -1;
    }
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

enum motor_exchange_result motor_exchange(can_t *can, const struct can_frame *tx,
                                          motor_reply_fn parse_reply, void *result)
{
    return motor_exchange_frames(can, tx, 1, parse_reply, result);
}

enum motor_exchange_result motor_exchange_frames(can_t *can, const struct can_frame *tx,
                                                 size_t count, motor_reply_fn parse_reply,
                                                 void *result)
{
    if (!can || can->fd < 0 || !tx || !count || !parse_reply || !result)
        return MOTOR_EXCHANGE_INVALID;
    for (size_t i = 0; i < count; ++i) {
        if (can_send_frame(can, &tx[i]) < 0)
            return i == 0 ? MOTOR_EXCHANGE_SEND_ERROR : MOTOR_EXCHANGE_PARTIAL_SEND;
    }

    /* 无关帧、无效回复和信号中断共用这个截止时间。 */
    int64_t start = monotonic_ns();
    if (start < 0)
        return MOTOR_EXCHANGE_WAIT_ERROR;
    const int64_t deadline = start + REPLY_TIMEOUT_MS * NS_PER_MS;
    struct pollfd fds = {.fd = can->fd, .events = POLLIN};

    for (;;) {
        int64_t now = monotonic_ns();
        if (now < 0)
            return MOTOR_EXCHANGE_WAIT_ERROR;
        int64_t left = deadline - now;
        if (left <= 0) {
            fprintf(stderr, "Timeout!\n");
            return MOTOR_EXCHANGE_TIMEOUT;
        }

        /* poll 的毫秒参数向上取整，返回 0 时以单调时钟为准。 */
        int wait_ms = (int)((left + NS_PER_MS - 1) / NS_PER_MS);
        int ready = poll(&fds, 1, wait_ms);
        if (ready < 0) {
            if (errno == EINTR)
                continue;
            perror("poll");
            return MOTOR_EXCHANGE_WAIT_ERROR;
        }
        if (ready == 0)
            continue;
        if ((fds.revents & (POLLERR | POLLHUP | POLLNVAL)) || !(fds.revents & POLLIN)) {
            fprintf(stderr, "CAN poll error: 0x%x\n", fds.revents);
            return MOTOR_EXCHANGE_WAIT_ERROR;
        }

        struct can_frame rx;
        if (can_recv_frame(can, &rx) < 0)
            return MOTOR_EXCHANGE_WAIT_ERROR;
        if (motor_debug_enabled())
            can_print_frame(stderr, &rx);
        if (rx.can_id != tx[0].can_id) {
            MOTOR_DEBUG("rx frame id: %x != tx frame id: %x\n", rx.can_id, tx[0].can_id);
            continue;
        }

        int ret = parse_reply(rx.data, rx.can_dlc, result);
        MOTOR_DEBUG("ret   = %d\n", ret);
        if (ret == 0)
            return MOTOR_EXCHANGE_OK;
    }
}
