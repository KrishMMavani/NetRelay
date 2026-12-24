# NetRelay — Learning & Implementation Progress

> **How to resume on another PC:** Run `git pull`, open this repo in Antigravity, and ask:
> *"Read `docs/PROGRESS.md` and let's continue from the current task."*

---

## 1. Current Repository State

- **Active Branch:** `main` (commit `d53b860`: `feat(lb): add timerfd-based active TCP health checker`; note: push `d53b860` to `origin/main` before switching PCs)
- **Existing Files (compiles cleanly with 0 warnings under ASan + UBSan):**
  - `Makefile` — Builds `main.o`, `event_loop.o`, `listener.o`, `connection.o`, `buffer.o`, `l4_handler.o`, `backend_manager.o`, `load_balancer.o`, `health_check.o` into `build/main`
  - `src/common/buffer.{h,c}` — 16 KB zero-copy circular ring buffer (`head`, `tail`, `len`, `*_contig` helpers, overflow/underflow clamping)
  - `src/core/event_loop.{h,c}` — Single Level-Triggered `epoll` engine with `event_handler_t` dispatch and `event_loop_set_post_cb()` post-batch cleanup hook
  - `src/core/listener.{h,c}` — Non-blocking IPv4 listener (`SO_REUSEADDR`, `accept4` drain loop)
  - `src/core/connection.{h,c}` — Common `connection_t`, intrusive DLL (`active_head`), deferred-free list (`closing_head`), `conn_protocol_ops_t` vtable, `conn_attach_backend`, safe close & destroy
  - `src/proxy/l4_handler.{h,c}` — Async backend `connect()` (`EINPROGRESS` + `SO_ERROR`), `c2b`/`b2c` ring buffers, bidirectional `recv`/`send` relay, dynamic `EPOLLIN`/`EPOLLOUT` backpressure, and true TCP half-close (`shutdown(SHUT_WR)`)
  - `src/lb/backend_manager.{h,c}` — Fixed `MAX_BACKENDS` pool (`backend_t`, `backend_pool_t`, `backend_set_health`)
  - `src/lb/load_balancer.{h,c}` — Round-Robin selector skipping `BACKEND_UNHEALTHY` backends
  - `src/lb/health_check.{h,c}` — Active TCP health checker using `timerfd` + async `connect()` (`EINPROGRESS` + `EPOLLOUT` + `SO_ERROR`) inside the shared `event_loop`
  - `src/proxy/main.c` — Boots `g_loop`, `mgr`, `pool` (`127.0.0.1:8081`, `127.0.0.1:8082`), `hc` (2s interval), `lb`, `listener` (`127.0.0.1:8080`), routes L4 connections via `lb_select_backend`, handles `SIGINT`/`SIGTERM`/`SIGPIPE`
  - `docs/01-requirements.md`, `docs/02-high-level-design.md`, `docs/03-module-breakdown.md`
- **Tiny Optional Cleanups:**
  - In `Makefile`: add `@mkdir -p build` before linking for fresh clones.
  - In `src/proxy/main.c`: check return values of `backend_pool_create`, `health_checker_create`, `health_checker_start`, and `lb_create`.
  - In `src/proxy/l4_handler.{h,c}`: tidy indentation in `l4_update_events` / `l4_on_backend`, fix `"connnect"`/`"connnected"` typos, and optionally rename `l4_handle_ops` $\rightarrow$ `l4_handler_ops`.

---

## 2. Roadmap Checkpoints

- [x] **Step 0:** Clean repository baseline, strict `Makefile` with ASan/UBSan, minimal `main.c`
- [x] **Milestone 1:** Core I/O Engine (`event_loop`) & Listener (`listener`)
- [x] **Milestone 2:** Connection Manager (`src/core/connection.{h,c}`)
- [x] **Milestone 3:** Non-Blocking L4 TCP Proxy — **COMPLETE!**
  - [x] Step 3.1: Circular ring buffer (`src/common/buffer.{h,c}`)
  - [x] Step 3.2: Async backend `connect()` (`EINPROGRESS` + `getsockopt(SO_ERROR)`)
  - [x] Step 3.3: Bidirectional `recv`/`send` relay & dynamic `EPOLLIN`/`EPOLLOUT` backpressure
  - [x] Step 3.4A: TCP Half-Close (`shutdown(SHUT_WR)`) verified live (`b'AFTER_FIN:HELLO\n'`)
  - [x] Step 3.4B: Same-batch `epoll` deferred cleanup (`event_loop_set_post_cb` + `closing_head`)
- [x] **Milestone 4:** Backend Manager, Round-Robin Load Balancer & Active TCP Health Checks — **COMPLETE!**
  - [x] Step 4.1: Backend Manager (`backend_t`, `backend_pool_t` inventory & eligibility state)
  - [x] Step 4.2: Round-Robin Load Balancer (select healthy backend per L4 connection)
  - [x] Step 4.3: Active TCP Health Checks (Linux `timerfd` inside the shared `event_loop`)
- [ ] **Milestone 5:** HTTP/1.1 Parser & L7 HTTP Reverse Proxy (with keep-alive) — **NEXT**
  - [ ] Step 5.1: Streaming HTTP/1.1 Parser (`src/http/http_parser.{h,c}`)
  - [ ] Step 5.2: Basic L7 HTTP Reverse Proxy (`src/proxy/l7_handler.{h,c}`)
  - [ ] Step 5.3: Sequential HTTP/1.1 Keep-Alive & Per-Request Load Balancing
- [ ] **Milestone 6:** Observability, Automated Tests & Edge-Triggered (`EPOLLET`) Exploration

---

## 3. Concepts Mastered So Far

- **C Systems & Safety:** Separate compilation, `-Isrc`, `-Wall -Wextra -Wpedantic`, ASan/UBSan, single ownership / commit-point (`conn->proto_ctx = ctx`), `sizeof(*ctx)` vs `sizeof(ctx)`, `perror` vs `strerror(err)`, deferred free via `closing_head` to prevent same-batch use-after-free.
- **Data Structures:** DAG layering with callbacks (`event_handler_t`, `listener_accept_cb`, `conn_protocol_ops_t`), intrusive DLL (`prev`/`next` in `connection_t`), zero-copy circular ring buffer (`head`, `tail`, `len`, `*_contig`).
- **Linux Networking (Level-Triggered `epoll`):** `socket`, `SO_REUSEADDR`, `bind`, `listen`, `accept4` drain loop, `connect(EINPROGRESS)`, `getsockopt(SO_ERROR)`, `recv`, `send(MSG_NOSIGNAL)`, `shutdown(SHUT_WR)`, `SIGPIPE` ignore, `EPOLLIN`/`EPOLLOUT` backpressure & optimistic flush, `EPOLLIN | EPOLLHUP` ordering, `EOF` draining, LT vs ET comparison, `timerfd_create`/`timerfd_settime` periodic draining, and why async `connect()` uses `EPOLLOUT`.

---

## 4. Exact Current Task (Resume Here!)

**Milestone 5 — Step 5.1: Streaming HTTP/1.1 Parser (`src/http/http_parser.{h,c}`)**

1. **Before coding:** Cover HTTP/1.1 wire format (`\r\n`, `\r\n\r\n`, `Content-Length`, `Connection: keep-alive` / `close`, partial `recv()` fragmentation) and derive the parser state machine, result enum, and function signatures.
2. **Next:** Implement `src/http/http_parser.{h,c}` incrementally (V1 happy path -> break it with split packets & bad input -> V2) and test standalone before wiring `src/proxy/l7_handler.{h,c}`.
