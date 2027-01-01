CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -g -O0 -Isrc -fsanitize=address,undefined

TARGET = build/main
OBJ = src/proxy/main.o src/core/event_loop.o src/core/listener.o src/core/connection.o src/common/buffer.o src/proxy/l4_handler.o src/lb/backend_manager.o src/lb/load_balancer.o src/lb/health_check.o src/http/http_parser.o src/proxy/l7_handler.o

all: $(TARGET)

$(TARGET): $(OBJ)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@ 

.PHONY: clean all
clean:
	rm -f $(OBJ) $(TARGET)