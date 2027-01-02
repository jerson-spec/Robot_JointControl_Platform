/* 仅用于离线测试。用可控的时钟和帧序列运行真实命令入口。 */
#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "can.h"

/* 首条回复跨过整秒，计算时间差时纳秒分量为负。 */
#define CLOCK_ORIGIN_MS 12950

static int elapsed_ms, sends, reads;
static int polls, request_reads, clocks_after_rx, request_clocks;
static struct can_frame request;
static const char *current;
static int feedback;
static const char *timer_case;
static int fault_at, round_ready;
static const char *fault;

/* 迟到帧实验按到达顺序预排最多两帧。发送下一条请求不会清空队列。
   [consumed, arrived) 可读，[arrived, scheduled) 尚未到达。 */
static struct {
    int at_ms;
    const char *source;
    struct can_frame frame;
} replies[2];
static int scheduled, arrived, consumed;

static void schedule_reply(int at_ms, const char *source, struct can_frame frame)
{
    if (scheduled >= 2 || (scheduled && at_ms < replies[scheduled - 1].at_ms))
        abort();
    replies[scheduled].at_ms = at_ms;
    replies[scheduled].source = source;
    replies[scheduled].frame = frame;
    ++scheduled;
}

static void setup_late_replies(const char *mode)
{
    const struct can_frame a = {
        .can_id = CAN_EFF_FLAG | 0x100, .can_dlc = 7,
        .data = {0x36, 0, 0, 0, 0, 10, 0x6b}
    };
    struct can_frame b = a;
    b.data[5] = 20;
    if (!mode)
        abort();
    if (strcmp(mode, "status") == 0) {
        const struct can_frame status = {
            .can_id = a.can_id, .can_dlc = 3, .data = {0x3a, 3, 0x6b}
        };
        schedule_reply(700, "status", status);
    } else if (strcmp(mode, "before_send") == 0) {
        schedule_reply(700, "A", a);
    } else if (strcmp(mode, "after_send") == 0) {
        schedule_reply(1050, "A", a);
    } else if (strcmp(mode, "baseline") != 0) {
        abort();
    }
    schedule_reply(1100, "B", b);
}

static void advance_to(int target_ms)
{
    while (arrived < scheduled && replies[arrived].at_ms <= target_ms) {
        fprintf(stderr, "late: queued=%s at=%d\n",
                replies[arrived].source, replies[arrived].at_ms);
        ++arrived;
    }
    elapsed_ms = target_ms;
}

static int scenario(const char *name)
{
    return current && strcmp(current, name) == 0;
}

static int timing(const char *name)
{
    return timer_case && strcmp(timer_case, name) == 0;
}

void can_init(can_t *can) { can->fd = -1; }

int can_open(can_t *can)
{
    can->fd = 42;
    current = getenv("QUERY_CASE");
    if (scenario("late_reply"))
        setup_late_replies(getenv("QUERY_FAULT"));
    feedback = scenario("feedback");
    timer_case = feedback ? getenv("QUERY_TIMER") : NULL;
    if (feedback) {
        const char *at = getenv("QUERY_AT");
        fault_at = at ? atoi(at) : 0;
        fault = getenv("QUERY_FAULT");
    }
    fprintf(stderr, "fixture: open\n");
    return 0;
}

void can_close(can_t *can)
{
    if (scenario("late_reply")) {
        if (consumed == arrived)
            fprintf(stderr, "late: pending=none\n");
        for (int i = consumed; i < arrived; ++i)
            fprintf(stderr, "late: pending=%s\n", replies[i].source);
    }
    can->fd = -1;
    fprintf(stderr, "fixture: sent=%d reads=%d elapsed=%d\n", sends, reads, elapsed_ms);
}

int can_send_frame(can_t *can, const struct can_frame *frame)
{
    (void)can;
    request = *frame;
    ++sends;
    /* 等待上限和首帧故障按请求计算，收发次数与模拟时间按进程累计。 */
    polls = request_reads = clocks_after_rx = request_clocks = 0;
    if (feedback) {
        if (frame->data[0] == 0x3a)
            fprintf(stderr, "timer: start=%d\n", elapsed_ms);
        round_ready = 0;
        current = fault_at == sends ? fault : NULL;
    }
    fprintf(stderr, "fixture: tx=%08x/%u/", frame->can_id, (unsigned)frame->can_dlc);
    for (size_t i = 0; i < frame->can_dlc && i < sizeof(frame->data); ++i)
        fprintf(stderr, "%02x", frame->data[i]);
    fputc('\n', stderr);
    if (scenario("late_reply"))
        fprintf(stderr, "late: send=%d\n", elapsed_ms);
    if (scenario("send_error") || (scenario("second_send_error") && sends == 2)) {
        fprintf(stderr, "can write error\n");
        return -1;
    }
    if (scenario("send_delay"))
        elapsed_ms += 5;
    if (scenario("delayed_silent") && sends == 2)
        elapsed_ms += 5;
    return 0;
}

