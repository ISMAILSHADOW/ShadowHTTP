#include "connection.h"
#include "constants.h"
#include "log.h"
#include "parser.h"
#include "reader.h"
#include "state.h"
#include "writer.h"
#include <cassert>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <linux/openat2.h>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

static int open_file(const char *path, int web_root_fd) {
    struct open_how how = {
        .flags = O_RDONLY | O_NOFOLLOW,
        .mode = 0,
        .resolve = RESOLVE_IN_ROOT,
    };

    int file_fd = openat2(web_root_fd, path, &how, sizeof(struct open_how));
    if (file_fd == -1) LOG_DEBUG("Failed to open file: %s %s", path, strerror(errno));

    return file_fd;
}

static bool get_file_stat(int file_fd, struct stat &stat) {
    if (file_fd == -1) return false;

    if (fstat(file_fd, &stat) == -1) {
        LOG_DEBUG("fstat() failed: %s", strerror(errno));
        return false;
    }

    return true;
}

static ssize_t get_file_size(struct stat &stat) { return stat.st_size; }

static bool is_regular_file(struct stat &stat) { return S_ISREG(stat.st_mode); }

static HttpStatusCode map_reader_error(HttpReaderErrorCode err) {
    switch (err) {
        case HttpReaderErrorCode::HEADER_SIZE_TOO_LARGE: return HttpStatusCode::REQUEST_HEADER_FIELDS_TOO_LARGE;
        default: return HttpStatusCode::INVALID_STATE;
    }
}

static HttpStatusCode map_parser_error(HttpParserErrorCode err) {
    switch (err) {
        case HttpParserErrorCode::BAD_REQUEST: return HttpStatusCode::BAD_REQUEST;
        case HttpParserErrorCode::INVALID_METHOD: return HttpStatusCode::NOT_IMPLEMENTED;
        case HttpParserErrorCode::NOT_IMPLEMENTED: return HttpStatusCode::NOT_IMPLEMENTED;
        case HttpParserErrorCode::UNSUPPORTED_VERSION: return HttpStatusCode::HTTP_VERSION_NOT_SUPPORTED;
        case HttpParserErrorCode::METHOD_NOT_ALLOWED: return HttpStatusCode::METHOD_NOT_ALLOWED;
        case HttpParserErrorCode::LENGTH_REQUIRED: return HttpStatusCode::LENGTH_REQUIRED;
        case HttpParserErrorCode::URI_TOO_LONG: return HttpStatusCode::URI_TOO_LONG;
        case HttpParserErrorCode::CONTENT_TOO_LARGE: return HttpStatusCode::CONTENT_TOO_LARGE;
        default: return HttpStatusCode::INVALID_STATE;
    }
}

void HttpConnection::prepare_file_response() {
    int file_fd;
    if (m_state.req.decode_path_view == "/") {
        m_state.req.decode_path_view = "index.html";
        file_fd = open_file("index.html", m_web_root_fd);
    } else
        file_fd = open_file(m_state.req.decoded_path, m_web_root_fd);

    m_state.res.set_file_fd(file_fd);

    if (file_fd == -1) {
        m_state.res.status_code = HttpStatusCode::NOT_FOUND;
        return;
    }

    struct stat stat;
    if (!get_file_stat(file_fd, stat)) {
        m_state.res.status_code = HttpStatusCode::INTERNAL_SERVER_ERROR;
        m_state.res.close_open_file();
        return;
    }

    if (!is_regular_file(stat)) {
        m_state.res.status_code = HttpStatusCode::NOT_FOUND;
        m_state.res.close_open_file();
        return;
    }

    m_state.res.set_content_type(m_state.req.decode_path_view);

    m_state.res.content_length = get_file_size(stat);
}

