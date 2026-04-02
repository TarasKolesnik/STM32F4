# Build firmware for QEMU: olimex-stm32-h405 (STM32F405 SoC)
PREFIX  ?= arm-none-eabi-
CC       = $(PREFIX)gcc
OBJCOPY  = $(PREFIX)objcopy

CPU     := cortex-m4
CFLAGS  := -std=c11 -mcpu=$(CPU) -mthumb -ffreestanding -fdata-sections -ffunction-sections -O2 -g -Wall -Wextra
LDFLAGS := -nostdlib -T stm32f405.ld -Wl,--gc-sections

OBJS := startup.o main.o

.PHONY: all clean run run-tcp

all: firmware.elf firmware.bin

firmware.elf: $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $^

firmware.bin: firmware.elf
	$(OBJCOPY) -O binary $< $@

%.o: %.S
	$(CC) $(CFLAGS) -c -o $@ $<

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJS) firmware.elf firmware.bin

# Interactive: serial0 on stdio (use a real terminal; piped stdin may not reach UART on some hosts).
run: firmware.elf
	qemu-system-arm -M olimex-stm32-h405 -kernel firmware.elf -display none -monitor none -serial stdio

# Scriptable: connect with `nc 127.0.0.1 5555` and type commands (end line with Enter).
run-tcp: firmware.elf
	qemu-system-arm -M olimex-stm32-h405 -kernel firmware.elf -display none -monitor none -serial tcp:127.0.0.1:5555,server,nowait
