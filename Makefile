CC := gcc
CFLAGS := -std=c11 -Wall -Wextra -Wpedantic -g -O0
TARGET := build/xlb
SOURCES := src/proxy/main.c

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SOURCES)
	mkdir -p build
	$(CC) $(CFLAGS) $(SOURCES) -o $(TARGET)

clean:
	rm -rf build
