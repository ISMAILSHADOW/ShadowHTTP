# ShadowHTTP (In Development)

A high-performance, bare-metal HTTP web server written from scratch in C++. 

This project is an exploration of low-level systems programming, Linux TCP/IP networking, and memory-safe architecture without relying on high-level frameworks or bloated abstractions. It is built directly on top of POSIX sockets and raw system calls.

The core focus of this server is predictable performance and low memory overhead: it uses a non-blocking `epoll` event loop and a pre-allocated connection pool allocated once at startup with zero per-request dynamic memory allocations, with multithreading planned next.

## Current Features
- Non-blocking TCP Socket wrapper (IPv4/IPv6 resolution, `SOCK_NONBLOCK` on listener/accepted sockets, `TCP_NODELAY`).
- Non-blocking `epoll` event loop (`EPOLLONESHOT` with explicit `READING_HEADERS` / `CONSUMING_BODY` / `PREPARING_RESPONSE` / `SENDING_RESPONSE` connection states), `1,000`-slot connection pool (`std::unique_ptr<HttpConnection[]>` allocated once at startup), and periodic `5s` idle connection timeout sweep.
- Zero-Copy HTTP Parser and chunked response writer utilizing fixed 16KB buffers per slot to process network streams, detect `\r\n\r\n` boundaries, drain `Content-Length` bodies, and handle HTTP/1.0 and HTTP/1.1 `keep-alive` and `close` connections without per-request heap allocations.
- Static file serving (`GET`, `HEAD`) constrained to the configured web root with Linux `openat2` (`RESOLVE_IN_ROOT`, `O_NOFOLLOW`), extension-based `Content-Type` headers, and HTTP error responses (`400`, `404`, `405`, `411`, `413`, `414`, `431`, `500`, `501`).
- No external libraries to install (uses C++20 Standard Library, Linux/POSIX APIs, and a vendored Boost.URL subset extracted with `bcp`).

## Roadmap / Known Issues
- Add sanitizer builds (ASan/UBSan/TSan), automated tests, and thread-safe leveled logging.
- Add a multithreaded worker pool and task queue to decouple request processing across CPU cores.

## Building and Running

### Requirements
- Linux kernel `>= 5.6` (required for `openat2`)
- `glibc >= 2.43` (required for `<fcntl.h>`'s `openat2()` wrapper declaration)
- C++20 compiler (`clang++` or `g++`; `build.py` checks `clang++` first, then falls back to `g++`)
- Python `3.12+` (used by `build.py`)

Compiled with `clang++` or `g++` (`-std=c++20`, `-Wall`, `-Wextra`, `-Wconversion`, `-Wsign-conversion`, `-Wpedantic`, `-Werror`, `-fno-exceptions`). Supports `release` (`-O3 -flto -DNDEBUG`, default) and `debug` (`-g -O0`) builds.

```bash
# Clone the repository
git clone https://github.com/ISMAILSHADOW/ShadowHTTP.git
cd ShadowHTTP

# Build the server (defaults to 'release'; pass 'debug' or 'd' for debug mode)
python3 build.py release

# Optionally select a specific compiler (-c / --compiler)
python3 build.py debug --compiler g++

# Run the server (or ./build/bin/debug for debug builds; listens on 127.0.0.1:8080)
./build/bin/release /<path-to-web-root-directory>/
```
