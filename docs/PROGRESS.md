# NetRelay — Learning & Implementation Progress

> **How to resume on another PC:** Run `git pull`, open this repo in Antigravity, and ask:
> *"Read `docs/PROGRESS.md` and let's continue from the current task."*

---

## 1. Current Repository State

- **Active Branch:** `main` (commit `20cb2c3`: `feat(l4): implemented 2 way communicating l4 handler`, pushed to `origin/main`)
- **Existing Files (compiles cleanly with 0 warnings under ASan + UBSan):**
  - `Makefile` — Builds `main.o`, `event_loop.o`, `listener.o`, `connection.o`, `buffer.o`, `l4_handler.o` into `build/main`
  - `src/common/buffer.{h,c}` — 16 KB zero-copy circular ring buffer (`head`, `tail`, `len`, `buf_readable_contig`, `buf_writable_contig`, `buf_commit_read`, `buf_commit_write`)
  - `src/core/event_loop.{h,c}` — Single Level-Triggered `epoll` engine with `event_handler_t` dispatch
  - `src/core/listener.{h,c}` — Non-blocking IPv4 listener (`SO_REUSEADDR`, `accept4` drain loop)
  - `src/core/connection.{h,c}` — Common `connection_t`, intrusive doubly-linked list (`active_head`), `conn_protocol_ops_t` vtable, `conn_attach_backend`, safe close & manager destroy
  - `src/proxy/l4_handler.{h,c}` — Async backend `connect()` (`EINPROGRESS` + `SO_ERROR`), `c2b`/`b2c` ring buffers, bidirectional `recv`/`send` relay, dynamic `EPOLLIN`/`EPOLLOUT` backpressure
  - `src/proxy/main.c` — Boots `g_loop`, `mgr`, `listener` (`0.0.0.0:8080`), forwards to backend `127.0.0.1:8081` via `l4_handler`, handles `SIGINT`/`SIGTERM`/`SIGPIPE`
  - `docs/01-requirements.md`, `docs/02-high-level-design.md`, `docs/03-module-breakdown.md`
- **Tiny Optional Cleanups:**
  - In `Makefile`: add `@mkdir -p build` before linking for fresh clones.
  - In `src/proxy/l4_handler.{h,c}`: tidy indentation in `l4_update_events` / `l4_on_backend`, fix `"connnect"`/`"connnected"` typos, and optionally rename `l4_handle_ops` $\rightarrow$ `l4_handler_ops`.
  - In `src/proxy/l4_handler.c`: verify `l4_on_close` checks `conn->proto_ctx` safely (done: `free(NULL)` is safe).

---

## 2. Roadmap Checkpoints

- [x] **Step 0:** Clean repository baseline, strict `Makefile` with ASan/UBSan, minimal `main.c`
- [x] **Milestone 1:** Core I/O Engine (`event_loop`) & Listener (`listener`)
  - [x] Step 1.1–1.2: `src/core/event_loop.{h,c}` verified with `STDIN_FILENO`
  - [x] Step 1.3–1.4: `src/core/listener.{h,c}` verified accepting TCP clients
- [x] **Milestone 2:** Connection Manager (`src/core/connection.{h,c}`) verified with multi-client echo
- [ ] **Milestone 3:** Non-Blocking L4 TCP Proxy — **IN PROGRESS**
  - [x] Step 3.1: Circular ring buffer (`src/common/buffer.{h,c}`)
  - [x] Step 3.2: Async backend `connect()` (`EINPROGRESS` + `getsockopt(SO_ERROR)`)
  - [x] Step 3.3: Bidirectional `recv`/`send` relay & dynamic `EPOLLIN`/`EPOLLOUT` backpressure (verified live across 3 terminals: `t1` client $\leftrightarrow$ `t2` `:8080` $\leftrightarrow$ `t3` `:8081`)
  - [ ] Step 3.4: TCP Half-Close (`shutdown(SHUT_WR)`) & same-batch `epoll` deferred cleanup (`closing_head` + `post_cb`) — **NEXT**
- [ ] **Milestone 4:** Backend Manager, Round-Robin Load Balancer & Active TCP Health Checks
- [ ] **Milestone 5:** HTTP/1.1 Parser & L7 HTTP Reverse Proxy (with keep-alive)
- [ ] **Milestone 6:** Observability, Automated Tests & Edge-Triggered (`EPOLLET`) Exploration

---

## 3. Concepts Mastered So Far

- **Build & C Safety:** Separate compilation, `-Isrc`, `-Wall -Wextra -Wpedantic`, ASan/UBSan leak & UB detection, single ownership / commit-point rule (`conn->proto_ctx = ctx` at the end of `l4_handler_start`), `sizeof(*ctx)` vs `sizeof(ctx)`, `perror` vs `strerror(err)`.
- **Data Structures & Architecture:**
  - Strict DAG layering with callbacks (`event_handler_t`, `listener_accept_cb`, `conn_protocol_ops_t`).
  - Intrusive doubly-linked list (`prev`/`next` in `connection_t`) for $O(1)$ insert/remove without moving `epoll` `data.ptr` addresses.
  - Zero-copy circular ring buffer (`head`, `tail`, `len`, `*_contig` helpers for `recv`/`send` across the wrap-around seam).
- **Linux Networking (Level-Triggered `epoll`):**
  - `socket`, `setsockopt(SO_REUSEADDR)`, `bind`, `listen`, `accept4` drain loop, `connect(EINPROGRESS)`, `getsockopt(SO_ERROR)`, `recv`, `send(MSG_NOSIGNAL)`, `SIGPIPE` ignore.
  - Direction mental model: `EPOLLIN` = socket $\rightarrow$ INTO buffer (`client_fd` $\rightarrow$ `c2b`, `backend_fd` $\rightarrow$ `b2c`); `EPOLLOUT` = FROM buffer $\rightarrow$ OUT to socket (`c2b` $\rightarrow$ `backend_fd`, `b2c` $\rightarrow$ `client_fd`).
  - `EOF` (`recv() == 0`), draining remaining buffer before closing, `EPOLLIN | EPOLLHUP` ordering, dynamic `EPOLLIN`/`EPOLLOUT` backpressure toggling.

---

## 4. Exact Current Task (Resume Here!)

**Milestone 3 — Step 3.4: TCP Half-Close (`SHUT_WR`) & Same-Batch `epoll` Safe Deferred Cleanup**

1. **Theory & Kernel Fact Card first (before coding!):**
   - `man 2 shutdown` (`SHUT_WR`): sending TCP `FIN` in one direction while keeping the reverse direction open to receive the remaining response (e.g., when a client sends a request and immediately calls `shutdown(SHUT_WR)`).
   - How `client_shut_wr` and `backend_shut_wr` (already in `l4_conn_ctx_t`!) prevent calling `shutdown()` twice, and closing `conn` only once **both** directions have reached EOF and drained both buffers.
   - Same-batch `epoll_wait()` use-after-free trap: if `events[0]` (`client_fd`) and `events[1]` (`backend_fd`) fire for the same `conn` in one tick and `events[0]` frees `conn`, `events[1]` accesses freed memory. Fix with an optional `post_cb` hook on `event_loop` + `closing_head` list in `conn_manager`.
2. **Then:** Give LeetCode-style Problem Specs for each small piece and test with a half-close Python/netcat client (`t1` sends data + `shutdown(SHUT_WR)`, `t3` still replies!).
