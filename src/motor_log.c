#include "motor_log.h"

static bool debug_enabled;

void motor_set_debug(bool enabled)
{
    debug_enabled = enabled;
}

bool motor_debug_enabled(void)
{
    return debug_enabled;
}
