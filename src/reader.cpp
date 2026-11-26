#include "reader.h"
#include "log.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <sys/socket.h>

HttpReader::HttpReader() : m_cursor(m_buf), m_valid_bytes(0) {}

void HttpReader::align_buffer() {
    // Just being paranoid to catch bugs early.
    assert(m_cursor >= m_buf && m_cursor <= m_buf + READ_CHUNK_SIZE);
    assert(m_cursor + m_valid_bytes <= m_buf + READ_CHUNK_SIZE);

    if (m_cursor != m_buf) {
        memmove(m_buf, m_cursor, m_valid_bytes);
        m_cursor = m_buf;
    }
}

HttpReaderErrorCode HttpReader::read_until_headers_done(std::string_view &view) {
    align_buffer();

    do {
        ssize_t bytes = recv(m_socket_fd, m_buf + m_valid_bytes, READ_CHUNK_SIZE - (size_t)m_valid_bytes, 0);
        if (bytes <= 0) {
            m_valid_bytes = 0;
            m_cursor = m_buf;
            if (bytes == -1) return HttpReaderErrorCode::RECV_FAILED;
            return HttpReaderErrorCode::CONNECTION_CLOSED;
        }

        m_valid_bytes += (size_t)bytes;
        view = std::string_view(m_buf, m_valid_bytes);
        size_t pos = view.find(HEADERS_SECTION_MARK);

        if (pos != NO_POSITION) { // If found
            pos += 4;             // To get end of headers section.
            m_valid_bytes -= pos;
            m_cursor = m_buf + pos;                   // To remember to shift on subsequent calls
            view = std::string_view(m_buf, pos);      // This is to include only the header section
            assert(m_valid_bytes <= READ_CHUNK_SIZE); // Checking for underflows
            break;
        }

        if (m_valid_bytes == READ_CHUNK_SIZE) {
            LOG_DEBUG("max header size exceeded with no \\r\\n\\r\\r");
            m_valid_bytes = 0;
            m_cursor = m_buf;
            return HttpReaderErrorCode::HEADER_SIZE_TOO_LARGE;
        }
    } while (true); // TODO change the while loop to use epoll or similar mechanisms when you
                    // learn that later

    return HttpReaderErrorCode::OK;
}

void HttpReader::reset(int socket) {
    m_socket_fd = socket;
    m_cursor = m_buf;
    m_valid_bytes = 0;
}

HttpReader::~HttpReader() {}