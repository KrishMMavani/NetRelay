# NetRelay — Module Breakdown

**Document:** `03-module-breakdown.md`  
**Project:** NetRelay  
**Status:** Initial Draft  
**Category:** Open-source Linux Networking Project  
**Parent Documents:**
- `01-requirements.md`
- `02-high-level-design.md`

---

# 1. Purpose

This document defines the modular architecture of NetRelay.

The objective is to divide the overall system into logically independent modules with clearly defined responsibilities, interfaces, dependencies, and communication mechanisms.

Each module should have a well-defined purpose and should not unnecessarily perform the responsibilities of another module.

The architecture will follow these principles:

- Separation of concerns.
- Low coupling between modules.
- Clear ownership of resources.
- Well-defined interfaces.
- Reusability of common infrastructure.
- Independent development and testing wherever practical.
- Incremental implementation.

The modules defined here represent logical architectural boundaries. They do not necessarily correspond to individual source files or directories.

The actual source-code organization will be decided separately during implementation planning.

# 2. Overall Module Architecture

NetRelay is divided into four logical groups.

## 2.1 Configuration and Initialization

Responsible for configuring and initializing the runtime.

- Configuration Module
- Listener Module

## 2.2 Core Networking Infrastructure

Responsible for event notification, connection tracking, and connection lifecycle management.

- Core I/O Engine
- Connection Manager
- Common Connection Infrastructure

## 2.3 Protocol Processing

Responsible for handling different proxying protocols.

- L4 TCP Proxy Handler
- L7 HTTP Proxy Handler
- HTTP Parser

## 2.4 Traffic and Backend Management

Responsible for backend selection, backend inventory, health monitoring, and observability.

- Load Balancer
- Backend Manager
- Health Checker
- Observability Module

# 3. Module Definitions

## 3.1 Configuration Module

**Purpose:**

Load, validate, and provide the static configuration required by NetRelay.

**Responsibilities:**

- Load listening addresses and ports.
- Identify listener protocol modes.
- Load backend server definitions.
- Define backend groups.
- Configure load-balancing policies.
- Provide timeout and connection-related settings.
- Validate configuration before runtime initialization.

**Inputs:**

- Static configuration file.

**Outputs:**

- Validated configuration information.

**Dependencies:**

- Listener Module.
- Backend Manager.
- Load Balancer.
- Connection-related configuration.

**Out of responsibility:**

- Creating sockets.
- Accepting client connections.
- Selecting backends.
- Managing active connections.

**Initial scope:** Static configuration only.

---

## 3.2 Listener Module

**Purpose:**

Create and manage listening sockets that accept incoming client connections.

**Responsibilities:**

- Create listening sockets.
- Apply required socket options.
- Bind sockets to configured addresses and ports.
- Listen for incoming connections.
- Configure listening sockets as non-blocking.
- Register listeners with the Core I/O Engine.
- Associate each listener with its configured proxy mode.
- Accept incoming client connections when notified of readiness.

**Inputs:**

- Validated listener configuration.
- Listener readiness events.

**Outputs:**

- Accepted client sockets.
- Listener registration information.
- Client connection information for the Connection Manager.

**Dependencies:**

- Configuration Module.
- Core I/O Engine.
- Connection Manager.

**Out of responsibility:**

- HTTP request parsing.
- Backend selection.
- TCP data forwarding.
- HTTP request processing.

---

## 3.3 Core I/O Engine

**Purpose:**

Provide the shared event notification and dispatch infrastructure for all NetRelay sockets.

**Responsibilities:**

- Create and maintain one epoll instance.
- Register file descriptors using `epoll_ctl()`.
- Modify registered event interests.
- Remove file descriptors from event monitoring.
- Wait for readiness notifications using `epoll_wait()`.
- Identify the socket associated with each event.
- Dispatch readiness events to the appropriate handling logic.

**Inputs:**

- File descriptor registrations.
- Requested event interests.
- Readiness notifications from the operating system.

**Outputs:**

- Readiness events.
- Event-dispatch notifications.

**Dependencies:**

- Listener Module.
- Connection Manager.
- L4 TCP Proxy Handler.
- L7 HTTP Proxy Handler.

