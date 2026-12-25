#include "can_print.h"

void can_print_frame(FILE *out, const struct can_frame *frame)
{
    const canid_t mask = (frame->can_id & CAN_EFF_FLAG) ? CAN_EFF_MASK : CAN_SFF_MASK;
    char buf[80];
    int n = snprintf(buf, sizeof(buf), "%08x  ", frame->can_id & mask);
    if (frame->can_id & CAN_RTR_FLAG) {
        snprintf(buf + n, sizeof(buf) - n, "remote frame");
    } else if (frame->can_id & CAN_ERR_FLAG) {
        snprintf(buf + n, sizeof(buf) - n, "error frame");
    } else {
        n += snprintf(buf + n, sizeof(buf) - n, "[%03d]  ", frame->can_dlc);
        for (size_t i = 0; i < frame->can_dlc && i < sizeof(frame->data); ++i)
            n += snprintf(buf + n, sizeof(buf) - n, "%02x ", frame->data[i]);
    }
    fprintf(out, "%s\n", buf);
}
