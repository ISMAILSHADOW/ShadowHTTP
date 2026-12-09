#pragma once

#include "constants.h"
#include "state.h"
#include <cstddef>
#include <cstdint>
#include <string_view>

enum class HttpReaderErrorCode : std::uint8_t {
    OK,
    RECV_FAILED,
    HEADER_SIZE_TOO_LARGE,
    CONNECTION_CLOSED,
    SOCK_NOT_READY,
};

class HttpReader {
    char m_buf[READ_CHUNK_SIZE];
    char *m_cursor;
    size_t m_valid_bytes;
    int m_socket_fd;

    // Moves any leftover data from previous reads to the start of the buffer so the buffer always
    // points to the start of the section we're reading
    void align_buffer();
    bool read_headers_section(std::string_view &view);

  public:
    HttpReader();
    void reset(int socket);

    HttpReader(const HttpReader &other) = delete;
    HttpReader(HttpReader &&other) = delete;
    HttpReader &operator=(const HttpReader &) = delete;
    HttpReader &operator=(HttpReader &&) = delete;

    HttpReaderErrorCode read_until_headers_done(std::string_view &view);
    HttpReaderErrorCode consume_request_body(HttpState &state);
    bool has_data() { return m_valid_bytes > 0; }

    ~HttpReader();
};