**Out of responsibility:**

- HTTP parsing.
- TCP payload interpretation.
- Backend selection.
- Protocol-specific buffering.
- Application-level connection decisions.

**Architectural constraint:**

L4 and L7 must use the same Core I/O Engine and epoll instance.

The Core I/O Engine must remain independent of application protocols.

---

## 3.4 Connection Manager

**Purpose:**

Maintain and coordinate the lifecycle of client-side and backend-side connections.

**Responsibilities:**

- Create connection records.
- Track active connections.
- Associate client connections with their proxy handlers.
- Track client-side and backend-side socket relationships.
- Maintain common connection lifecycle information.
- Coordinate connection establishment.
- Coordinate connection state transitions.
- Handle connection errors and termination.
- Coordinate resource cleanup.
- Help route readiness events to the appropriate protocol handler.

**Inputs:**

- Accepted client sockets.
- Backend connection information.
- Connection state updates.
- Socket readiness events.
- Connection errors and termination notifications.

**Outputs:**

- Connection records.
- Handler associations.
- Connection lifecycle updates.
- Event-dispatch information.
- Cleanup coordination.

**Dependencies:**

- Listener Module.
- Core I/O Engine.
- L4 TCP Proxy Handler.
- L7 HTTP Proxy Handler.

**Out of responsibility:**

- HTTP parsing.
- HTTP request routing.
- Load-balancing algorithms.
- Protocol-specific message interpretation.

**Architectural constraint:**

The Connection Manager maintains common connection information but does not become the owner of protocol-specific processing logic.

The exact ownership of socket operations and buffers will be established during component-level design.

---

## 3.5 Common Connection Infrastructure

**Purpose:**

Provide common connection information that can be reused by L4 and L7.

**Responsibilities:**

Represent shared connection information, such as:

- Connection identity.
- Connection lifecycle state.
- Client-side socket reference.
- Backend-side socket reference or association.
- Proxy mode.
- Handler association.
- Common timeout information.
- Common error information.

**Protocol-specific state must remain separate.**

L4-specific state:

- Forwarding buffers.
- Read/write progress.
- Half-close information.
- TCP forwarding state.

L7-specific state:

- HTTP parser state.
- HTTP request/response state.
- HTTP input/output buffers.
- Keep-alive information.

**Dependencies:**

- Connection Manager.
- L4 TCP Proxy Handler.
- L7 HTTP Proxy Handler.

**Architectural constraint:**

Common connection information must not become a container for every protocol-specific field.

The exact C structure layout and memory ownership will be defined during component-level design.

---

## 3.6 L4 TCP Proxy Handler

**Purpose:**

Handle Layer 4 TCP reverse proxying by forwarding data between clients and backend servers.

**Responsibilities:**

- Handle readable client sockets.
- Handle readable backend sockets.
- Receive available TCP data.
- Maintain bidirectional forwarding buffers.
- Send pending data to destination sockets.
- Handle partial reads and writes.
- Handle `EAGAIN` and `EWOULDBLOCK`.
- Manage writable event interest.
- Apply backpressure.
- Handle TCP half-close.
- Coordinate connection termination.

**Inputs:**

- Client and backend socket references.
- Socket readiness events.
- Connection state information.

**Outputs:**

- Forwarded TCP data.
- Updated buffering and connection state.
- Event-interest updates.
- Connection lifecycle notifications.

**Dependencies:**

- Core I/O Engine.
- Connection Manager.
- Common Connection Infrastructure.
- Load Balancer.
- Backend Manager.

**Out of responsibility:**

- HTTP parsing.
- HTTP header processing.
- HTTP request routing.
- HTTP keep-alive management.

**Architectural constraint:**

The L4 handler treats application data as an uninterpreted TCP byte stream.

---

## 3.7 L7 HTTP Proxy Handler

**Purpose:**

Handle HTTP/1.1 reverse proxying by processing HTTP requests and responses.

**Responsibilities:**

