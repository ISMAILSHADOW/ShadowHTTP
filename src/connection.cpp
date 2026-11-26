#include "connection.h"
#include "log.h"
#include "parser.h"
#include "writer.h"
#include <cassert>
#include <fcntl.h>
#include <linux/openat2.h>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

HttpConnection::HttpConnection() : m_socket_fd{-1} {}

HttpConnErrorCode HttpConnection::parse_request() {
    std::string_view view;
    if (auto ret = reader.read_until_headers_done(view); ret != HttpReaderErrorCode::OK) {
        LOG_DEBUG("TcpConnection::receive() Error: %d", (int)ret);
        return HttpConnErrorCode::CONNECTION_CLOSED;
    }

    HttpParser parser(view);
    if (auto ret = parser.parse_request_line(state); ret != HttpParserErrorCode::OK) {
        LOG_DEBUG("Failed to parse request line: %d", (int)ret);
        return HttpConnErrorCode::CONNECTION_CLOSED;
    }

    if (auto ret = parser.parse_headers(state); ret != HttpParserErrorCode::OK) {
        LOG_DEBUG("Failed to parse request headers: %d", (int)ret);
        return HttpConnErrorCode::CONNECTION_CLOSED;
    }

    return HttpConnErrorCode::OK;
}

HttpConnErrorCode HttpConnection::send_response() {
    if (writer.open_file(state) != HttpWriterErrorCode::OK) {
        return HttpConnErrorCode::ERROR_BUT_KEEP_ALIVE;
    }

    if (writer.get_file_size(state) != HttpWriterErrorCode::OK) {
        return HttpConnErrorCode::CONNECTION_CLOSED;
    }

    if (writer.write_response_headers(state) != HttpWriterErrorCode::OK) {
        return HttpConnErrorCode::CONNECTION_CLOSED;
    }

    if (writer.send_file() != HttpWriterErrorCode::OK) {
        return HttpConnErrorCode::CONNECTION_CLOSED;
    }

    return HttpConnErrorCode::OK;
}

HttpConnErrorCode HttpConnection::receive() {
    if (auto ret = parse_request(); ret != HttpConnErrorCode::OK) return ret;
    if (auto ret = send_response(); ret != HttpConnErrorCode::OK) return ret;
    writer.reset(m_socket_fd);
    return HttpConnErrorCode::OK;
}

bool HttpConnection::operator==(const HttpConnection &other) const { return m_socket_fd == other.m_socket_fd; }
bool HttpConnection::operator==(const int other) const { return m_socket_fd == other; }

void HttpConnection::reset(int socket) {
    if (m_socket_fd != -1) close(m_socket_fd);
    m_socket_fd = socket;
    reader.reset(socket);
    writer.reset(socket);
    state.reset();
}

HttpConnection::~HttpConnection() {
    if (m_socket_fd != -1) close(m_socket_fd);
}
