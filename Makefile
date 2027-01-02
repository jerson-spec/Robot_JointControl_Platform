# ---- 交叉编译工具链 ----
TOOLCHAIN_DIR ?= /home/alientek/rk3588/toolchain-6.12
CROSS_COMPILE := $(TOOLCHAIN_DIR)/bin/aarch64-buildroot-linux-gnu-
CC := $(CROSS_COMPILE)gcc

# 如果工具链被移动过位置，sysroot 路径可能失效，需要显式指定
SYSROOT := $(TOOLCHAIN_DIR)/aarch64-buildroot-linux-gnu/sysroot

CFLAGS ?= -O2 -Wall
CFLAGS += --sysroot=$(SYSROOT)
CPPFLAGS += -Iinclude

BUILD_DIR := build

CAN_SRC := src/can.c
CAN_HDR := include/can.h

PRINT_SRC := src/can_print.c
PRINT_HDR := include/can_print.h
EXCHANGE_SRC := $(PRINT_SRC) src/motor_log.c src/motor_exchange.c
EXCHANGE_HDR := $(PRINT_HDR) include/motor_log.h include/motor_exchange.h include/motor_protocol.h
QUERY_SRC := $(EXCHANGE_SRC) src/motor_query.c src/motor_protocol.c tests/board/motor_query_cli.c
QUERY_HDR := $(EXCHANGE_HDR) include/motor_query.h tests/board/motor_query_cli.h
SINGLE_QUERIES := test_motor_status test_motor_position test_motor_speed
QUERIES := $(SINGLE_QUERIES) test_motor_feedback
QUERY_BINS := $(addprefix $(BUILD_DIR)/,$(QUERIES))

.PHONY: all clean check
all: $(BUILD_DIR)/test_can_send $(BUILD_DIR)/test_can_recv $(QUERY_BINS)

$(BUILD_DIR)/test_can_send: tests/board/test_can_send.c $(CAN_SRC) $(CAN_HDR) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(CAN_SRC) $(LDLIBS)

$(BUILD_DIR)/test_can_recv: tests/board/test_can_recv.c $(CAN_SRC) $(CAN_HDR) $(PRINT_SRC) $(PRINT_HDR) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(filter %.c,$^) $(LDLIBS)

$(QUERY_BINS): $(BUILD_DIR)/%: tests/board/%.c $(CAN_SRC) $(CAN_HDR) $(QUERY_SRC) $(QUERY_HDR) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(filter %.c,$^) $(LDLIBS)

# Ubuntu 本机回归测试，替换 CAN 收发、poll 和时钟，不使用板端工具链。
HOSTCC ?= cc
HOST_DIR := $(BUILD_DIR)/host
HOST_QUERIES := $(addprefix $(HOST_DIR)/,$(QUERIES))
HOST_PROBES := $(addprefix $(HOST_DIR)/,test_query_results test_late_reply)
HOST_PARSERS := $(addprefix $(HOST_DIR)/,test_motor_position_parse test_motor_speed_parse)
FIXTURE := tests/offline/query_fixture.c

check: $(HOST_PARSERS) $(HOST_QUERIES) $(HOST_PROBES) $(HOST_DIR)/test_motor_control
	$(HOST_DIR)/test_motor_position_parse
	$(HOST_DIR)/test_motor_speed_parse
	python3 tests/scripts/check_queries.py $(addprefix $(HOST_DIR)/,$(SINGLE_QUERIES))
	python3 tests/scripts/check_query_results.py $(HOST_DIR)/test_query_results
	python3 tests/scripts/check_feedback.py $(HOST_DIR)/test_motor_feedback
	python3 tests/scripts/check_late_reply.py $(HOST_DIR)/test_late_reply
	python3 tests/scripts/check_control.py $(HOST_DIR)/test_motor_control

$(HOST_PARSERS): $(HOST_DIR)/%: tests/offline/%.c src/motor_protocol.c include/motor_protocol.h src/motor_log.c include/motor_log.h | $(HOST_DIR)
	$(HOSTCC) -Iinclude -Wall -Wextra -Wshadow -g -o $@ $(filter %.c,$^)

FIXTURE_FLAGS := -Iinclude -Wall -Wextra -Wshadow -g -Dpoll=query_test_poll \
                 -Dclock_gettime=query_test_clock -Dclock_nanosleep=query_test_sleep

$(HOST_DIR)/test_motor_control: tests/offline/test_motor_control.c src/motor_control.c include/motor_control.h \
        $(FIXTURE) $(CAN_HDR) $(EXCHANGE_SRC) $(EXCHANGE_HDR) | $(HOST_DIR)
	$(HOSTCC) $(FIXTURE_FLAGS) -o $@ $(filter %.c,$^)

HOST_QUERY_DEPS := $(FIXTURE) $(CAN_HDR) $(QUERY_SRC) $(QUERY_HDR)

$(HOST_QUERIES): $(HOST_DIR)/%: tests/board/%.c $(HOST_QUERY_DEPS) | $(HOST_DIR)
	$(HOSTCC) $(FIXTURE_FLAGS) -o $@ $< $(FIXTURE) $(QUERY_SRC)

$(HOST_PROBES): $(HOST_DIR)/%: tests/offline/%.c $(HOST_QUERY_DEPS) | $(HOST_DIR)
	$(HOSTCC) $(FIXTURE_FLAGS) -o $@ $< $(FIXTURE) $(QUERY_SRC)

# 测试入口已包含采集源码，仅跟踪其变更，避免重复编译 main。
$(HOST_DIR)/test_query_results: tests/board/test_motor_feedback.c

$(HOST_DIR):
	mkdir -p $@

$(BUILD_DIR):
	mkdir -p $@

clean:
	rm -rf -- $(BUILD_DIR)
