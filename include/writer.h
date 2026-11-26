#pragma once

#include "constants.h"
#include "state.h"
#include <string_view>
#include <unistd.h>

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
    ssize_t m_bytes_in_buf;
    int m_file_fd;
    int m_socket_fd;

  public:
    HttpWriter();
    void reset(int socket);

    HttpWriter(const HttpWriter &other) = delete;
    HttpWriter(HttpWriter &&other) = delete;
    HttpWriter &operator=(const HttpWriter &) = delete;
    HttpWriter &operator=(HttpWriter &&) = delete;

    HttpWriterErrorCode open_file(HttpState &state);
    HttpWriterErrorCode get_file_size(HttpState &state);
    HttpWriterErrorCode send_file();
    HttpWriterErrorCode write(std::string_view);
    HttpWriterErrorCode write(int);
    HttpWriterErrorCode write(char);
    HttpWriterErrorCode write_response_headers(HttpState &state);
    HttpWriterErrorCode write_header(std::string_view key, std::string_view value);
    HttpWriterErrorCode write_header(std::string_view key, int);

    ~HttpWriter();
};