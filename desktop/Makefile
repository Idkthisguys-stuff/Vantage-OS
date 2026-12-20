CROSS ?= aarch64-linux-gnu-
CC := $(CROSS)gcc
AS := $(CROSS)as
LD := $(CROSS)ld
OBJDUMP := $(CROSS)objdump

TARGET := desktop.elf
BUILD := build

SRCS_S := asm/startup.s
SRCS_C := syscall/syscall.c main.c
LDSCRIPT := linker.ld

OBJS_S := $(patsubst %.s,$(BUILD)/%.o,$(SRCS_S))
OBJS_C := $(patsubst %.c,$(BUILD)/%.o,$(SRCS_C))
OBJS := $(OBJS_S) $(OBJS_C)

AFLAGS := -mcpu=cortex-a72
CFLAGS := -mcpu=cortex-a72 -ffreestanding -nostdlib -fno-stack-protector -fno-builtin -fno-pie -Wall -Wextra -O2
LDFLAGS := -T $(LDSCRIPT) -no-pie

.PHONY: all clean dump

all: $(BUILD)/$(TARGET)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: %.s | $(BUILD)
	mkdir -p $(@D)
	$(AS) $(AFLAGS) $< -o $@

$(BUILD)/%.o: %.c | $(BUILD)
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/$(TARGET): $(OBJS) $(LDSCRIPT) | $(BUILD)
	$(LD) $(LDFLAGS) $(OBJS) -o $@

dump: $(BUILD)/$(TARGET)
	$(OBJDUMP) -d -h $<

clean:
	rm -rf $(BUILD)