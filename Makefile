CPPFLAGS += -Iinclude
CFLAGS ?= -O2 -Wall

BUILD_DIR := build
CAN_SRC := src/can.c
CAN_HDR := include/can.h

.PHONY: all clean
all: $(BUILD_DIR)/test_can_send $(BUILD_DIR)/test_can_recv

$(BUILD_DIR)/test_can_send: tests/test_can_send.c $(CAN_SRC) $(CAN_HDR) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(CAN_SRC) $(LDLIBS)

$(BUILD_DIR)/test_can_recv: tests/test_can_recv.c $(CAN_SRC) $(CAN_HDR) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(CAN_SRC) $(LDLIBS)

$(BUILD_DIR):
	mkdir -p $@

clean:
	rm -rf -- $(BUILD_DIR)
