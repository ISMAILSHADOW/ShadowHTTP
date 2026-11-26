#include "writer.h"
#include "constants.h"
#include "log.h"
#include "state.h"
#include <charconv>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <format>
#include <string_view>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

HttpWriter::HttpWriter() : m_file_fd(-1), m_socket_fd(-1) {}

HttpWriterErrorCode HttpWriter::open_file(HttpState &state) {
    struct open_how how = {
        .flags = O_RDONLY | O_NOFOLLOW,
        .mode = 0,
        .resolve = RESOLVE_IN_ROOT,
    };

    if (m_file_fd = openat2(GS.web_root_fd, state.decoded_path, &how, sizeof(struct open_how)); m_file_fd == -1) {
        LOG_DEBUG("Failed to open file: %s %s", state.decoded_path, strerror(errno));
        return HttpWriterErrorCode::FILE_OPEN_FAILED;
    }
    return HttpWriterErrorCode::OK;
}

HttpWriterErrorCode HttpWriter::send_file() {
    bool reading_from_file = true;
    while (reading_from_file) {
        ssize_t bytes_read =
            read(m_file_fd, m_buf + m_bytes_in_buf, WRITE_CHUNK_SIZE - static_cast<size_t>(m_bytes_in_buf));
        m_bytes_in_buf += bytes_read;
        if (bytes_read == -1) {
            LOG_DEBUG("Failed to read() from file: %s", strerror(errno));
            m_bytes_in_buf = 0;
            return HttpWriterErrorCode::FILE_READ_FAILED;
        } else if (bytes_read == 0) {
            m_bytes_in_buf = 0;
            break;
        }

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
    }
    return HttpWriterErrorCode::OK;
}

HttpWriterErrorCode HttpWriter::get_file_size(HttpState &state) {
    if (m_file_fd == -1) return HttpWriterErrorCode::FILE_OPEN_FAILED;
    struct stat sb;

    if (int ret = fstat(m_file_fd, &sb); ret == -1) {
        LOG_DEBUG("fstat() failed: %s", strerror(errno));
        return HttpWriterErrorCode::FILE_GET_SIZE_FAILED;
    }

    if ((sb.st_mode & S_IFMT) != S_IFREG) return HttpWriterErrorCode::FILE_OPEN_FAILED;
    state.m_resp_content_length = static_cast<int>(sb.st_size);
    return HttpWriterErrorCode::OK;
}

HttpWriterErrorCode HttpWriter::write(std::string_view sv) {
    if (static_cast<size_t>(m_bytes_in_buf) + sv.size() > WRITE_CHUNK_SIZE) return HttpWriterErrorCode::WRITE_FAILED;

    memcpy(m_buf + m_bytes_in_buf, sv.data(), sv.size());
    m_bytes_in_buf += sv.size();
    return HttpWriterErrorCode::OK;
}

HttpWriterErrorCode HttpWriter::write(int x) {
    auto [ptr, ec] = std::to_chars(m_buf + m_bytes_in_buf, m_buf + WRITE_CHUNK_SIZE, x, 10);
    if (ec != std::errc{}) return HttpWriterErrorCode::WRITE_FAILED;
    m_bytes_in_buf += (ptr - (m_buf + m_bytes_in_buf));
    return HttpWriterErrorCode::OK;
}

HttpWriterErrorCode HttpWriter::write(char c) {
    if (m_bytes_in_buf + 1 > static_cast<ssize_t>(WRITE_CHUNK_SIZE)) return HttpWriterErrorCode::WRITE_FAILED;
    m_buf[m_bytes_in_buf++] = c;
    return HttpWriterErrorCode::OK;
}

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

    return HttpWriterErrorCode::OK;
}

HttpWriterErrorCode HttpWriter::write_header(std::string_view key, int value) {
    if (static_cast<size_t>(m_bytes_in_buf) + key.size() + 2 + MAXIMUM_INT_DIGITS + 4 > WRITE_CHUNK_SIZE)
        return HttpWriterErrorCode::WRITE_FAILED;

    memcpy(m_buf + m_bytes_in_buf, key.data(), key.size());
    m_bytes_in_buf += key.size();
    m_buf[m_bytes_in_buf++] = ':';
    m_buf[m_bytes_in_buf++] = ' ';

    auto [ptr, ec] = std::to_chars(m_buf + m_bytes_in_buf, m_buf + WRITE_CHUNK_SIZE, value, 10);
    if (ec != std::errc{}) return HttpWriterErrorCode::WRITE_FAILED;
    m_bytes_in_buf += (ptr - (m_buf + m_bytes_in_buf));

    return HttpWriterErrorCode::OK;
}

HttpWriterErrorCode HttpWriter::write_response_headers(HttpState &state) {
    const std::string_view ver = (state.version == HttpVersion::HTTP_1_1) ? "HTTP/1.1" : "HTTP/1.0";
    const std::string_view conn_status = (state.conn_status == ConnectionStatus::KEEP_ALIVE) ? "keep-alive" : "close";
    const auto time = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());

    auto res = std::format_to_n(m_buf, WRITE_CHUNK_SIZE,
                                "{} {} {}\r\n"
                                "Content-Length: {}\r\n"
                                "Connection: {}\r\n"
                                "Date: {:%a, %d %b %Y %T GMT}\r\n"
                                "\r\n",
                                ver, static_cast<int>(HttpStatusCode::OK), to_reason_phrase(HttpStatusCode::OK),
                                state.m_resp_content_length, conn_status, time);

    if (static_cast<size_t>(res.size) > WRITE_CHUNK_SIZE) {
        LOG_DEBUG("Somehow writing the response headers overflowed the response buffer! What the heck did I do?");
        return HttpWriterErrorCode::WRITING_HEADERS_FAILED;
    }
    m_bytes_in_buf += res.size;
    return HttpWriterErrorCode::OK;
}

void HttpWriter::reset(int socket) {
    m_socket_fd = socket;
    m_bytes_in_buf = 0;
    if (m_file_fd != -1) close(m_file_fd);
    m_file_fd = -1;
}

HttpWriter::~HttpWriter() {
    if (m_file_fd != -1) close(m_file_fd);
}