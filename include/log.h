#pragma once

#ifndef NDEBUG
#define LOG_DEBUG(fmt, ...)                                                                                            \
    do {                                                                                                               \
        std::fprintf(stderr, "[DEBUG] %s:%d (%s): " fmt "\n", __FILE__, __LINE__,                                      \
                     __func__ __VA_OPT__(, ) __VA_ARGS__);                                                             \
    } while (0)

#define UNUSED(x) ((void)(x))
#else
#define LOG_DEBUG(fmt, ...) ((void)0)
#endif

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <source_location>

[[noreturn]] inline void unimplemented(const char *msg = "",
                                       const std::source_location loc = std::source_location::current()) {
    std::cerr << "Unimplemented: " << loc.function_name() << " (" << loc.file_name() << ":" << loc.line() << ")";
    if (msg && msg[0] != '\0') {
        std::cerr << " - " << msg;
    }
    std::cerr << std::endl;
    std::abort();
}
