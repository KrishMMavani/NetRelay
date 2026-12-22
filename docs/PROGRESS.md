# NetRelay — Learning & Implementation Progress

> **How to resume on another PC:** Run `git pull`, open this repo in Antigravity, and ask:
> *"Read `docs/PROGRESS.md` and let's continue from the current task."*

---

## 1. Current Repository State

- **Active Branch:** `main` (commit `eff05d3`: `feat(core): defer freeing closed connections until after epoll batch`; note: push `c8d22bc` and `eff05d3` to `origin/main` before switching PCs)
- **Existing Files (compiles cleanly with 0 warnings under ASan + UBSan):**
  - `Makefile` — Builds `main.o`, `event_loop.o`, `listener.o`, `connection.o`, `buffer.o`, `l4_handler.o` into `build/main`
  - `src/common/buffer.{h,c}` — 16 KB zero-copy circular ring buffer (`head`, `tail`, `len`, `*_contig` helpers, overflow/underflow clamping)
  - `src/core/event_loop.{h,c}` — Single Level-Triggered `epoll` engine with `event_handler_t` dispatch and `event_loop_set_post_cb()` post-batch cleanup hook
  - `src/core/listener.{h,c}` — Non-blocking IPv4 listener (`SO_REUSEADDR`, `accept4` drain loop)
  - `src/core/connection.{h,c}` — Common `connection_t`, intrusive DLL (`active_head`), deferred-free list (`closing_head`), `conn_protocol_ops_t` vtable, `conn_attach_backend`, safe close & destroy
  - `src/proxy/l4_handler.{h,c}` — Async backend `connect()` (`EINPROGRESS` + `SO_ERROR`), `c2b`/`b2c` ring buffers, bidirectional `recv`/`send` relay, dynamic `EPOLLIN`/`EPOLLOUT` backpressure, and true TCP half-close (`shutdown(SHUT_WR)`)
  - `src/proxy/main.c` — Boots `g_loop`, `mgr`, `listener` (`0.0.0.0:8080`), forwards to backend `127.0.0.1:8081` via `l4_handler`, handles `SIGINT`/`SIGTERM`/`SIGPIPE`
  - `docs/01-requirements.md`, `docs/02-high-level-design.md`, `docs/03-module-breakdown.md`
- **Tiny Optional Cleanups:**
  - In `Makefile`: add `@mkdir -p build` before linking for fresh clones.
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
- [ ] **Milestone 4:** Backend Manager, Round-Robin Load Balancer & Active TCP Health Checks — **NEXT**
  - [ ] Step 4.1: Backend Manager (`backend_t`, `backend_pool_t` inventory & eligibility state)
  - [ ] Step 4.2: Round-Robin Load Balancer (select healthy backend per L4 connection)
  - [ ] Step 4.3: Active TCP Health Checks (Linux `timerfd` inside the shared `event_loop`)
- [ ] **Milestone 5:** HTTP/1.1 Parser & L7 HTTP Reverse Proxy (with keep-alive)
- [ ] **Milestone 6:** Observability, Automated Tests & Edge-Triggered (`EPOLLET`) Exploration

---

## 3. Concepts Mastered So Far

- **C Systems & Safety:** Separate compilation, `-Isrc`, `-Wall -Wextra -Wpedantic`, ASan/UBSan, single ownership / commit-point (`conn->proto_ctx = ctx`), `sizeof(*ctx)` vs `sizeof(ctx)`, `perror` vs `strerror(err)`, deferred free via `closing_head` to prevent same-batch use-after-free.
- **Data Structures:** DAG layering with callbacks (`event_handler_t`, `listener_accept_cb`, `conn_protocol_ops_t`), intrusive DLL (`prev`/`next` in `connection_t`), zero-copy circular ring buffer (`head`, `tail`, `len`, `*_contig`).
- **Linux Networking (Level-Triggered `epoll`):** `socket`, `SO_REUSEADDR`, `bind`, `listen`, `accept4` drain loop, `connect(EINPROGRESS)`, `getsockopt(SO_ERROR)`, `recv`, `send(MSG_NOSIGNAL)`, `shutdown(SHUT_WR)`, `SIGPIPE` ignore, `EPOLLIN`/`EPOLLOUT` backpressure & optimistic flush, `EPOLLIN | EPOLLHUP` ordering, `EOF` draining, LT vs ET comparison.

---

## 4. Exact Current Task (Resume Here!)

**Milestone 4 — Step 4.1: Theory & Paper Design of Backend Manager & Round-Robin Load Balancer**

1. **Before coding:** Explain how `Backend Manager` stores configured backend servers (`127.0.0.1:8081`, `127.0.0.1:8082`, ...) and health state, and how `Load Balancer` picks the next *healthy* backend via Round Robin—replacing the hardcoded `"127.0.0.1", 8081` in `src/proxy/main.c`.
2. **Later in Step 4.3:** Introduce `man 2 timerfd_create` / `timerfd_settime` so active TCP health checks run periodically inside the **same single `event_loop`** without blocking or threads.
