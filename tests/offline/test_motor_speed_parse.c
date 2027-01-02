#include <stdio.h>

#include "motor_protocol.h"

/* 离线构造 X 固件的转速回复，直接测试解析函数，无需连接电机。 */
int main(void)
{
    uint8_t frame[] = {0x35, 0, 0, 0, 0x6b};

    /* 每单位为 0.1 rpm。正负两种符号各测 0～5000，含零速的两种编码。 */
    for (int sign = 0; sign <= 1; ++sign) {
        frame[1] = (uint8_t)sign;
        for (int raw = 0; raw <= 5000; ++raw) {
            frame[2] = (uint8_t)(raw >> 8);
            frame[3] = (uint8_t)raw;

            /* 用超出合法范围的初值，捕获解析器返回成功却忘记写入结果的情况。 */
            double rpm = 999.0;
            double expected = (sign ? -raw : raw) / 10.0;
            if (parse_motor_speed(frame, sizeof(frame), &rpm) != 0 || rpm != expected) {
                fprintf(stderr, "sign=%d raw=%d expected=%.1f got=%.1f\n",
                        sign, raw, expected, rpm);
                return 1;
            }
        }
    }

    const uint8_t invalid[][5] = {
        {0x35, 0, 0x13, 0x89, 0x6b},  /* 比上限 0x1388 多 1，即 500.1 rpm */
        {0x35, 1, 0xff, 0xff, 0x6b},  /* 负号下的幅值同样受上限约束 */
        {0x35, 2, 0, 0, 0x6b},        /* 符号只允许 0 或 1 */
        {0x36, 0, 0, 0, 0x6b},        /* 误用位置查询功能码 */
        {0x35, 0, 0, 0, 0x00}         /* 校验字节应为 0x6B */
    };

    /* 用 12.5 rpm 模拟上一次有效读数。解析失败时应返回 -1 并保留原值。 */
    double rpm = 12.5;
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        if (parse_motor_speed(invalid[i], sizeof(invalid[i]), &rpm) != -1 || rpm != 12.5) {
            fprintf(stderr, "Invalid speed sample %zu was accepted or changed the result\n", i);
            return 1;
        }
    }

    /* 分别检查输入指针为空、输出指针为空和有效数据长度为零。 */
    if (parse_motor_speed(NULL, sizeof(frame), &rpm) != -1 ||
        parse_motor_speed(frame, sizeof(frame), NULL) != -1 ||
        parse_motor_speed(frame, 0, &rpm) != -1 || rpm != 12.5) {
        fprintf(stderr, "Invalid speed arguments were accepted or changed the result\n");
        return 1;
    }
    puts("Speed parser: 10002 valid samples and 8 invalid inputs OK");
    return 0;
}
