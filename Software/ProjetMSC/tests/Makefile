CC      := gcc
CFLAGS  := -std=c11 -Wall -Wextra -Werror -O2 -I../App
LDFLAGS := -lm

DRIVER_SRCS := test_drivers.c \
               ../App/drivers/tmc2209.c \
               ../App/drivers/bno055.c \
               ../App/drivers/mcp23008.c \
               ../App/drivers/gnss_nmea.c

MOTION_SRCS := test_motion.c \
               ../App/motion/kinematics.c \
               ../App/motion/motion_pid.c \
               ../App/motion/motion_axis.c

CLI_SRCS    := test_cli.c \
               ../App/cli/cli_line_editor.c

.PHONY: test check clean

test: test_drivers test_motion test_cli
	./test_drivers
	./test_motion
	./test_cli

check:
	bash ../scripts/check_firmware.sh

test_drivers: $(DRIVER_SRCS)
	$(CC) $(CFLAGS) -o $@ $(DRIVER_SRCS) $(LDFLAGS)

test_motion: $(MOTION_SRCS)
	$(CC) $(CFLAGS) -o $@ $(MOTION_SRCS) $(LDFLAGS)

test_cli: $(CLI_SRCS)
	$(CC) $(CFLAGS) -o $@ $(CLI_SRCS)

clean:
	rm -f test_drivers test_motion test_cli
