#pragma once

#include "constants.h"
#include <string_view>
#include <unistd.h>

enum class HttpReaderErrorCode : std::uint8_t {
    OK,
    RECV_FAILED,
    HEADER_SIZE_TOO_LARGE,
    CONNECTION_CLOSED,
};

class HttpReader {
    char m_buf[READ_CHUNK_SIZE];
    char *m_cursor;
    size_t m_valid_bytes;
    int m_socket_fd;

  public:
    HttpReader();
    void reset(int socket);

    HttpReader(const HttpReader &other) = delete;
    HttpReader(HttpReader &&other) = delete;
    HttpReader &operator=(const HttpReader &) = delete;
    HttpReader &operator=(HttpReader &&) = delete;

    HttpReaderErrorCode read_until_headers_done(std::string_view &view);

    // Moves any leftover data from previous reads to the start of the buffer so the buffer always
    // points to the start of the section we're reading
    void align_buffer();

    ~HttpReader();
};