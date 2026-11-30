#pragma once

#include "reader.h"
#include "state.h"
#include "writer.h"
#include <cstdint>
#include <sys/types.h>

enum class HttpConnErrorCode : std::uint8_t {
    OK,
    ERROR_BUT_KEEP_ALIVE,
    CONNECTION_CLOSED,
};

class HttpConnection {
    HttpReader reader;
    HttpWriter writer;
    HttpState state;
    int m_socket_fd;

  public:
    HttpConnection();

    HttpConnection(const HttpConnection &other) = delete;
    HttpConnection(HttpConnection &&other) = delete;
    HttpConnection &operator=(const HttpConnection &) = delete;
    HttpConnection &operator=(HttpConnection &&) = delete;

    HttpConnErrorCode handle_request();
    HttpConnErrorCode parse_request();
    HttpConnErrorCode send_response();
    void close_connection();
    void prepare_file_response();
    void reset(int socket);

    bool operator==(const HttpConnection &other) const;
    bool operator==(const int other) const;

    ~HttpConnection();
};
