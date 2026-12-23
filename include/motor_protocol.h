#ifndef MOTOR_PROTOCOL_H
#define MOTOR_PROTOCOL_H

#include <stdint.h>
#include <stddef.h>

int parse_motor_position(const uint8_t *data, size_t len, double *angle);

#endif