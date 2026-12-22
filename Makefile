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

.PHONY: all clean
all: $(BUILD_DIR)/test_can_send $(BUILD_DIR)/test_can_recv $(BUILD_DIR)/test_motor_status

$(BUILD_DIR)/test_can_send: tests/test_can_send.c $(CAN_SRC) $(CAN_HDR) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(CAN_SRC) $(LDLIBS)

$(BUILD_DIR)/test_can_recv: tests/test_can_recv.c $(CAN_SRC) $(CAN_HDR) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(CAN_SRC) $(LDLIBS)
	
$(BUILD_DIR)/test_motor_status: tests/test_motor_status.c $(CAN_SRC) $(CAN_HDR) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(CAN_SRC) $(LDLIBS)
	
$(BUILD_DIR):
	mkdir -p $@

clean:
	rm -rf -- $(BUILD_DIR)
