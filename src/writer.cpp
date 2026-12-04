#include "writer.h"
#include "constants.h"
#include "log.h"
#include "state.h"
#include <charconv>
#include <chrono>
#include <cstring>
#include <format>
#include <string_view>
#include <sys/socket.h>
#include <unistd.h>

HttpWriterErrorCode HttpWriter::flush_buffer() {
    ssize_t total_sent = 0;
    while (total_sent < m_bytes_in_buf) {
        ssize_t bytes_sent =
            send(m_socket_fd, m_buf + total_sent, static_cast<size_t>(m_bytes_in_buf - total_sent), MSG_NOSIGNAL);
        if (bytes_sent == -1) {
            LOG_DEBUG("Failed to send() file: %s", strerror(errno));
            m_bytes_in_buf = 0;
            return HttpWriterErrorCode::FILE_SEND_FAILED;
        }

        total_sent += bytes_sent;
    }
    m_bytes_in_buf = 0;
    return HttpWriterErrorCode::OK;
}

HttpWriterErrorCode HttpWriter::send_file(int file_fd) {
    bool reading_from_file = true;
    while (reading_from_file) {
        ssize_t bytes_read =
            read(file_fd, m_buf + m_bytes_in_buf, WRITE_CHUNK_SIZE - static_cast<size_t>(m_bytes_in_buf));
        if (bytes_read == -1) {
            LOG_DEBUG("Failed to read() from file: %s", strerror(errno));
            m_bytes_in_buf = 0;
            return HttpWriterErrorCode::FILE_READ_FAILED;
        } else if (bytes_read == 0) {
            if (m_bytes_in_buf > 0) return flush_buffer();
            break;
        }
        m_bytes_in_buf += bytes_read;

        if (auto ret = flush_buffer(); ret != HttpWriterErrorCode::OK) return ret;
    }
    return HttpWriterErrorCode::OK;
}

HttpWriterErrorCode HttpWriter::write(std::string_view sv) {
    if (static_cast<size_t>(m_bytes_in_buf) + sv.size() > WRITE_CHUNK_SIZE) return HttpWriterErrorCode::WRITE_FAILED;

    memcpy(m_buf + m_bytes_in_buf, sv.data(), sv.size());
    m_bytes_in_buf += sv.size();
    return HttpWriterErrorCode::OK;
}

// HttpWriterErrorCode HttpWriter::write(int x) {
//     auto [ptr, ec] = std::to_chars(m_buf + m_bytes_in_buf, m_buf + WRITE_CHUNK_SIZE, x, 10);
//     if (ec != std::errc{}) return HttpWriterErrorCode::WRITE_FAILED;
//     m_bytes_in_buf += (ptr - (m_buf + m_bytes_in_buf));
//     return HttpWriterErrorCode::OK;
// }

// HttpWriterErrorCode HttpWriter::write(char c) {
//     if (m_bytes_in_buf + 1 > static_cast<ssize_t>(WRITE_CHUNK_SIZE)) return HttpWriterErrorCode::WRITE_FAILED;
//     m_buf[m_bytes_in_buf++] = c;
//     return HttpWriterErrorCode::OK;
// }

HttpWriterErrorCode HttpWriter::write_header(std::string_view key, std::string_view value) {
    // The plus 6 is 2 for ": " and 4 for the "\r\n\r\n" at the end of the response.
    if (static_cast<size_t>(m_bytes_in_buf) + key.size() + 2 + value.size() + 4 > WRITE_CHUNK_SIZE)
        return HttpWriterErrorCode::WRITE_FAILED;

    memcpy(m_buf + m_bytes_in_buf, key.data(), key.size());
    m_bytes_in_buf += key.size();
    m_buf[m_bytes_in_buf++] = ':';
    m_buf[m_bytes_in_buf++] = ' ';
    memcpy(m_buf + m_bytes_in_buf, value.data(), value.size());
    m_bytes_in_buf += value.size();

    m_buf[m_bytes_in_buf++] = '\r';
    m_buf[m_bytes_in_buf++] = '\n';

    return HttpWriterErrorCode::OK;
}

HttpWriterErrorCode HttpWriter::write_header(std::string_view key, ssize_t value) {
    if (static_cast<size_t>(m_bytes_in_buf) + key.size() + 2 + MAXIMUM_INT_DIGITS + 4 > WRITE_CHUNK_SIZE)
        return HttpWriterErrorCode::WRITE_FAILED;

    memcpy(m_buf + m_bytes_in_buf, key.data(), key.size());
    m_bytes_in_buf += key.size();
    m_buf[m_bytes_in_buf++] = ':';
    m_buf[m_bytes_in_buf++] = ' ';

    auto [ptr, ec] = std::to_chars(m_buf + m_bytes_in_buf, m_buf + WRITE_CHUNK_SIZE, value, 10);
    if (ec != std::errc{}) return HttpWriterErrorCode::WRITE_FAILED;
    m_bytes_in_buf += (ptr - (m_buf + m_bytes_in_buf));

    m_buf[m_bytes_in_buf++] = '\r';
    m_buf[m_bytes_in_buf++] = '\n';

    return HttpWriterErrorCode::OK;
}

HttpWriterErrorCode HttpWriter::write_status_line(HttpState &state) {
    const std::string_view ver = (state.req.version == HttpVersion::HTTP_1_0) ? "HTTP/1.0" : "HTTP/1.1";
    auto err = write_formatted("{} {} {}\r\n", ver, static_cast<int>(state.res.status_code),
                               to_reason_phrase(state.res.status_code));
    if (err != HttpWriterErrorCode::OK) {
        LOG_DEBUG("Somehow writing the response headers overflowed the response buffer! What the heck did I do?");
    }
    return err;
}

HttpWriterErrorCode HttpWriter::write_response_headers(HttpState &state) {
    const std::string_view conn_status = (state.conn_status == ConnectionStatus::KEEP_ALIVE) ? "keep-alive" : "close";
    const auto time = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());

    if (auto err = write_status_line(state); err != HttpWriterErrorCode::OK) return err;
    if (auto err = write_header("Content-Length", state.res.content_length); err != HttpWriterErrorCode::OK) return err;
    if (auto err = write_header("Connection", conn_status); err != HttpWriterErrorCode::OK) return err;
    if (auto err = write_formatted("Date: {:%a, %d %b %Y %T GMT}\r\n", time); err != HttpWriterErrorCode::OK)
        return err;

    if (state.res.status_code == HttpStatusCode::OK) {
        if (auto err = write_header("Content-Type", state.res.content_type); err != HttpWriterErrorCode::OK) return err;
    }

    if (state.res.status_code == HttpStatusCode::METHOD_NOT_ALLOWED) {
        // TODO: Let's make it dynamic later
        if (auto err = write_formatted("Allow: {}, {}\r\n", "GET", "HEAD"); err != HttpWriterErrorCode::OK) return err;
    }

    if (auto err = write("\r\n"); err != HttpWriterErrorCode::OK) return err;
    return HttpWriterErrorCode::OK;
}

HttpWriterErrorCode HttpWriter::send_response(HttpState &state) {
    HttpWriterErrorCode err;
    if (err = write_response_headers(state); err != HttpWriterErrorCode::OK) return err;

    if (state.res.status_code == HttpStatusCode::OK && state.req.method.type != HttpMethodEnum::HEAD) {
        if (state.res.file_fd != -1) return send_file(state.res.file_fd);
    }
    return flush_buffer();
}

void HttpWriter::reset(int socket) {
    m_socket_fd = socket;
    m_bytes_in_buf = 0;
}
