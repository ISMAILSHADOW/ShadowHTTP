# ShadowHTTP (In Development)

A high-performance, bare-metal HTTP web server written from scratch in C++. 

This project is an exploration of low-level systems programming, Linux TCP/IP networking, and memory-safe architecture without relying on high-level frameworks or bloated abstractions. It is built directly on top of POSIX sockets and raw system calls.

The core focus of this server is performance and low memory footprint achieved by avoiding the use of dynamic memory allocation and in the future will add multithreading and use an epoll based event loop.

## Current Features
- TCP Socket wrapper (IPv4/IPv6 resolution).
- Zero-Copy HTTP Parser utilizing a 16KB flat buffer to process network streams, detect `\r\n\r\n` boundaries, drain `Content-Length` bodies, and handle HTTP/1.1 `keep-alive` and `close` connections without heap allocations.
- Static file serving (`GET`, `HEAD`) constrained to the configured web root with Linux `openat2` (`RESOLVE_IN_ROOT`, `O_NOFOLLOW`), extension-based `Content-Type` headers, and HTTP error responses (`400`, `404`, `405`, `411`, `413`, `414`, `431`, `500`, `501`).
- No external libraries to install (uses C++20 Standard Library, Linux/POSIX APIs, and a vendored Boost.URL subset extracted with `bcp`).

## Roadmap / Known Issues
- Migrate from blocking `accept()` and `recv()` to an `epoll` based event loop for concurrent connection handling.
- Add a multithreaded worker pool and task queue to decouple connection handling from request processing.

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