- Receive client HTTP data.
- Maintain HTTP input and output buffers.
- Invoke the HTTP Parser.
- Process complete HTTP requests.
- Request backend selection.
- Forward HTTP requests.
- Receive backend responses.
- Process HTTP response lifecycle.
- Forward responses to clients.
- Manage persistent HTTP/1.1 client connections.
- Support multiple sequential requests on a persistent client connection.

**Inputs:**

- Client and backend socket events.
- HTTP parser results.
- Backend selection results.
- HTTP request and response data.

**Outputs:**

- Backend-directed HTTP requests.
- Client-directed HTTP responses.
- HTTP connection state updates.
- Event-interest updates.

**Dependencies:**

- Core I/O Engine.
- Connection Manager.
- Common Connection Infrastructure.
- HTTP Parser.
- Load Balancer.
- Backend Manager.

**Out of responsibility:**

- Managing the shared epoll instance.
- Implementing the HTTP parsing algorithm itself.
- Maintaining the global backend inventory.
- Implementing load-balancing algorithms.

**Architectural constraint:**

The L7 handler must not assume that one `recv()` operation provides one complete HTTP request.

HTTP pipelining is not part of the initial implementation commitment.

---

## 3.8 HTTP Parser

**Purpose:**

Interpret HTTP/1.1 data received by the L7 HTTP Proxy Handler.

**Responsibilities:**

- Parse HTTP request lines.
- Parse HTTP headers.
- Identify HTTP message boundaries.
- Process HTTP message bodies.
- Maintain parser state across incomplete input.
- Report parsing completion.
- Report malformed or invalid HTTP messages.
- Parse backend HTTP responses.

**Inputs:**

- Buffered HTTP data.
- Existing parser state.

**Outputs:**

- Parsed HTTP message information.
- Parsing progress.
- Message completion status.
- Parsing errors.

**Dependencies:**

- L7 HTTP Proxy Handler.

**Out of responsibility:**

- Reading directly from sockets.
- Sending HTTP messages.
- Selecting backends.
- Managing connections.
- Managing epoll events.

**Architectural constraint:**

The parser operates on buffered data supplied by the L7 handler.

It must support incomplete messages and incremental parsing.

---

## 3.9 Load Balancer

**Purpose:**

Select an eligible backend server according to the configured load-balancing policy.

**Responsibilities:**

- Receive backend selection requests.
- Identify the relevant backend group.
- Obtain eligible backend information.
- Apply the configured selection algorithm.
- Return the selected backend.
- Maintain round-robin selection state where required.

**Inputs:**

- Backend group identifier.
- Proxying context.
- Backend availability information.
- Load-balancing policy.

**Outputs:**

- Selected backend information.
- Selection failure when no eligible backend exists.

**Dependencies:**

- Backend Manager.
- Configuration Module.
- L4 TCP Proxy Handler.
- L7 HTTP Proxy Handler.

**Initial strategy:**

Round Robin.

**Selection granularity:**

- L4: Once per newly established proxied client connection.
- L7: Once per HTTP request.

**Out of responsibility:**

- Establishing backend TCP connections.
- Performing health checks.
- Maintaining the global backend inventory.

---

## 3.10 Backend Manager

**Purpose:**

Maintain backend server inventory, backend groups, and backend availability information.

**Responsibilities:**

- Store configured backend servers.
- Maintain backend groups.
- Maintain backend endpoint information.
- Track backend health state.
- Track eligibility for new traffic.
- Provide eligible backend information to the Load Balancer.
- Receive backend health-state changes.
- Expose backend information to other modules.

**Inputs:**

- Validated backend configuration.
- Health Checker updates.

**Outputs:**

- Backend inventory.
- Backend group information.
- Backend availability state.
- Eligible backend information.

**Dependencies:**

- Configuration Module.
- Health Checker.
- Load Balancer.

**Out of responsibility:**

- Selecting backends using a load-balancing algorithm.
- Performing active health probes.
- Forwarding client traffic.

**Initial scope:**

Backend inventory and availability tracking.

Backend connection pooling and reuse are excluded from the initial implementation.

---

## 3.11 Health Checker

**Purpose:**

Monitor backend availability through active health checks.

**Responsibilities:**

- Maintain health-check scheduling.
- Periodically initiate TCP health checks.
- Determine whether backend endpoints are reachable.
- Identify failed health checks.
- Identify backend recovery.
- Report health-state changes to the Backend Manager.

