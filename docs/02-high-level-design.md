# 02 — High-Level Design

## 1. Purpose

This document describes the high-level architecture of **NetRelay**, an open-source reverse proxy and load-balancing project for Linux.

NetRelay will support two proxying modes:

- **Layer 4 (L4):** TCP stream proxying.
- **Layer 7 (L7):** HTTP/1.1 reverse proxying.

The initial implementation will be developed incrementally, beginning with an event-driven TCP proxy and then adding HTTP-aware proxying.

This document describes logical responsibilities and interactions. It does not require every component to become a separate source file, directory, or module.

## 2. Architectural goals

The architecture should:

1. Support L4 TCP and L7 HTTP proxying.
2. Use one shared event loop for both proxying modes.
3. Keep the core I/O engine independent of application protocols.
4. Separate connection lifecycle management from protocol processing.
5. Reuse common connection infrastructure without forcing L4 and L7 to share protocol-specific state.
6. Support non-blocking I/O, partial reads and writes, and backpressure.
7. Leave room for future capabilities such as backend connection reuse, caching, additional load-balancing algorithms, and more advanced health checks.

## 3. High-level architecture

```mermaid
flowchart TB
    Clients[Clients] --> Listeners[Listener Manager]

    subgraph Runtime["NetRelay process"]
        Listeners --> Core[Core I/O Engine<br/>Single event loop · One epoll instance]

        Core <--> CM[Connection Manager]

        CM --> L4[L4 TCP Proxy Handler]
        CM --> L7[L7 HTTP Proxy Handler]

        L4 <--> LB[Load Balancer]
        L7 <--> LB

        LB <--> BM[Backend Manager]
        HC[Health Checker] --> BM

        Config[Configuration Manager] --> Listeners
        Config --> BM
        Obs[Observability] -. observes .-> Core
        Obs -. observes .-> CM
        Obs -. observes .-> L4
        Obs -. observes .-> L7
    end

    L4 <--> Backends[Backend Servers]
    L7 <--> Backends
```

The diagram shows logical components and their relationships. In the initial implementation, some responsibilities may live together in the same module while their interfaces remain conceptually distinct.

## 4. Component responsibilities

### 4.1 Configuration Manager

Responsible for loading and validating the initial static configuration.

It provides configuration for:

- Listening addresses and ports.
- Listener protocol mode (TCP or HTTP).
- Backend servers and backend groups.
- Load-balancing policy.
- Timeout and connection-related settings.

Runtime configuration updates are not part of the initial implementation.

### 4.2 Listener Manager

Responsible for creating and managing listening sockets.

It:

- Creates listening sockets according to configuration.
- Sets the required socket options.
- Makes listening sockets non-blocking.
- Registers listening sockets with the Core I/O Engine.
- Associates each listener with its configured proxy mode.

The listener's configured mode is important: when a client is accepted, NetRelay must know whether that connection should be handled by the L4 TCP handler or the L7 HTTP handler.

### 4.3 Core I/O Engine

The Core I/O Engine is the shared readiness-notification and event-dispatch layer.

**Architectural decision: NetRelay initially uses one process, one thread, one event loop, and one `epoll` instance shared by L4 and L7.**

Its responsibilities are:

- Create and maintain the `epoll` instance.
- Register, modify, and remove file-descriptor event subscriptions using `epoll_ctl()`.
- Wait for readiness notifications using `epoll_wait()`.
- Identify which registered socket has an event.
- Dispatch the event to the appropriate connection or listener handling logic.

The Core I/O Engine does not interpret application protocols. It must not know about HTTP methods, URLs, headers, status codes, or HTTP message boundaries.

Readiness is not equivalent to a complete application message:

- `EPOLLIN` indicates that a read operation can make progress without blocking; it does not guarantee that a complete HTTP request is available.
- `EPOLLOUT` indicates that a write operation can make progress; it does not guarantee that the entire pending buffer can be written.

The protocol-specific handler is responsible for deciding what to do when its socket becomes ready.

### 4.4 Connection Manager

The Connection Manager tracks and coordinates connection lifecycle.

Its responsibilities include:

- Creating and tracking connection records.
- Associating accepted client connections with their selected protocol handler.
- Tracking client-side and backend-side socket relationships.
- Maintaining common connection lifecycle information.
- Coordinating connection setup, state transitions, errors, and cleanup.
- Helping route readiness events to the correct connection handler.

The Connection Manager is not the HTTP parser and does not interpret HTTP messages.

The exact ownership of low-level socket operations will be defined through implementation interfaces. The intended separation is that protocol handlers own protocol-specific I/O progression and buffering, while the Connection Manager owns common connection tracking and lifecycle coordination.

