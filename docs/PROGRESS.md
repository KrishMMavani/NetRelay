# NetRelay — Learning & Implementation Progress

> **How to resume on another PC:** Run `git pull`, open this repo in Antigravity, and ask:
> *"Read `docs/PROGRESS.md` and let's continue from the current task."*

---

## 1. Current Repository State

- **Active Branch:** `main` (commit `4750e58`: `chore: add First Makefile and initial main.c`; previous prototype archived at `dd93745` / history)
- **Existing Files:**
  - `Makefile` — Compiles with `-std=c11 -Wall -Wextra -Wpedantic -g -O0 -Isrc -fsanitize=address,undefined` into `build/main`
  - `src/proxy/main.c` — Minimal `"NetRelay Starting\n"` entrypoint (compiles and runs cleanly)
  - `docs/01-requirements.md`, `docs/02-high-level-design.md`, `docs/03-module-breakdown.md`
- **Minor Optional Cleanups Noticed (not blocking):**
  - Add `@mkdir -p build` before linking in `Makefile` so fresh clones don't fail if `build/` doesn't exist.
  - Change `int main()` to `int main(void)` in `src/proxy/main.c`.

---

## 2. Roadmap Checkpoints

- [x] **Step 0:** Clean repository baseline, strict `Makefile` with ASan/UBSan, minimal `main.c`
- [ ] **Milestone 1:** Core I/O Engine (`event_loop`) & Listener (`listener`) — **IN PROGRESS**
  - [ ] Step 1.1: Design `src/core/event_loop.h` (struct + function signatures)
  - [ ] Step 1.2: Implement `src/core/event_loop.c` and test with `STDIN_FILENO` (`fd 0`)
  - [ ] Step 1.3: Design & implement `src/core/listener.{h,c}` (non-blocking `accept4` drain loop)
  - [ ] Step 1.4: Wire `event_loop` + `listener` in `src/proxy/main.c` and test concurrent clients
- [ ] **Milestone 2:** Connection Manager (`src/core/connection.{h,c}`)
- [ ] **Milestone 3:** Non-Blocking L4 TCP Proxy (non-blocking `connect`, buffers, backpressure, half-close)
- [ ] **Milestone 4:** Backend Manager, Round-Robin Load Balancer & Active TCP Health Checks
- [ ] **Milestone 5:** HTTP/1.1 Parser & L7 HTTP Reverse Proxy (with keep-alive)
- [ ] **Milestone 6:** Observability, Testing & Edge-Triggered (`EPOLLET`) Exploration

---

## 3. Concepts Understood So Far

- **Makefile basics:** Two-step compile (`-c` to `.o`) and link (`-o`), `%.o: %.c` pattern rule with `$<` and `$@`, `.PHONY` targets, AddressSanitizer + UBSan (`-fsanitize=address,undefined`).
- **Linux `epoll` fundamentals (`man 7 epoll`, `man 2 epoll_create1`, `epoll_ctl`, `epoll_wait`):**
  - One shared `epoll_fd` created once via `epoll_create1(EPOLL_CLOEXEC)` for the entire process (not one per client).
  - `epoll_ctl()` adds, modifies, and removes FDs in the kernel interest list.
  - `epoll_wait()` sleeps until `>= 1` FD is ready (returns `> 0` count, `0` on timeout, `-1` on error/`EINTR` like `Ctrl+C`), running inside a `while (running)` loop.
  - Why `epoll_data` is a `union` (all members share the same 8 bytes; pick one tag such as `fd` or `ptr`).
- **Struct & Header Design Method:**
  - Write the raw blocks inside `main()` first $\rightarrow$ variables shared across blocks become the `struct` fields; each block becomes a module function (`create`, `add/mod/del`, `run/stop`, `destroy`).
  - Keep module dependencies as a DAG (arrows point down only) using callbacks for upward notification.

---

## 4. Exact Current Task (Resume Here!)

**Milestone 1 — Step 1.1: Paper Design for `src/core/event_loop.h`** (before writing any `.c` file):
The user is about to reply with their own rough draft of:
1. `typedef struct { ... } event_loop_t;` with the exact C types for the 4 variables (`epoll_fd`, `events`, `max_events`, `running`).
2. The **7 function signatures** (return type, name, parameters) for `create`, `destroy`, `add`, `mod`, `del`, `run`, and `stop` (leaving the callback/`data.ptr` tag parameter as `void *tag` or `???` for the next micro-step).
