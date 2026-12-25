#include <stdio.h>

#include "motor_protocol.h"

/*
* like: 0x3A, 0x03, 0x6B -> 0x03 字节八位分别对应七个状态标志，加一个保留位
*/
int parse_motor_status(const uint8_t *data, size_t len, motor_status_t *motor)
{
    if (!data || !motor)
        return -1;
    if (len != 3) {
        fprintf(stderr, "rx frame nums(%zu) error\n", len);
        return -1;
    }
    if (data[0] != MOTOR_STATUS) {
        fprintf(stderr, "rx frame data0(%x) error\n", data[0]);
        return -1;
    }
    if (data[2] != MOTOR_CHECK_BYTE) {
        fprintf(stderr, "rx frame data2(%x) error\n", data[2]);
        return -1;
    }

    uint8_t status = data[1];
    motor->enabled         = (status & 0x01) != 0;
    motor->reached         = (status & 0x02) != 0;
    motor->stalled         = (status & 0x04) != 0;
    motor->stall_protected = (status & 0x08) != 0;
    return 0;
}

/*
* like: 0x36, 0x01, 0x00, 0x00, 0x01, 0x23, 0x6B -> -29.1°
*/
int parse_motor_position(const uint8_t *data, size_t len, double *angle)
{
    if (!data || !angle) {
        fprintf(stderr, "null pointer!\n");
        return -1;
    }
    if (len != 7) {
        fprintf(stderr, "len(%zu) error!, expected: 7\n", len);
        return -1;
    }
    if (data[0] != MOTOR_POSITION || data[6] != MOTOR_CHECK_BYTE) {
        fprintf(stderr, "function(0x%x) or check(0x%x) byte error!\n", data[0], data[6]);
        return -1;
    }
    if (data[1] != 0x00 && data[1] != 0x01) {
        fprintf(stderr, "sign byte(0x%x) error!\n", data[1]);
        return -1;
    }

    /* X 固件的幅值单位为 0.1°，符号由 data[1] 单独给出。 */
    uint32_t value = ((uint32_t)data[2] << 24) |
                     ((uint32_t)data[3] << 16) |
                     ((uint32_t)data[4] << 8)  |
                      (uint32_t)data[5];
    *angle = (data[1] == 0x01) ? -(double)value / 10.0 : (double)value / 10.0;
    return 0;
}

/*
* like: 0x35, 0x01, 0x01, 0x23, 0x6B -> -29.1 rpm
* range: 0x0000～0x1388
*/
int parse_motor_speed(const uint8_t *data, size_t len, double *rpm)
{
	if (!data || !rpm)
        return -1;
	if (len != 5) {
        fprintf(stderr, "rx frame nums(%zu) error\n", len);
        return -1;
    }
	 if (data[0] != MOTOR_SPEED || data[4] != MOTOR_CHECK_BYTE) {
        fprintf(stderr, "function(0x%x) or check(0x%x) byte error!\n", data[0], data[4]);
        return -1;
    }
    if (data[1] != 0x00 && data[1] != 0x01) {
        fprintf(stderr, "sign byte(0x%x) error!\n", data[1]);
        return -1;
    }

    uint16_t value = ((uint16_t)data[2] << 8) |
                     ((uint16_t)data[3]);
	if(value > 0x1388){
		fprintf(stderr,"value(0x%x) parsed error!, expected: 0x0000~0x1388\n",value);
		return -1;
	}
    *rpm = (data[1] == 0x01) ? -(double)value / 10.0 : (double)value / 10.0;
    return 0;
}

