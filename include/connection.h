#pragma once

#include "reader.h"
#include "state.h"
#include "writer.h"
#include <cstdint>

enum class HttpConnErrorCode : std::uint8_t {
    OK,
    ERROR_BUT_KEEP_ALIVE,
    CONNECTION_CLOSED,
};

enum class ConnectionPhase : std::uint8_t {
    READING_HEADERS,
    CONSUMING_BODY,
    PREPARING_RESPONSE,
    SENDING_RESPONSE,
};

class HttpConnection {
    HttpReader reader;
    HttpWriter writer;
    HttpState state;
    int m_socket_fd = -1;
    int m_web_root_fd = -1;
    ConnectionPhase phase = ConnectionPhase::READING_HEADERS;

  public:
    HttpConnection() = default;

    HttpConnection(const HttpConnection &other) = delete;
    HttpConnection(HttpConnection &&other) = delete;
    HttpConnection &operator=(const HttpConnection &) = delete;
    HttpConnection &operator=(HttpConnection &&) = delete;

    HttpConnErrorCode handle_request();
    void close_connection();
    void prepare_file_response();
    void reset(int socket, int web_root_fd);
    int get_socket_fd() const { return m_socket_fd; }
    bool active() const { return m_socket_fd != -1; }

    bool operator==(const HttpConnection &other) const;
    bool operator==(const int other) const;

    ~HttpConnection();
};