### 4.5 Common connection structure

L4 and L7 should use a common connection structure for shared information, with protocol-specific state kept separately.

The common portion may represent information such as:

- Connection identity and lifecycle state.
- Client-side and backend-side socket references.
- Common timeout and error state.
- The selected proxy mode or handler association.

Protocol-specific state remains separate:

- **L4 state:** forwarding buffers, read/write progress, and half-close information.
- **L7 state:** HTTP parser state, request/response state, HTTP buffers, and keep-alive information.

This avoids duplicating common connection management while preventing HTTP-specific fields from leaking into the L4 implementation.

The exact C structure layout is a lower-level design decision and will be made when the connection interfaces are designed.

### 4.6 L4 TCP Proxy Handler

The L4 handler proxies TCP as a byte stream. It does not interpret application-layer data.

Its responsibilities include:

- Handling readable and writable events for L4 connections.
- Calling `recv()` and `send()` as appropriate.
- Maintaining buffers for data moving in both directions.
- Handling partial reads and writes.
- Handling `EAGAIN`/`EWOULDBLOCK` and other socket errors.
- Applying backpressure when the destination cannot accept more data.
- Handling connection shutdown and TCP half-close behavior.

For an L4 connection, the handler forwards bytes between the client socket and the selected backend socket without parsing their contents.

### 4.7 L7 HTTP Proxy Handler

The L7 handler understands HTTP/1.1 and manages HTTP-level request and response processing.

Its responsibilities include:

- Reading client and backend socket data.
- Maintaining HTTP input and output buffers.
- Invoking the HTTP parser on buffered data.
- Processing HTTP requests and responses.
- Selecting a backend according to the configured HTTP load-balancing policy.
- Forwarding requests and responses.
- Managing persistent HTTP/1.1 client connections and sequential requests.

The HTTP parser interprets bytes already received into buffers. It must not assume that one `recv()` call corresponds to one complete HTTP request.

HTTP pipelining is not part of the initial implementation commitment.

### 4.8 Load Balancer

The Load Balancer selects an eligible backend from a configured backend group.

Initial policy:

- Round-robin selection.

Selection granularity differs by proxy mode:

- **L4:** Select a backend when establishing a new proxied TCP connection.
- **L7:** Select a backend for each HTTP request. A persistent client connection may therefore send sequential requests that are routed to different backends, subject to the HTTP connection and response-handling rules.

The Load Balancer consults backend availability information maintained by the Backend Manager.

### 4.9 Backend Manager

The Backend Manager maintains backend inventory and backend state.

It is responsible for:

- Storing configured backend servers and backend groups.
- Tracking whether a backend is eligible for new traffic.
- Exposing backend information to the Load Balancer.
- Receiving backend health-state changes from the Health Checker.

Backend connection pooling and reuse are future capabilities, not part of the initial implementation.

### 4.10 Health Checker

The initial health-checking approach is active TCP health checking.

The Health Checker periodically checks configured backend endpoints and reports their availability to the Backend Manager.

More advanced health checks and passive failure detection can be added later.

### 4.11 Observability

Observability is a cross-cutting responsibility. It should make it possible to understand and troubleshoot NetRelay's behavior.

Potential information includes:

- Accepted, active, and closed connections.
- Backend selection and backend availability.
- Connection and request failures.
- Read/write and timeout errors.
- HTTP request and response statistics.

The initial implementation should establish useful logging and basic counters before introducing a larger metrics subsystem.

## 5. Event handling and protocol dispatch

Both L4 and L7 sockets are registered with the same Core I/O Engine and monitored by the same `epoll` instance.

A simplified event path is:

1. A listener becomes readable.
2. The Core I/O Engine reports the listener event.
3. The Listener Manager accepts the client connection.
4. The accepted connection inherits the listener's configured proxy mode.
5. The Connection Manager creates and tracks the connection, associating it with the appropriate protocol handler.
6. The relevant handler performs the protocol-specific connection work.
7. The Core I/O Engine continues to report readiness events through the same event loop.

For an established connection:

1. `epoll_wait()` reports readiness for a registered socket.
2. The Core I/O Engine identifies the registered connection context and dispatches the event.
3. The Connection Manager or event-dispatch interface routes it to the associated protocol handler.
4. The protocol handler performs the required non-blocking I/O and protocol processing.
5. The handler updates event interest when necessary, through the shared Core I/O interface.

A readiness event does not imply that exactly one `recv()` or `send()` call is sufficient. Handlers must correctly handle partial I/O and would-block results.

