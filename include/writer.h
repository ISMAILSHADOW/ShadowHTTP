#pragma once

#include "constants.h"
#include "state.h"
#include <chrono>
#include <cstdint>
#include <format>
#include <string_view>
#include <unistd.h>
#include <utility>

enum class HttpWriterErrorCode : std::uint8_t {
    OK,
    FILE_OPEN_FAILED,
    FILE_READ_FAILED,
    FILE_SEND_FAILED,
    FILE_GET_SIZE_FAILED,
    WRITING_HEADERS_FAILED,
    WRITE_FAILED,
};

class HttpWriter {
    char m_buf[WRITE_CHUNK_SIZE];
    ssize_t m_bytes_in_buf = 0;
    int m_socket_fd = -1;

    // Flushes the buffer to the socket in a blocking manner until empty
    HttpWriterErrorCode flush_buffer();
    HttpWriterErrorCode send_file(int file_fd);
    HttpWriterErrorCode write(std::string_view);
    // HttpWriterErrorCode write(int);
    // HttpWriterErrorCode write(char);
    HttpWriterErrorCode write_status_line(HttpState &state);
    HttpWriterErrorCode write_response_headers(HttpState &state);
    HttpWriterErrorCode write_header(std::string_view key, std::string_view value);
    HttpWriterErrorCode write_header(std::string_view key, ssize_t);

    template <typename... T>
    HttpWriterErrorCode write_formatted(std::format_string<T...> format, T &&...args) {
        auto res = std::format_to_n(m_buf + m_bytes_in_buf, (ssize_t)WRITE_CHUNK_SIZE - m_bytes_in_buf, format,
                                    std::forward<T>(args)...);

        if (m_bytes_in_buf + res.size + 2 > static_cast<ssize_t>(WRITE_CHUNK_SIZE))
            return HttpWriterErrorCode::WRITING_HEADERS_FAILED;

        m_bytes_in_buf += res.size;

        return HttpWriterErrorCode::OK;
    }

  public:
    HttpWriter() = default;

    HttpWriter(const HttpWriter &other) = delete;
    HttpWriter(HttpWriter &&other) = delete;
    HttpWriter &operator=(const HttpWriter &) = delete;
    HttpWriter &operator=(HttpWriter &&) = delete;

    HttpWriterErrorCode send_response(HttpState &state);
    void reset(int socket);
};