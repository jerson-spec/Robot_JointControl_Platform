/* 仅供本机回归。在独立测试程序里访问静态的 motor_query_timed()，
   保持采集程序的接口、退出码和板端构建不变。 */
#define main feedback_cli_main
#include "../board/test_motor_feedback.c"
#undef main

int main(int argc, char **argv)
{
    if (argc != 2)
        return 2;

    double rpm = 999.0;  /* 失败时检查解析器没有写入伪造的读数。 */
    int rc;
    if (strcmp(argv[1], "cli") == 0) {
        char *args[] = {"test_motor_speed", "100", "1", NULL};
        rc = run_motor_query(3, args, MOTOR_SPEED, speed_reply, &rpm);
    } else {
        can_t device;
        can_init(&device);
        if (can_open(&device) != 0)
            return 2;
        const canid_t id = CAN_EFF_FLAG | 0x100;
        if (strcmp(argv[1], "query") == 0) {
            rc = motor_query(&device, id, MOTOR_SPEED, speed_reply, &rpm);
        } else if (strcmp(argv[1], "invalid") == 0) {
            rc = motor_query(&device, id, MOTOR_SPEED, NULL, &rpm);
        } else if (strcmp(argv[1], "timed") == 0) {
            struct timespec t0;
            double elapsed, rtt;
            if (clock_gettime(CLOCK_MONOTONIC, &t0) != 0)
                return 2;
            rc = motor_query_timed(&device, id, MOTOR_SPEED, speed_reply,
                                   &rpm, t0, &elapsed, &rtt, 0);
        } else {
            return 2;
        }
        can_close(&device);
    }
    /* 进程退出状态只表示测试入口是否正常运行。 */
    printf("%d %.1f\n", rc, rpm);
    return 0;
}