## 6. L4 TCP proxy flow

A simplified L4 connection flow:

1. A client connects to an L4 listener.
2. The Listener Manager accepts the connection.
3. The Connection Manager creates a common connection record and associates the L4 handler.
4. The Load Balancer selects an eligible backend.
5. NetRelay initiates a non-blocking connection to that backend.
6. Once the backend connection is established, both sockets are monitored by the shared event loop.
7. When the client socket is readable, the L4 handler reads available bytes and buffers them for the backend.
8. When the backend socket is writable, the L4 handler sends pending bytes, tracking partial progress.
9. The same process operates in the reverse direction.
10. The handler applies backpressure, handles half-close and errors, and coordinates cleanup.

## 7. L7 HTTP proxy flow

A simplified L7 HTTP flow:

1. A client connects to an HTTP listener.
2. The Listener Manager accepts the connection.
3. The Connection Manager creates a common connection record and associates the L7 handler.
4. The L7 handler reads available bytes into its input buffer.
5. The HTTP parser processes buffered bytes and identifies a complete request when enough data has arrived.
6. The Load Balancer selects an eligible backend for the request.
7. NetRelay establishes or obtains a backend connection according to the implementation stage.
8. The L7 handler forwards the request and processes the backend response.
9. The response is forwarded to the client.
10. If the client connection is persistent, NetRelay retains the connection and can process the next sequential HTTP/1.1 request.

The initial implementation will establish correct basic HTTP proxying and keep-alive behavior before adding backend connection reuse.

## 8. Key architectural decisions

| Area | Initial decision |
|---|---|
| Operating system | Linux |
| Implementation language | C |
| Proxy modes | L4 TCP and L7 HTTP/1.1 |
| I/O model | Non-blocking sockets |
| Readiness notification | `epoll` |
| Process/thread model | One process, one thread initially |
| Event-loop model | One shared event loop for L4 and L7 |
| Connection management | Common connection structure with protocol-specific state |
| Load balancing | Round-robin initially |
| Health checks | Active TCP checks initially |
| HTTP persistence | Sequential HTTP/1.1 keep-alive |
| Configuration | Static configuration initially |

## 9. Initial scope and future extensions

### Initial implementation

The initial implementation will progress through:

1. Shared event loop and basic non-blocking TCP proxy.
2. Connection tracking and lifecycle handling.
3. Bidirectional buffering, partial I/O, backpressure, and half-close.
4. Backend management and round-robin TCP load balancing.
5. Active TCP health checks.
6. HTTP parsing and basic HTTP reverse proxying.
7. Sequential HTTP/1.1 keep-alive.
8. HTTP request-level load balancing.

### Future extensions

The architecture should leave room for:

- Backend connection pooling and reuse.
- HTTP response caching.
- Additional load-balancing algorithms.
- More advanced active and passive health checks.
- TLS termination.
- Runtime configuration updates.
- Richer metrics and observability.
- Multi-worker or multi-threaded operation.
- eBPF-based observability or other carefully scoped integrations.

These are future possibilities, not commitments for the initial implementation.

### Out of initial scope

- UDP proxying.
- HTTP/2 and HTTP/3.
- TLS termination.
- Distributed clustering.
- Runtime configuration APIs.
- HTTP caching.
- Backend connection pooling and reuse.
- eBPF integration.

## 10. Design principles

- **Protocol separation:** L4 and L7 share infrastructure, not protocol semantics.
- **One event loop initially:** all registered sockets are monitored through one shared `epoll` instance.
- **Protocol-owned processing:** protocol handlers own protocol-specific buffers, I/O progression, and interpretation.
- **Common connection foundation:** shared lifecycle information is represented once; protocol-specific state remains separate.
- **Non-blocking correctness:** partial I/O, would-block results, backpressure, errors, and shutdown must be handled explicitly.
- **Incremental implementation:** implement and validate a small working layer before adding the next capability.
- **Understandable interfaces:** component boundaries should make ownership and responsibilities clear without unnecessary abstraction.

## 11. High-level success criteria

The architecture is successful when:

- L4 and L7 use the same event loop and Core I/O Engine.
- The Core I/O Engine has no HTTP-specific knowledge.
- Both protocol handlers can process readiness events independently.
- Common connection lifecycle information is shared without mixing protocol-specific state.
- L4 can reliably relay bidirectional TCP streams.
- L7 can parse and proxy HTTP/1.1 requests and responses, including sequential keep-alive requests.
- Backend selection and health state are handled through clear component interfaces.
- New capabilities can be added without rewriting the event loop or coupling the L4 and L7 protocol implementations.