**Inputs:**

- Configured backend endpoints.
- Health-check intervals and timeout settings.

**Outputs:**

- Backend health-state updates.

**Dependencies:**

- Backend Manager.
- Configuration Module.
- Core I/O Engine or another appropriate asynchronous I/O mechanism, to be decided during detailed design.

**Out of responsibility:**

- Selecting backends for client traffic.
- Forwarding proxied traffic.
- Managing HTTP request processing.

**Initial scope:**

Active TCP health checks.

Passive failure detection will be considered later.

---

## 3.12 Observability Module

**Purpose:**

Provide visibility into NetRelay's runtime behavior.

**Responsibilities:**

- Record connection events.
- Record connection failures.
- Record backend selection.
- Record backend health changes.
- Record socket errors.
- Record timeout events.
- Track basic HTTP request and response statistics.
- Provide basic operational counters.

**Inputs:**

- Runtime events.
- Connection lifecycle information.
- Backend state changes.
- Protocol processing statistics.

**Outputs:**

- Logs.
- Basic counters.
- Diagnostic information.

**Dependencies:**

- Core I/O Engine.
- Connection Manager.
- L4 TCP Proxy Handler.
- L7 HTTP Proxy Handler.
- Backend Manager.
- Health Checker.

**Out of responsibility:**

- Controlling proxy traffic.
- Selecting backends.
- Managing connection lifecycles.

**Initial scope:**

Basic logging and counters.

---

# 4. Module Dependency Overview

The following describes the intended logical dependencies.

| Module | Main dependencies |
|---|---|
| Configuration | None at runtime initialization |
| Listener | Configuration, Core I/O, Connection Manager |
| Core I/O Engine | Event registration and dispatch interfaces |
| Connection Manager | Core I/O, Listener, Protocol Handlers |
| Common Connection Infrastructure | Connection Manager, Protocol Handlers |
| L4 Handler | Core I/O, Connection Manager, Load Balancer, Backend Manager |
| L7 Handler | Core I/O, Connection Manager, HTTP Parser, Load Balancer, Backend Manager |
| HTTP Parser | L7 Handler |
| Load Balancer | Backend Manager, Configuration |
| Backend Manager | Configuration, Health Checker |
| Health Checker | Configuration, Backend Manager, asynchronous I/O mechanism |
| Observability | Runtime modules through logging and reporting interfaces |

Dependencies represent logical interactions, not necessarily direct function calls.

The exact dependency direction and interface design will be established during component-level design.

# 5. Important Module Interaction Flows

## 5.1 Client Connection Acceptance

1. Configuration Module provides listener configuration.
2. Listener Module creates and registers listening sockets.
3. Core I/O Engine reports listener readiness.
4. Listener Module accepts the client connection.
5. Listener Module identifies the configured proxy mode.
6. Connection Manager creates and tracks the connection.
7. Connection Manager associates the appropriate protocol handler.
8. The relevant protocol handler begins connection processing.

## 5.2 L4 Backend Selection and Connection Establishment

1. L4 Handler receives a newly accepted client connection.
2. L4 Handler requests a backend selection.
3. Load Balancer queries Backend Manager.
4. Backend Manager provides eligible backend information.
5. Load Balancer selects a backend.
6. L4 Handler initiates a non-blocking backend connection.
7. Connection Manager tracks the client/backend relationship.
8. Core I/O Engine monitors the relevant sockets.

## 5.3 L4 Data Forwarding

1. Core I/O Engine reports socket readiness.
2. The event is routed to the L4 Handler.
3. L4 Handler receives available data.
4. Data is stored in the appropriate forwarding buffer.
5. Destination writability is monitored.
6. Pending data is transmitted.
7. Buffer progress is updated.
8. The same process operates in the reverse direction.

## 5.4 L7 HTTP Request Processing

1. L7 Handler receives client data.
2. Data is stored in the HTTP input buffer.
3. HTTP Parser processes available buffered data.
4. Parser identifies a complete HTTP request.
5. L7 Handler requests backend selection.
6. Load Balancer selects an eligible backend.
7. L7 Handler forwards the request.
8. Backend response is received.
9. HTTP response processing takes place.
10. The response is forwarded to the client.
11. If the client connection is persistent, the handler prepares for the next sequential request.

