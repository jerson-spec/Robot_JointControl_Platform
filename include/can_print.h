#ifndef CAN_PRINT_H
#define CAN_PRINT_H

#include <stdio.h>
#include "can.h"

void can_print_frame(FILE *out, const struct can_frame *frame);

#endif
