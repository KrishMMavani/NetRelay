# xlb

A Linux load-balancing project exploring two traffic-processing
approaches: a userspace TCP proxy and an XDP/eBPF Layer 4 load balancer.

## Goals

- Understand Linux TCP socket programming.
- Implement a non-blocking TCP proxy in C.
- Explore epoll-driven connection management.
- Implement XDP packet processing using eBPF.
- Investigate backend selection and flow affinity.
- Measure performance and validate correctness.

## Development status

Early development. Architecture and implementation are evolving.

## Components

- `src/proxy/` - Userspace TCP proxy
- `src/config/` - Backend and runtime configuration
- `src/metrics/` - Metrics and observability
- `src/xdp/` - XDP/eBPF data path
- `src/ctl/` - Userspace control plane
- `tests/` - Automated tests
- `bench/` - Benchmarking tools and results
- `docs/` - Architecture and design documentation