HttpConnErrorCode HttpConnection::handle_request() {
    while (true) {
        switch (m_phase) {
            case ConnectionPhase::READING_HEADERS:
                {
                    std::string_view view;
                    if (auto ret = m_reader.read_until_headers_done(view); ret != HttpReaderErrorCode::OK) {
                        if (ret == HttpReaderErrorCode::SOCK_NOT_READY) return HttpConnErrorCode::OK;

                        if (ret != HttpReaderErrorCode::CONNECTION_CLOSED) {
                            LOG_DEBUG("Failed to read headers: %d", (int)ret);
                        }

                        if (ret == HttpReaderErrorCode::HEADER_SIZE_TOO_LARGE) {
                            m_state.res.status_code = map_reader_error(ret);
                            m_state.conn_status = ConnectionStatus::CLOSE;
                            m_phase = ConnectionPhase::PREPARING_RESPONSE;
                            break;
                        }

                        return HttpConnErrorCode::CONNECTION_CLOSED;
                    }

                    // Remember that after parsing, anything in the read buffer should be free to override.
                    HttpParser parser(view);
                    HttpParserErrorCode parse_err;
                    parse_err = parser.parse_request_line(m_state);

                    if (parse_err == HttpParserErrorCode::OK) {
                        parse_err = parser.parse_headers(m_state);
                    }

                    if (parse_err != HttpParserErrorCode::OK) {
                        LOG_DEBUG("Failed to parse request: %d", (int)parse_err);
                        m_state.res.status_code = map_parser_error(parse_err);
                        m_state.conn_status = ConnectionStatus::CLOSE;
                        m_phase = ConnectionPhase::PREPARING_RESPONSE;
                    } else {
                        m_phase = ConnectionPhase::CONSUMING_BODY;
                    }

                    break;
                }
            case ConnectionPhase::CONSUMING_BODY:
                {
                    if (auto ret = m_reader.consume_request_body(m_state); ret != HttpReaderErrorCode::OK) {
                        if (ret == HttpReaderErrorCode::SOCK_NOT_READY) return HttpConnErrorCode::OK;

                        LOG_DEBUG("Failed to consume request body: %d", (int)ret);
                        return HttpConnErrorCode::CONNECTION_CLOSED;
                    }
                    m_phase = ConnectionPhase::PREPARING_RESPONSE;
                    break;
                }
            case ConnectionPhase::PREPARING_RESPONSE:
                {
                    if (m_state.res.status_code == HttpStatusCode::OK) prepare_file_response();

                    if (m_writer.write_response_headers(m_state) != HttpWriterErrorCode::OK)
                        return HttpConnErrorCode::CONNECTION_CLOSED;

                    m_phase = ConnectionPhase::SENDING_RESPONSE;
                    break;
                }
            case ConnectionPhase::SENDING_RESPONSE:
                {
                    if (auto ret = m_writer.send_response(m_state); ret != HttpWriterErrorCode::OK) {
                        if (ret == HttpWriterErrorCode::SOCK_NOT_READY) return HttpConnErrorCode::OK;
                        return HttpConnErrorCode::CONNECTION_CLOSED;
                    }

                    if (m_state.conn_status == ConnectionStatus::CLOSE) return HttpConnErrorCode::CONNECTION_CLOSED;

                    m_writer.reset(m_socket_fd);
                    m_state.reset();
                    m_phase = ConnectionPhase::READING_HEADERS;

                    // If there were more than one request pipelined epoll_wait may not return again
                    // So it's better to handle all requests in the buffer at once.
                    if (m_reader.has_data()) continue;

                    return HttpConnErrorCode::OK;
                }
        }
    }
}

bool HttpConnection::operator==(const HttpConnection &other) const { return m_socket_fd == other.m_socket_fd; }
bool HttpConnection::operator==(const int other) const { return m_socket_fd == other; }

void HttpConnection::update_timeout() { m_timeout = std::chrono::steady_clock::now() + IDLE_TIMEOUT; }

void HttpConnection::reset(int socket, int web_root_fd) {
    assert(socket >= 0 && web_root_fd >= 0);
    if (m_socket_fd != -1) close(m_socket_fd);
    m_socket_fd = socket;
    m_web_root_fd = web_root_fd;
    m_phase = ConnectionPhase::READING_HEADERS;
    m_reader.reset(socket);
    m_writer.reset(socket);
    m_state.reset();
    update_timeout();
}

void HttpConnection::close_connection() {
    if (m_socket_fd != -1) close(m_socket_fd);
    m_socket_fd = -1;
    m_web_root_fd = -1;
    m_phase = ConnectionPhase::READING_HEADERS;
    m_state.reset();
}

HttpConnection::~HttpConnection() {
    if (m_socket_fd != -1) close(m_socket_fd);
    // The connection doesn't own m_web_root_fd so it shouldn't close it.
}
