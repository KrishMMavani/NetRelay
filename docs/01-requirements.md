# NetRelay — Requirements

**Document:** `01-requirements.md`  
**Project:** NetRelay  
**Status:** Initial Draft — Updated  
**Category:** Open-source Linux Networking Project

---

## 1. Overview

NetRelay is an event-driven reverse proxy and load-balancing system designed for Linux.

It operates between clients and backend servers, accepting incoming network connections and forwarding traffic to appropriate backend servers.

The system will support two primary proxying capabilities:

- **Layer 4 (L4):** TCP reverse proxying.
- **Layer 7 (L7):** HTTP reverse proxying.

NetRelay aims to provide a modular, scalable, reliable, and maintainable networking architecture while maintaining control over connection handling, traffic forwarding, and backend management.

## 2. Objectives

The primary objectives of NetRelay are:

1. Design and implement a TCP reverse proxy.
2. Design and implement an HTTP reverse proxy.
3. Support load balancing across multiple backend servers.
4. Manage client-side and server-side connections efficiently.
5. Handle concurrent connections reliably.
6. Implement backend health monitoring and health-aware traffic distribution.
7. Provide a maintainable architecture that allows additional networking capabilities in the future.

## 3. Functional Requirements

### 3.1 TCP Reverse Proxy (L4)

The system must:

- Accept incoming TCP connections from clients.
- Establish connections with selected backend servers.
- Forward data bidirectionally between clients and backend servers.
- Support multiple concurrent connections.
- Handle partial reads and writes.
- Handle connection closure and TCP half-close scenarios.
- Handle backend connection failures.
- Manage connection timeouts and resource cleanup.

### 3.2 HTTP Reverse Proxy (L7)

The system must:

- Accept HTTP requests from clients.
- Parse HTTP requests and identify relevant request information.
- Forward requests to selected backend servers.
- Receive and forward HTTP responses to clients.
- Support persistent HTTP connections using HTTP/1.1 keep-alive.
- Support multiple sequential HTTP requests over the same client connection.
- Handle HTTP headers and request/response lifecycle.
- Support HTTP-level routing and backend selection.

Initial HTTP protocol scope: HTTP/1.1.

### 3.3 Load Balancing

NetRelay must support load balancing for both TCP and HTTP traffic.

**TCP load balancing:**
- Select a backend when a new client connection is established.
- Distribute incoming connections across available backend servers.
- Avoid selecting unhealthy backends.

**HTTP load balancing:**
- Distribute HTTP requests across available backend servers.
- Support backend selection based on HTTP request processing.
- Account for persistent client connections and HTTP keep-alive.

Initial load-balancing strategy:
- Round Robin.

Additional strategies, such as Least Connections, can be introduced later.

### 3.4 Backend Management

The system must provide a mechanism to:

- Define multiple backend servers.
- Group backend servers into logical pools.
- Maintain backend connection information.
- Track backend availability.
- Select eligible backends for incoming traffic.

### 3.5 Backend Connection Management

The architecture must account for:

- Client-to-proxy connections.
- Proxy-to-backend connections.
- HTTP backend connection reuse.
- Backend connection lifecycle and ownership.
- Connection limits and idle connection management.

Backend connection reuse must be considered during architectural design.

**Implementation priority:** Basic HTTP proxying comes first. Backend connection pooling and reuse will be implemented in a later stage.

### 3.6 Health Monitoring

The system must eventually support:

- Active backend health checks.
- Passive failure detection.
- Healthy and unhealthy backend states.
- Recovery detection.
- Health-aware load balancing.

Initial implementation will focus on active TCP health checks.

### 3.7 Connection Management

The system must:

- Maintain client and backend connection state.
- Manage connection establishment and termination.
- Handle asynchronous socket events.
- Handle partial data transmission.
- Apply backpressure when one side cannot accept more data.
- Release resources when connections terminate.
- Handle exceptional network conditions.

## 4. Non-Functional Requirements

### 4.1 Performance

- Efficient handling of concurrent network connections.
- Minimize unnecessary memory copies and system calls where practical.
- Avoid blocking operations in the primary I/O processing path.
- Maintain predictable resource usage.

### 4.2 Scalability

- Support increasing numbers of concurrent connections.
- Allow future multi-worker or multi-threaded architecture.
- Support multiple backend servers and backend pools.

### 4.3 Reliability

- Handle client disconnections.
- Handle backend failures.
- Prevent resource leaks.
- Handle partial reads, partial writes, and socket errors correctly.
- Maintain connection-state consistency.

### 4.4 Maintainability

- Keep networking, protocol processing, backend management, and load balancing logically separated.
- Define clear responsibilities for individual components.
- Avoid unnecessary coupling between L4 and L7 processing.
- Document important architectural decisions.

### 4.5 Portability

- Initial development and testing target: Linux.
- Use Linux networking capabilities where they provide meaningful advantages.

## 5. Initial Technical Scope

| Area | Initial scope |
|---|---|
| Operating system | Linux |
| Programming language | C |
| L4 protocol | TCP |
| L7 protocol | HTTP/1.1 |
| I/O model | Non-blocking I/O |
| Event notification | epoll |
| Architecture | Single process, single event loop initially |
| Load balancing | Round Robin |
| Backend health checks | Active TCP checks |
| HTTP keep-alive | Supported |
| Backend connection reuse | Designed for; implemented later |
| Configuration | Static configuration initially |

These are initial technical directions. Detailed implementation choices will be documented separately.

## 6. Future Extensions

The architecture should leave room for the following capabilities:

- Additional load-balancing algorithms.
- Advanced backend health monitoring.
- HTTP response caching.
- Backend connection pooling and reuse.
- TLS termination.
- Runtime configuration updates.
- Metrics and observability.
- Multi-worker architecture.
- eBPF-based networking observability or other networking extensions.

HTTP caching must account for HTTP caching semantics, including freshness, cache directives, validation, and request-specific variations.

Caching is not part of the initial implementation.

## 7. Out of Scope for Initial Development

The following are explicitly excluded from the initial implementation:

- UDP proxying.
- HTTP/2 and HTTP/3.
- TLS termination.
- Distributed proxy clustering.
- Dynamic configuration APIs.
- eBPF integration.
- HTTP response caching.
- Backend connection pooling and reuse.

These exclusions may be revisited as the architecture evolves.

## 8. Design Principles

NetRelay development will follow these principles:

1. **Understand before implementing:** Each subsystem must have a clear design before implementation.
2. **Separation of concerns:** Connection handling, protocol processing, and traffic management should have well-defined responsibilities.
3. **Incremental development:** Implement and validate one subsystem at a time.
4. **Correctness first:** Connection lifecycle, data integrity, and failure handling are fundamental.
5. **Design for extension:** Future capabilities should be possible without unnecessarily complicating the initial implementation.
6. **Document decisions:** Important architectural choices and their trade-offs should be recorded.

## 9. Success Criteria

The initial implementation will be considered successful when it can:

- Accept TCP client connections.
- Forward TCP traffic bidirectionally to backend servers.
- Handle multiple concurrent connections.
- Handle partial reads and writes correctly.
- Recover cleanly from client and backend disconnections.
- Support multiple backend servers.
- Distribute traffic using the selected load-balancing strategy.
- Perform backend health checks.
- Proxy HTTP/1.1 requests and responses.
- Support HTTP keep-alive and multiple sequential requests over a client connection.
- Demonstrate correct behavior through automated tests and controlled load testing.

---

**End of Initial Requirements Draft**