#ifndef MOTOR_LOG_H
#define MOTOR_LOG_H

#include <stdbool.h>
#include <stdio.h>

/* 单进程启动时设置一次，默认关闭。 */
void motor_set_debug(bool enabled);
bool motor_debug_enabled(void);

#define MOTOR_DEBUG(...) do { \
    if (motor_debug_enabled()) \
        fprintf(stderr, __VA_ARGS__); \
} while (0)

#endif