## 5.5 Backend Health Monitoring

1. Health Checker schedules a health check.
2. A TCP connection attempt is initiated.
3. The health-check result is evaluated.
4. Health Checker reports the result to Backend Manager.
5. Backend Manager updates backend availability.
6. Load Balancer uses the updated availability information for subsequent selections.

# 6. Shared Infrastructure and Protocol Separation

The architecture must distinguish between common infrastructure and protocol-specific functionality.

## Shared infrastructure

- Core I/O Engine.
- Connection Manager.
- Common Connection Infrastructure.
- Backend Manager.
- Load Balancer.
- Observability.

## Protocol-specific modules

**L4:**
- TCP Proxy Handler.
- TCP forwarding buffers.
- TCP half-close and forwarding state.

**L7:**
- HTTP Proxy Handler.
- HTTP Parser.
- HTTP request/response state.
- HTTP keep-alive state.

Both proxy modes must use the same event loop and common connection infrastructure without sharing protocol-specific semantics.

# 7. Initial Implementation Priority

The modules will be developed incrementally.

The initial implementation sequence is:

1. Project structure and build system.
2. Basic Linux socket infrastructure.
3. Listener Module.
4. Core I/O Engine.
5. Initial Connection Manager.
6. Basic L4 TCP Proxy Handler.
7. Bidirectional forwarding and buffering.
8. Partial I/O handling.
9. Backpressure and half-close.
10. Backend Manager.
11. Load Balancer.
12. TCP load balancing.
13. Health Checker.
14. HTTP Parser.
15. L7 HTTP Proxy Handler.
16. HTTP keep-alive.
17. HTTP request-level load balancing.
18. Observability improvements.

The exact implementation order may be refined during detailed design, provided architectural dependencies and correctness are preserved.

# 8. Future Module Extensions

The architecture should allow future capabilities without unnecessarily complicating the initial implementation.

Potential extensions include:

- Backend connection pool manager.
- HTTP caching subsystem.
- TLS termination subsystem.
- Runtime configuration manager.
- Advanced health monitoring.
- Additional load-balancing algorithms.
- Metrics exporter.
- Multi-worker runtime.
- eBPF-based observability.

These are future possibilities and are not part of the initial implementation.

# 9. Design Constraints

The following constraints apply across the architecture:

1. One process, one thread, and one shared event loop initially.
2. One shared epoll instance for L4 and L7.
3. Core I/O Engine must remain protocol-independent.
4. Protocol handlers own protocol-specific processing and buffering.
5. Connection Manager coordinates common connection lifecycle.
6. HTTP Parser must not perform socket I/O.
7. Load Balancer selects backends but does not establish connections.
8. Backend Manager maintains backend inventory and availability.
9. Health Checker reports health information but does not select backends.
10. Backend connection pooling and HTTP caching are excluded from the initial implementation.
11. Modules must communicate through clearly defined interfaces.
12. No unnecessary abstraction or module should be introduced without a concrete requirement.

# 10. Decisions Deferred to Component-Level Design

This document intentionally does not finalize the following decisions:

- Actual source-code directory and file organization.
- Exact C structures.
- Function signatures.
- Header-file dependencies.
- Memory ownership and allocation strategy.
- Connection identity and lookup mechanism.
- Event dispatch implementation.
- Buffer allocation and management.
- Socket ownership.
- Error propagation mechanism.
- Backend connection establishment interfaces.
- Health-check scheduling mechanism.
- HTTP parser implementation or library selection.
- Logging implementation.

These decisions will be made when the corresponding module is studied and designed.

# 11. Completion Criteria

The module breakdown is considered architecturally complete when:

- Every module has a clear responsibility.
- Module boundaries are understood.
- Dependencies are identified.
- Protocol-specific and shared responsibilities are separated.
- Communication flows are documented.
- Resource ownership can be established during detailed design.
- No unnecessary module duplication exists.

---

**End of Module Breakdown Document**