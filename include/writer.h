#pragma once

#include "constants.h"
#include "state.h"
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
    SOCK_NOT_READY,
};

class HttpWriter {
    char m_buf[WRITE_CHUNK_SIZE];
    char *m_cursor = m_buf;
    size_t m_valid_bytes = 0;
    int m_socket_fd = -1;

    void align_buffer();
    // Flushes the buffer to the socket in a blocking manner until empty
    HttpWriterErrorCode flush_buffer();
    HttpWriterErrorCode send_file(int file_fd);
    HttpWriterErrorCode write(std::string_view);
    // HttpWriterErrorCode write(int);
    // HttpWriterErrorCode write(char);
    HttpWriterErrorCode write_status_line(HttpState &state);
    HttpWriterErrorCode write_header(std::string_view key, std::string_view value);
    HttpWriterErrorCode write_header(std::string_view key, ssize_t);

    template <typename... T>
    HttpWriterErrorCode write_formatted(std::format_string<T...> format, T &&...args) {
        auto res = std::format_to_n(m_buf + m_valid_bytes, static_cast<ssize_t>(WRITE_CHUNK_SIZE - m_valid_bytes),
                                    format, std::forward<T>(args)...);

        if (m_valid_bytes + static_cast<size_t>(res.size) + 2 > WRITE_CHUNK_SIZE)
            return HttpWriterErrorCode::WRITING_HEADERS_FAILED;

        m_valid_bytes += static_cast<size_t>(res.size);

        return HttpWriterErrorCode::OK;
    }

  public:
    HttpWriter() = default;

    HttpWriter(const HttpWriter &other) = delete;
    HttpWriter(HttpWriter &&other) = delete;
    HttpWriter &operator=(const HttpWriter &) = delete;
    HttpWriter &operator=(HttpWriter &&) = delete;

    HttpWriterErrorCode send_response(HttpState &state);
    HttpWriterErrorCode write_response_headers(HttpState &state);
    void reset(int socket);
};