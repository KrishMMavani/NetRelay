# NetRelay — Learning & Implementation Progress

> **How to resume on another PC:** Run `git pull`, open this repo in Antigravity, and ask:
> *"Read `docs/PROGRESS.md` and let's continue from the current task."*

---

## 1. Current Repository State

- **Active Branch:** `main` (commit `38591da`: `feat(core): implement event_loop and verify with stdin`)
- **Existing Files (compiles cleanly with 0 warnings under ASan + UBSan):**
  - `Makefile` — Builds `src/proxy/main.o` and `src/core/event_loop.o` into `build/main`
  - `src/core/event_loop.h` — Defines `MAX_EVENTS` (1024), `event_loop_t` (fixed `events[MAX_EVENTS]` array), `event_cb_fn`, `struct event_handler`, and the 7 `event_loop_*` functions
  - `src/core/event_loop.c` — Implements `create`, `destroy`, `add`, `mod`, `del`, `run`, and `stop` using Linux Level-Triggered `epoll`
  - `src/proxy/main.c` — Verifies `event_loop` live using `STDIN_FILENO` (`fd 0`) with `on_stdin_ready()` reading input and stopping on `"quit"` or EOF (`Ctrl+D`)
  - `docs/01-requirements.md`, `docs/02-high-level-design.md`, `docs/03-module-breakdown.md`
- **Tiny Optional Cleanups (can tidy anytime):**
  - In `Makefile`: add `@mkdir -p build` before linking so fresh clones don't fail if `build/` doesn't exist yet.
  - In `src/proxy/main.c`: call `event_loop_destroy(loop)` before returning on `event_loop_add`/`event_loop_run` failure, and return `1` (instead of `-1`) from `main()` on error.

---

## 2. Roadmap Checkpoints

- [x] **Step 0:** Clean repository baseline, strict `Makefile` with ASan/UBSan, minimal `main.c`
- [ ] **Milestone 1:** Core I/O Engine (`event_loop`) & Listener (`listener`) — **IN PROGRESS**
  - [x] Step 1.1: Design `src/core/event_loop.h` (struct + `event_handler_t` + 7 signatures)
  - [x] Step 1.2: Implement `src/core/event_loop.c` and verify live with `STDIN_FILENO` (`fd 0`)
  - [ ] Step 1.3: Theory & paper design for `src/core/listener.{h,c}` (non-blocking `socket`, `SO_REUSEADDR`, `bind`, `listen`, `accept4` drain loop) — **NEXT**
  - [ ] Step 1.4: Implement `src/core/listener.{h,c}`, wire with `event_loop` in `src/proxy/main.c`, and test concurrent TCP clients (`nc` / `curl`)
- [ ] **Milestone 2:** Connection Manager (`src/core/connection.{h,c}`)
- [ ] **Milestone 3:** Non-Blocking L4 TCP Proxy (non-blocking `connect`, buffers, backpressure, half-close)
- [ ] **Milestone 4:** Backend Manager, Round-Robin Load Balancer & Active TCP Health Checks
- [ ] **Milestone 5:** HTTP/1.1 Parser & L7 HTTP Reverse Proxy (with keep-alive)
- [ ] **Milestone 6:** Observability, Testing & Edge-Triggered (`EPOLLET`) Exploration

---

## 3. Concepts Mastered So Far

- **Build & Sanitizer Basics:** Two-step `.c -> .o -> build/main`, `%.o: %.c` with `$<` and `$@`, `-Isrc` include resolution, LeakSanitizer/ASan catching unfreed heap allocations.
- **C Fundamentals:**
  - `void` vs `void *` (implicit conversion of object pointers to/from `void *` in `ev.data.ptr`).
  - Heap allocation (`calloc`) vs uninitialized pointers; returning `NULL` (not `1`) on allocation failure; avoiding dangling pointers after `free()`.
  - Passing structs by pointer (`event_loop_t *`), include guards (`#ifndef ... #define ... #endif`), avoiding global definitions in `.h` files, zero-based array indexing (`0 .. n-1`).
- **Linux `epoll` Mechanics (Level-Triggered):**
  - One `epoll_fd` created once via `epoll_create1(EPOLL_CLOEXEC)` (not `FD_CLOEXEC`).
  - `epoll_ctl(ADD/MOD/DEL)` + `struct epoll_event ev = {0}`.
  - `epoll_wait()` inside `while (loop->running)` handling `EINTR`.
  - Observed live: in Level-Triggered mode, if an `EPOLLIN` handler does **not** `read()` from the FD, `epoll_wait()` fires continuously on every iteration until the kernel buffer is drained.
  - Decoupling via `event_handler_t` (`fd`, `cb`, `data`) so `event_loop` stays protocol-agnostic.

---

## 4. Exact Current Task (Resume Here!)

**Milestone 1 — Step 1.3: Theory & Paper Design of `listener` (`src/core/listener.h`)**

1. **First (Theory & `man` pages):** Explain the fundamentals of TCP server sockets before coding:
   - `man 2 socket` (`AF_INET`, `SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC`)
   - `man 7 socket` (`SO_REUSEADDR` and TCP `TIME_WAIT`)
   - `man 2 bind` & `man 7 ip` (`struct sockaddr_in`, `htons()`, `htonl(INADDR_ANY)`, `inet_pton()`)
   - `man 2 listen` (SYN queue vs accept queue / `backlog`)
   - `man 2 accept4` (why the listening socket must be non-blocking, and draining with a `while` loop until `EAGAIN`/`EWOULDBLOCK` + handling `EINTR` / `ECONNABORTED`)
2. **Then (User designs `listener.h` on paper):**
   Using the **Wishful Thinking + Empty Struct** method, let the user propose:
   - `proxy_mode_t` (`L4_TCP` / `L7_HTTP`)
   - `listener_t` fields (including embedding `event_handler_t` and `on_accept` callback)
   - `listener_create`, `listener_start`, `listener_destroy` signatures.
