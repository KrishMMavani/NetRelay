# NetRelay

NetRelay is an event-driven Linux reverse proxy and load balancer written in C11. It supports both Layer 4 (TCP stream) and Layer 7 (HTTP/1.1) reverse proxying over a single shared Level-Triggered `epoll` event loop.

## Architecture

```mermaid
flowchart TB
    C["Clients"] --> L4L["L4 Listener (127.0.0.1:8080)"]
    C --> L7L["L7 HTTP Listener (127.0.0.1:8083)"]

    subgraph Runtime["NetRelay Process (single thread, one epoll fd)"]
        L4L --> EL["Core I/O Engine (event_loop)"]
        L7L --> EL
        EL <--> CM["Connection Manager (connection)"]
        CM --> L4["L4 TCP Handler (l4_handler)"]
        CM --> L7["L7 HTTP Handler (l7_handler)"]
        L7 --> HP["HTTP/1.1 Parser (http_parser)"]
        L4 --> BUF["Circular Ring Buffer (buffer)"]
        L7 --> BUF
        L4 --> LB["Round-Robin Load Balancer (load_balancer)"]
        L7 --> LB
        LB --> BM["Backend Pool (backend_manager)"]
        HC["Health Checker (timerfd + async connect)"] --> BM
        HC <--> EL
    end

    L4 <--> B1["Backend 1 (127.0.0.1:8081)"]
    L4 <--> B2["Backend 2 (127.0.0.1:8082)"]
    L7 <--> B1
    L7 <--> B2
```

- **Shared infrastructure:** `event_loop`, `listener`, `connection`, `buffer`, `backend_manager`, `load_balancer`, and `health_check` are shared by both L4 and L7.
- **L4 vs L7 routing granularity:** L4 selects a backend once per accepted TCP connection and relays raw bytes bidirectionally. L7 parses each HTTP/1.1 request and selects a backend per request while supporting sequential client keep-alive connections.
- **Strict layering:** Core I/O and connection management hold no HTTP-specific logic and dispatch through callback tables (`event_handler_t` and `conn_protocol_ops_t`).

## Implemented Features

- **Core I/O Engine (`src/core/event_loop.{h,c}`):** Single Level-Triggered `epoll` loop with a post-batch callback hook for deferred connection cleanup (prevents same-batch use-after-free).
- **Listener (`src/core/listener.{h,c}`):** Non-blocking IPv4 TCP listener with `SO_REUSEADDR`, `accept4(..., SOCK_NONBLOCK | SOCK_CLOEXEC)` drain loop, and per-listener proxy mode (`PROXY_MODE_L4_TCP`, `PROXY_MODE_L7_HTTP`).
- **Connection Manager (`src/core/connection.{h,c}`):** Shared `connection_t` with embedded client/backend handlers, intrusive doubly-linked active list, deferred-free closing list, and `conn_protocol_ops_t` vtable.
- **Circular Ring Buffer (`src/common/buffer.{h,c}`):** Fixed 16 KB (`BUFFER_SIZE`) ring buffer with contiguous slice helpers (`buf_readable_contig`, `buf_writable_contig`) and wraparound-safe `buf_peek()`.
- **L4 TCP Proxy (`src/proxy/l4_handler.{h,c}`):** Non-blocking backend `connect()` (`EINPROGRESS` + `getsockopt(SO_ERROR)`), bidirectional `recv`/`send(MSG_NOSIGNAL)` relay, dynamic `EPOLLIN`/`EPOLLOUT` backpressure, and TCP half-close (`shutdown(SHUT_WR)`).
- **HTTP/1.1 Request Parser (`src/http/http_parser.{h,c}`):** Stateless bounded buffer scanner validating CRLF framing, request line (`HTTP/1.0` and `HTTP/1.1`), required `Host` on HTTP/1.1, `Content-Length` (rejects duplicates and `size_t` overflow), `Connection` token parsing (`keep-alive` / `close`), and rejects `Transfer-Encoding` in V1.
- **L7 HTTP/1.1 Proxy (`src/proxy/l7_handler.{h,c}`):** 4-state machine (`L7_STATE_READ_REQ`, `L7_STATE_CONNECTING_BACKEND`, `L7_STATE_SEND_REQ`, `L7_STATE_RELAY_RES`), bounded request flushing (`l7_flush_req`), backend detachment between requests (`l7_detach_backend`), sequential client keep-alive, and per-request Round-Robin selection.
- **Load Balancing & Health Checks (`src/lb/`):**
  - `backend_manager.{h,c}`: Fixed-capacity pool (`MAX_BACKENDS = 64`) tracking endpoint address and health state.
  - `load_balancer.{h,c}`: Round-Robin selection skipping `BACKEND_UNHEALTHY` backends.
  - `health_check.{h,c}`: Periodic `timerfd`-driven active TCP probes (`EINPROGRESS` + `EPOLLOUT` + `SO_ERROR`) with stale-probe timeout handling inside the shared `event_loop`.

