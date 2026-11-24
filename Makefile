CC := gcc
CFLAGS := -std=c11 -Wall -Wextra -Wpedantic -g -O0 -Isrc
TARGET := build/netrelay

SOURCES := \
	src/common/log.c \
	src/common/net_utils.c \
	src/core/event_loop.c \
	src/core/listener.c \
	src/proxy/main.c

OBJECTS := $(SOURCES:.c=.o)

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJECTS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(OBJECTS) -o $(TARGET)
	@cp $(TARGET) build/xlb

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf build $(OBJECTS)