int clock_gettime(int clock_id, struct timespec *ts)
{
    if (clock_id != CLOCK_MONOTONIC)
        abort();
    const int init = feedback && sends == 0 && !round_ready;
    if (init && timing("init_error")) {
        errno = EIO;
        return -1;
    }
    /* 发送后、首次读取前的前两次取时分别建立截止时间和计算剩余预算。 */
    if (sends > 0 && request_reads == 0) {
        ++request_clocks;
        if ((request_clocks == 1 && scenario("internal_clock")) ||
            (request_clocks == 2 && scenario("wait_clock"))) {
            errno = EIO;
            return -1;
        }
    }
    if (feedback && request_reads > 0)
        ++clocks_after_rx;
    /* 状态查询在初始化或唤醒后开始。位置和转速在上一条完成取时后开始。
       此时尚未发送新请求，故障目标是 sends + 1。 */
    if (feedback && fault_at == sends + 1 && fault && strcmp(fault, "start_error") == 0 &&
        (round_ready || (request.data[0] != 0x35 && clocks_after_rx == 2))) {
        errno = EIO;
        return -1;
    }
    if (clocks_after_rx == 1 && scenario("timestamp_error")) {
        errno = EIO;
        return -1;
    }
    /* 首轮转速回复后的第一次取时记录完成时刻，第二次才进入调度。 */
    if (feedback && sends == 3 && request_reads == 1 && clocks_after_rx == 2) {
        if (timing("round_error")) {
            errno = EIO;
            return -1;
        }
        if (timing("exact"))
            elapsed_ms = 1000;
        else if (timing("overrun"))
            elapsed_ms = 1200;
        else if (timing("multi_overrun"))
            elapsed_ms = 2400;
    }
    int now = CLOCK_ORIGIN_MS + elapsed_ms;
    /* 只篡改本次返回值，构造完成时间戳仍为正、RTT 为 -1 ms 的异常。 */
    if (clocks_after_rx == 1 && scenario("negative_rtt"))
        now -= 101;
    ts->tv_sec = now / 1000;
    ts->tv_nsec = (now % 1000) * 1000000L;
    /* 首轮每次等待多耗时 125 微秒。下一轮仍按整秒目标唤醒。 */
    if (timing("fractional") && elapsed_ms <= 300)
        ts->tv_nsec += (elapsed_ms / 100) * 125000L;
    /* 前四轮从状态回复起增加 1.4 微秒，保留到本轮结束。
       后两条命令的起止时刻一起平移，只有状态 RTT 增加。 */
    if (timing("stats_precision") && elapsed_ms < 4000 && elapsed_ms % 1000 >= 100)
        ts->tv_nsec += 1400L;
    if (init) {
        round_ready = 1;
        if (timing("startup_gap"))
            elapsed_ms = 1;
    }
    /* 状态完成时刻已经写入 ts，下一次位置查询尚未开始。 */
    if (timing("query_gap") && sends == 1 && clocks_after_rx == 1)
        elapsed_ms += 7;
    return 0;
}

int clock_nanosleep(int clock_id, int flags, const struct timespec *target,
                    struct timespec *remaining)
{
    static int interrupts;
    (void)remaining;
    if (clock_id != CLOCK_MONOTONIC || flags != TIMER_ABSTIME ||
        target->tv_nsec < 0 || target->tv_nsec >= 1000000000L ||
        target->tv_nsec % 1000000L != 0)
        return EINVAL;

    int goal = (int)target->tv_sec * 1000 + target->tv_nsec / 1000000L - CLOCK_ORIGIN_MS;
    fprintf(stderr, "timer: wait=%d\n", goal);
    /* 与 poll 不同，clock_nanosleep 直接返回错误码。 */
    if (timing("sleep_error"))
        return EINVAL;
    if (timing("interrupt") && interrupts < 2) {
        ++interrupts;
        elapsed_ms += 100;
        return EINTR;
    }
    if (goal > elapsed_ms)
        advance_to(goal);
    if (timing("late_wakeup") && goal == 1000)
        elapsed_ms += 17;
    round_ready = 1;
    return 0;
}

int poll(struct pollfd *fds, nfds_t count, int timeout)
{
    /* FD 必须发完两包再等应答。 */
    if (request.data[0] == 0xfd && sends != 2)
        abort();
    if (++polls > 20 || count != 1 || fds->fd != 42 || timeout <= 0)
        abort();

    if (scenario("late_reply")) {
        /* 队列非空时立即就绪，否则只推进到下一帧或本次等待结束。 */
        if (consumed == arrived) {
            int until = elapsed_ms + timeout;
            if (arrived < scheduled && replies[arrived].at_ms < until)
                until = replies[arrived].at_ms;
            advance_to(until);
        }
        fds->revents = consumed < arrived ? POLLIN : 0;
        return fds->revents != 0;
    }
    if (scenario("silent") || scenario("delayed_silent") || timeout < 100) {
        elapsed_ms += timeout;
        return 0;
    }
    elapsed_ms += 100;
    if (scenario("poll_failure")) {
        errno = EIO;
        return -1;
    }
    if (scenario("early_zero") && polls == 1)
        return 0;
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
    clocks_after_rx = 0;
    if (scenario("late_reply")) {
        if (consumed >= arrived)
            abort();
        fprintf(stderr, "late: read=%s at=%d\n", replies[consumed].source, elapsed_ms);
        *frame = replies[consumed++].frame;
        return 0;
    }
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
    case 0xf3:
    case 0xfd:
    case 0xfe:
        *frame = (struct can_frame){.can_dlc = 3, .data = {request.data[0], 0x02, 0x6b}};
        if (scenario("reject_e2"))
            frame->data[1] = 0xe2;
        if (scenario("reject_ee"))
            frame->data[1] = 0xee;
        if (scenario("unexpected_code"))
            frame->data[1] = 0x9f;
        break;
    default: return -1;
    }
    frame->can_id = request.can_id;
    if (request.data[0] == 0xfd)
        frame->can_id &= ~0xffU;  /* 模拟整条指令在包号 0 上应答。 */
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