## Current Limitations (V1)

- Listener addresses, backend addresses, and health-check interval are currently configured directly in `src/proxy/main.c` (`127.0.0.1:8080` for L4, `127.0.0.1:8083` for L7 HTTP, backends `127.0.0.1:8081` and `127.0.0.1:8082`, 2-second probe interval).
- Single process, single thread, IPv4-only, Level-Triggered `epoll`.
- L7 V1 completes backend responses on backend EOF (`Connection: close` / HTTP/1.0 backends). Response parsing (`http_parse_response()`), backend connection pooling, chunked transfer encoding, and HTTP pipelining are not implemented yet.
- L7 closes connections silently on parse/upstream errors rather than returning HTTP `400`/`502`/`503` responses.
- L7 request buffer capacity is fixed at 16 KB (`BUFFER_SIZE`).

## Repository Structure

```text
src/
  common/       Circular ring buffer
  core/         epoll event loop, listener, connection manager
  http/         HTTP/1.1 request parser
  lb/           Backend pool, Round-Robin load balancer, timerfd health checker
  proxy/        L4 TCP handler, L7 HTTP handler, entry point (main.c)
  config/       Reserved for static configuration loader
  metrics/      Reserved for observability counters
  ctl/          Reserved for future control plane
  xdp/          Reserved for future XDP/eBPF experiments
docs/           Requirements, HLD, module breakdown, progress log
tests/          Reserved for automated test suite
bench/          Reserved for benchmarks
Makefile        C11 build with -Wall -Wextra -Wpedantic and ASan/UBSan
```

## Build & Run

Requirements: Linux (for `epoll`, `accept4`, `timerfd`), `gcc`, and `make`.

```bash
make
./build/main
```

The `Makefile` compiles with:

```text
-std=c11 -Wall -Wextra -Wpedantic -g -O0 -Isrc -fsanitize=address,undefined
```

Clean build artifacts with:

```bash
make clean
```

## Quick Verification

Start two HTTP backends on `127.0.0.1:8081` and `127.0.0.1:8082` that reply with `Connection: close` and identify their port, then run:

```bash
# L7 HTTP/1.1 keep-alive (multiple requests over one TCP connection, per-request Round Robin)
curl -s http://127.0.0.1:8083/a http://127.0.0.1:8083/b http://127.0.0.1:8083/c http://127.0.0.1:8083/d

# L7 POST with Content-Length
curl -s -X POST -d "hello_netrelay" http://127.0.0.1:8083/upload

# L4 TCP proxy running in the same event loop
curl -s http://127.0.0.1:8080/l4
```

Stop one backend to verify the `timerfd` health checker marks it `NOT_HEALTHY` within 2 seconds and removes it from Round-Robin rotation; restart it to confirm automatic recovery. Exit NetRelay with `Ctrl+C` and confirm AddressSanitizer/LeakSanitizer reports no leaks.

## Roadmap

- [x] Core `epoll` event loop and non-blocking listener
- [x] Connection manager with deferred cleanup
- [x] Non-blocking L4 TCP proxy (ring buffer, backpressure, half-close)
- [x] Backend pool, Round-Robin load balancer, and `timerfd` active TCP health checks
- [x] HTTP/1.1 request parser and L7 proxy with sequential keep-alive and per-request Round Robin
- [ ] L7 V2 hardening (`http_parse_response()`, `400`/`502`/`503` responses, coalesced next-request handling)
- [ ] Static configuration file loader (`src/config/`)
- [ ] Basic observability counters and automated tests (`src/metrics/`, `tests/`)
- [ ] Edge-Triggered (`EPOLLET`) `epoll` mode comparison

## Documentation

- [docs/01-requirements.md](docs/01-requirements.md) — Functional and non-functional requirements
- [docs/02-high-level-design.md](docs/02-high-level-design.md) — Architecture and design decisions
- [docs/03-module-breakdown.md](docs/03-module-breakdown.md) — Module boundaries and dependencies
- [docs/PROGRESS.md](docs/PROGRESS.md) — Current implementation status and next tasks
