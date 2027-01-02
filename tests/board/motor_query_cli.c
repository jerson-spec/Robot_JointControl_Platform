#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "motor_log.h"
#include "motor_query_cli.h"

static int parse_ul(const char *s, int base, unsigned long max, unsigned long *out)
{
    if (!s || !*s || isspace((unsigned char)*s) || *s == '-' || *s == '+')
        return -1;

    char *end;
    errno = 0;
    unsigned long value = strtoul(s, &end, base);
    if (errno == ERANGE || end == s || *end || value > max)
        return -1;
    *out = value;
    return 0;
}

int parse_motor_query_args(int argc, char **argv, canid_t *id)
{
    bool debug = argc == 4 && strcmp(argv[3], "--debug") == 0;
    if (argc != 3 && !debug) {
        fprintf(stderr, "Usage: %s <id> <0/1> [--debug]\n", argv[0]);
        return -1;
    }

    unsigned long extended, value;
    if (parse_ul(argv[2], 10, 1, &extended) < 0) {
        fprintf(stderr, "invalid frame type: %s (expect 0=std, 1=ext)\n", argv[2]);
        return -1;
    }
    unsigned long max_id = extended ? CAN_EFF_MASK : CAN_SFF_MASK;
    if (parse_ul(argv[1], 16, max_id, &value) < 0) {
        fprintf(stderr, "invalid CAN id: %s (std 0x000~0x7FF, ext 0x00000000~0x1FFFFFFF)\n",
                argv[1]);
        return -1;
    }

    *id = (canid_t)value;
    if (extended)
        *id |= CAN_EFF_FLAG;

    motor_set_debug(debug);
    return 0;
}

int run_motor_query(int argc, char **argv, uint8_t command,
                    motor_reply_fn parse_reply, void *result)
{
    canid_t id;
    if (parse_motor_query_args(argc, argv, &id) < 0)
        return -1;

    can_t can;
    can_init(&can);
    int ret = can_open(&can);
    if (ret == 0)
        ret = motor_query(&can, id, command, parse_reply, result);
    can_close(&can);
    return ret;
}
