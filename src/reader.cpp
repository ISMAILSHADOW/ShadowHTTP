#include "reader.h"
#include "log.h"
#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <sys/socket.h>
#include <sys/types.h>

HttpReader::HttpReader() : m_cursor(m_buf), m_valid_bytes(0), m_socket_fd(-1) {}

void HttpReader::align_buffer() {
    // Just being paranoid to catch bugs early.
    assert(m_cursor >= m_buf && m_cursor <= m_buf + READ_CHUNK_SIZE);
    assert(m_cursor + m_valid_bytes <= m_buf + READ_CHUNK_SIZE);

    if (m_cursor != m_buf) {
        memmove(m_buf, m_cursor, m_valid_bytes);
        m_cursor = m_buf;
    }
}

bool HttpReader::read_headers_section(std::string_view &view) {
    view = std::string_view(m_buf, m_valid_bytes);
    size_t pos = view.find(HEADERS_SECTION_MARK);
    if (pos != NO_POSITION) { // If found
        pos += 4;             // To get end of headers section.
        m_valid_bytes -= pos;
        m_cursor = m_buf + pos;                   // To remember to shift on subsequent calls
        view = std::string_view(m_buf, pos);      // This is to include only the header section
        assert(m_valid_bytes <= READ_CHUNK_SIZE); // Checking for underflows
        return true;
    }
    return false;
}

HttpReaderErrorCode HttpReader::read_until_headers_done(std::string_view &view) {
    align_buffer();

    // This is to skip recv() if the headers fully exist from a previous read.
    if (read_headers_section(view)) return HttpReaderErrorCode::OK;

    do {
        ssize_t bytes = recv(m_socket_fd, m_buf + m_valid_bytes, READ_CHUNK_SIZE - (size_t)m_valid_bytes, MSG_DONTWAIT);
        if (bytes <= 0) {
            // Those errors are recoverable thus leaving m_valid_bytes and m_cursor unchanged is essential.
            if (bytes == -1) {
                if (errno == EINTR) continue;
                if (errno == EAGAIN) return HttpReaderErrorCode::SOCK_NOT_READY;
            }

            m_valid_bytes = 0;
            m_cursor = m_buf;

            if (bytes == -1) return HttpReaderErrorCode::RECV_FAILED;
            return HttpReaderErrorCode::CONNECTION_CLOSED;
        }

        m_valid_bytes += (size_t)bytes;

        if (read_headers_section(view)) break;

        if (m_valid_bytes == READ_CHUNK_SIZE) {
            LOG_DEBUG("max header size exceeded with no \\r\\n\\r\\r");
            m_valid_bytes = 0;
            m_cursor = m_buf;
            return HttpReaderErrorCode::HEADER_SIZE_TOO_LARGE;
        }
    } while (true);

    return HttpReaderErrorCode::OK;
}

HttpReaderErrorCode HttpReader::consume_request_body(HttpState &state) {
    if (state.req.content_length == -1) return HttpReaderErrorCode::OK;
    if (m_valid_bytes >= (size_t)state.req.content_length) { // The body fully exists in the current buffer
        m_valid_bytes -= (size_t)state.req.content_length;
        m_cursor += state.req.content_length;
        return HttpReaderErrorCode::OK;
    }

    state.req.content_length -= static_cast<ssize_t>(m_valid_bytes);
    m_valid_bytes = 0;
    m_cursor = m_buf;

    while (state.req.content_length > 0) {
        ssize_t bytes = recv(m_socket_fd, m_buf,
                             std::min(READ_CHUNK_SIZE, static_cast<size_t>(state.req.content_length)), MSG_DONTWAIT);
        if (bytes <= 0) {
            if (bytes == -1) {
                if (errno == EINTR) continue;
                if (errno == EAGAIN) return HttpReaderErrorCode::SOCK_NOT_READY;
            }

            m_valid_bytes = 0;
            m_cursor = m_buf;

            if (bytes == -1) return HttpReaderErrorCode::RECV_FAILED;
            return HttpReaderErrorCode::CONNECTION_CLOSED;
        }

        state.req.content_length -= bytes;
    }
    return HttpReaderErrorCode::OK;
}

void HttpReader::reset(int socket) {
    m_socket_fd = socket;
    m_cursor = m_buf;
    m_valid_bytes = 0;
}

HttpReader::~HttpReader() {}