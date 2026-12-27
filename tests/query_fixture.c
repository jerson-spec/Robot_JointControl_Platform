/* 仅用于离线测试。用可控的时钟和帧序列运行真实命令入口。 */
#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "can.h"

static int elapsed_ms, sends, reads;
static int polls, request_reads;
static struct can_frame request;
static const char *current;
static int feedback;

static int scenario(const char *name)
{
    return current && strcmp(current, name) == 0;
}

void can_init(can_t *can) { can->fd = -1; }

int can_open(can_t *can)
{
    can->fd = 42;
    fprintf(stderr, "fixture: open\n");
    return 0;
}

void can_close(can_t *can)
{
    can->fd = -1;
    fprintf(stderr, "fixture: sent=%d reads=%d elapsed=%d\n", sends, reads, elapsed_ms);
}

int can_send_frame(can_t *can, const struct can_frame *frame)
{
    (void)can;
    request = *frame;
    ++sends;
    /* 等待上限和首帧故障按请求计算，收发次数与模拟时间按进程累计。 */
    polls = request_reads = 0;
    current = getenv("QUERY_CASE");
    feedback = scenario("feedback");
    if (feedback) {
        const char *at = getenv("QUERY_AT");
        current = at && atoi(at) == sends ? getenv("QUERY_FAULT") : NULL;
    }
    fprintf(stderr, "fixture: tx=%08x/%u/%02x%02x\n", frame->can_id,
            (unsigned)frame->can_dlc, frame->data[0], frame->data[1]);
    if (scenario("send_error")) {
        fprintf(stderr, "can write error\n");
        return -1;
    }
    return 0;
}

int clock_gettime(int clock_id, struct timespec *ts)
{
    (void)clock_id;
    ts->tv_sec = elapsed_ms / 1000;
    ts->tv_nsec = (elapsed_ms % 1000) * 1000000L;
    return 0;
}

int poll(struct pollfd *fds, nfds_t count, int timeout)
{
    if (++polls > 20 || count != 1 || fds->fd != 42 || timeout <= 0)
        abort();

    if (scenario("silent") || timeout < 100) {
        elapsed_ms += timeout;
        return 0;
    }
    elapsed_ms += 100;
    if (scenario("interrupt") && polls == 1) {
        errno = EINTR;
        return -1;
    }
    fds->revents = scenario("poll_error") ? POLLERR : POLLIN;
    return 1;
}

int can_recv_frame(can_t *can, struct can_frame *frame)
{
    (void)can;
    ++reads;
    ++request_reads;
    if (scenario("read_error")) {
        fprintf(stderr, "can read error\n");
        return -1;
    }

    const struct can_frame status = {
        .can_dlc = 3, .data = {0x3a, 3, 0x6b}
    };
    const struct can_frame position = {
        .can_dlc = 7, .data = {0x36, 1, 0, 0, 1, 0x23, 0x6b}
    };
    const struct can_frame speed = {
        .can_dlc = 5, .data = {0x35, 1, 1, 0x23, 0x6b}
    };
    switch (request.data[0]) {
    case 0x3a: *frame = status; break;
    case 0x36: *frame = position; break;
    case 0x35: *frame = speed; break;
    default: return -1;
    }
    frame->can_id = request.can_id;
    if (feedback) {
        /* 第 n 轮的状态字为 n，角度为 n°，转速为 -2n rpm，便于查出旧值复用。 */
        int round_no = (sends - 1) / 3 + 1;
        switch (request.data[0]) {
        case 0x3a:
            frame->data[1] = (uint8_t)round_no;
            break;
        case 0x36:
            frame->data[1] = 0;
            frame->data[4] = 0;
            frame->data[5] = (uint8_t)(round_no * 10);
            break;
        case 0x35:
            frame->data[2] = 0;
            frame->data[3] = (uint8_t)(round_no * 20);
            break;
        }
    }
    if (scenario("stalled"))
        frame->data[1] = 0xfc;
    if (scenario("zero"))
        memset(frame->data + 1, 0, frame->can_dlc - 2);
    if (scenario("positive"))
        frame->data[1] = 0;
    if (scenario("max_positive") || scenario("max_negative")) {
        frame->data[1] = scenario("max_negative") ? 1 : 0;
        frame->data[2] = 0x13;
        frame->data[3] = 0x88;
    }
    if (scenario("high")) {
        frame->data[1] = 0;
        frame->data[2] = 0x80;
        frame->data[4] = 0;
        frame->data[5] = 1;
    }
    if (scenario("noise"))
        frame->data[0] = 0x1f;
    if (request_reads == 1) {
        if (scenario("over_limit")) {
            frame->data[2] = 0x13;
            frame->data[3] = 0x89;
        }
        if (scenario("wrong_command"))
            frame->data[0] = 0x36;
        if (scenario("long")) {
            frame->data[frame->can_dlc] = 0x6b;
            ++frame->can_dlc;
        }
        if (scenario("short")) {
            --frame->can_dlc;
            frame->data[frame->can_dlc - 1] = 0x6b;
        }
        if (scenario("other_id"))
            frame->can_id ^= 1;
        if (scenario("standard"))
            frame->can_id ^= CAN_EFF_FLAG;
        if (scenario("remote"))
            frame->can_id |= CAN_RTR_FLAG;
        if (scenario("checksum"))
            frame->data[frame->can_dlc - 1] = 0;
        if (scenario("sign"))
            frame->data[1] = 2;
    }
    return 0;
}
