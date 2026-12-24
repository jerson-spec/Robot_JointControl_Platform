#include <stdio.h>
#include <stddef.h>
#include <stdint.h>

#include "motor_protocol.h"

/*
* offline test:
*	Compile and Test on Vm;
*/
int main(void)
{
    uint8_t frame[] = {
        0x36, 0x01, 0x00, 0x00,
        0x01, 0x23, 0x6B
    };

    double angle = 0.0;

    int ret = parse_motor_position(
        frame, sizeof(frame), &angle
    );

    printf("ret   = %d\n", ret);
    printf("angle = %.1f°\n", angle);

    if (ret != 0 || angle != -29.1) {
        fprintf(stderr, "Expected -29.1 degrees from the position sample\n");
        return 1;
    }
    return 0;
}
