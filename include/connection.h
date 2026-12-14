#pragma once

#include "reader.h"
#include "state.h"
#include "writer.h"
#include <chrono>
#include <cstdint>

enum class HttpConnErrorCode : std::uint8_t {
    OK,
    CONNECTION_CLOSED,
};

enum class ConnectionPhase : std::uint8_t {
    READING_HEADERS,
    CONSUMING_BODY,
    PREPARING_RESPONSE,
    SENDING_RESPONSE,
};

class HttpConnection {
    HttpReader m_reader;
    HttpWriter m_writer;
    HttpState m_state;
    int m_socket_fd = -1;
    int m_web_root_fd = -1;
    std::chrono::time_point<std::chrono::steady_clock> m_timeout;
    ConnectionPhase m_phase = ConnectionPhase::READING_HEADERS;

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
    ConnectionPhase get_phase() const { return m_phase; }
    std::chrono::time_point<std::chrono::steady_clock> get_timeout() const { return m_timeout; }
    void update_timeout();
    bool active() const { return m_socket_fd != -1; }

    bool operator==(const HttpConnection &other) const;
    bool operator==(const int other) const;

    ~HttpConnection();
};
