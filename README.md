# MiniKV-WebServer

![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg)
![Build](https://img.shields.io/badge/Build-CMake%203.16%2B-064F8C.svg)
![Platform](https://img.shields.io/badge/Platform-Linux%20epoll%20%7C%20macOS%20poll-lightgrey.svg)
![Sanitizers](https://img.shields.io/badge/ASan%20%2B%20UBSan-Passed-brightgreen.svg)

A lightweight, high-concurrency **C++17 HTTP/1.1 + In-Memory KV Server** built from scratch without third-party networking frameworks. Designed around a **Reactor (`epoll` / `poll`) event loop**, **fixed-size thread pool**, **Muduo-style non-blocking I/O buffer**, and **16-shard `shared_mutex` KV store**.

---

## Core Architecture

```text
                        ┌─────────────────────────────────────────┐
                        │           Main Reactor Thread           │
   TCP Clients ────────▶│  EventLoop (epoll on Linux / poll macOS)│
                        │    ├── Acceptor (non-blocking accept)   │
                        │    ├── TcpConnection (input/output buf) │
                        │    └── HttpParser (incremental FSM)     │
                        └───────────┬──────────────────▲──────────┘
                                    │ post(req)        │ runInLoop + wakeup
                                    ▼                  │ (eventfd / pipe)
                        ┌──────────────────────────────┴──────────┐
                        │           Worker ThreadPool (N)         │
                        │    └── KvStore (16 shards, shared_mutex,│
                        │                 lazy TTL expiration)    │
                        └─────────────────────────────────────────┘
```

### Key Engineering Highlights
- **RAII File Descriptor Management (`UniqueFd`)**: Move-only POSIX fd wrapper eliminating fd leaks and double-close bugs.
- **Muduo-Style `Buffer`**: Tri-region layout (`prependable | readable | writable`) with `O(1)` header prepending, internal front-space compaction, and scatter-gather `readv` using a 64 KB stack buffer to prevent per-connection memory bloat.
- **Reactor (`EventLoop` + `Poller` + `Channel`)**:
  - Uses Linux `epoll` (`EPOLL_CLOEXEC`) + `eventfd` on Linux (`#ifdef __linux__`), with a POSIX `poll` + `pipe` backend on macOS for seamless local development.
  - `Channel::tie(std::weak_ptr)` prevents use-after-free when a connection closes mid-callback.
- **Sharded Thread-Safe KV Store (`KvStore`)**: 16 hash shards protected by `std::shared_mutex` (concurrent reads, exclusive writes) with lazy TTL expiration.
- **Incremental `HttpParser`**: State-machine parser handling TCP sticky/partial packets and HTTP/1.1 `Keep-Alive` connection reuse.

---

## Project Structure

```text
MiniKV-WebServer/
├── apps/
│   └── main.cpp                 # Server entry point (port, worker threads, signal handling)
├── include/
│   ├── base/ThreadPool.h        # Fixed-size thread pool with future & graceful shutdown
│   ├── http/{HttpParser,HttpServer}.h
│   ├── kv/KvStore.h             # 16-shard shared_mutex KV store with TTL
│   └── net/                     # UniqueFd, Buffer, SocketOps, Channel, Poller, EventLoop, TcpServer
├── src/                         # Implementation files (incl. EpollPoller.cpp & PollPoller.cpp)
├── tests/                       # Unit & end-to-end tests (ASan + UBSan clean)
├── CMakeLists.txt
└── Dockerfile                   # Ubuntu 24.04 + GCC/CMake/Ninja/GDB/Valgrind/wrk
```

---

## HTTP / KV API

| Method | Endpoint | Description |
| :--- | :--- | :--- |
| `GET` | `/health` | Health check & current key count (`{"status":"ok","keys":N}`) |
| `POST` / `PUT` | `/kv?key=<k>[&ttl_ms=<ms>]` | Store request body as value for `<k>` (optional TTL in ms) |
| `GET` | `/kv?key=<k>` | Retrieve value for `<k>` (`200 OK` or `404 Not Found`) |
| `DELETE` | `/kv?key=<k>` | Delete `<k>` |

---

## Build & Run

### Option 1: Docker (Ubuntu 24.04 + Linux `epoll`)
```bash
docker build -t minikv-webserver .
docker run --rm -it -p 8080:8080 -v "$PWD":/work minikv-webserver bash -c "
  cmake -B build-linux -G Ninja &&
  cmake --build build-linux &&
  ctest --test-dir build-linux --output-on-failure &&
  ./build-linux/kv_server 8080 4
"
```

### Option 2: Local CMake (macOS / Linux)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/kv_server 8080 4
```

### Quick Smoke Test
```bash
curl -X POST "http://127.0.0.1:8080/kv?key=lang" -d "C++17"
curl "http://127.0.0.1:8080/kv?key=lang"
curl "http://127.0.0.1:8080/health"
curl -X DELETE "http://127.0.0.1:8080/kv?key=lang"
```

---

## Unit & Integration Tests

All 5 test suites compile cleanly with `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion` and pass under AddressSanitizer + UndefinedBehaviorSanitizer (`-fsanitize=address,undefined`):

- `test_unique_fd`: RAII scope cleanup, move semantics, `release`/`reset`, self-move safety
- `test_buffer`: append/retrieve, internal compaction, `prepend`, `findCRLF`, `readv`/`write` over `pipe`
- `test_thread_pool`: `submit`/`future` correctness, concurrent `post`, graceful shutdown
- `test_kv_store`: CRUD, TTL expiration, multi-threaded concurrent reads/writes across shards
- `test_http_kv_e2e`: Real loopback TCP end-to-end `POST` / `GET` / `DELETE` / `/health` verification

---

## Benchmark

Measured locally on Apple Silicon (`arm64`, macOS, `clang++ -O2 -DNDEBUG`) with **4 worker threads**, **64 concurrent HTTP/1.1 Keep-Alive connections**, **20,000 requests** via ApacheBench (`ab`):

```bash
./build/kv_server_rel 18080 4
ab -n 20000 -c 64 -k "http://127.0.0.1:18080/kv?key=bench"
ab -n 20000 -c 64 -k "http://127.0.0.1:18080/health"
```

| Endpoint | Concurrency | Requests | Failed | Throughput (QPS) | Mean Latency |
| :--- | :---: | :---: | :---: | :---: | :---: |
| `GET /kv?key=bench` | 64 | 20,000 | 0 | **201,472.77 req/s** | **0.318 ms** |
| `GET /health` | 64 | 20,000 | 0 | **244,914.95 req/s** | **0.261 ms** |
