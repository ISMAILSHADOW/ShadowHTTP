#pragma once

#include "constants.h"
#include <boost/url/authority_view.hpp>
#include <boost/url/url_view.hpp>
#include <cstdint>
#include <string_view>
#include <unistd.h>

enum class HttpParserErrorCode : std::uint8_t {
    INVALID_METHOD,
    UNSUPPORTED_VERSION,
    BAD_REQUEST,
    URI_TOO_LONG,
    LENGTH_REQUIRED,
    METHOD_NOT_ALLOWED,
    CONTENT_TOO_LARGE,
    NOT_IMPLEMENTED,
    OK,
};

enum class RequestTargetForm : std::uint8_t {
    ORIGIN_FORM,
    ABSOLUTE_FORM,
    AUTHORITY_FORM,
    ASTERISK_FORM,
    NONE,
};

enum class ConnectionStatus : std::uint8_t {
    KEEP_ALIVE,
    CLOSE,
    NONE,
};

class HttpRequest {
  public:
    char decoded_path[MAX_REQUEST_TARGET_SIZE];
    std::string_view decode_path_view;
    boost::urls::url_view uri{};
    boost::urls::authority_view auth_view{};
    std::string_view host{};
    ssize_t content_length = -1;
    HttpMethod method = {.name = "None", .type = HttpMethodEnum::NONE};
    RequestTargetForm rt_form = RequestTargetForm::NONE;
    HttpVersion version = HttpVersion::NONE;

    void reset() { *this = HttpRequest(); }
};

class HttpResponse {
  public:
    std::string_view content_type = "application/octet-stream";
    ssize_t content_length = 0;
    int file_fd = -1;
    HttpStatusCode status_code = HttpStatusCode::OK;

    HttpResponse() = default;
    HttpResponse(const HttpResponse &other) = delete;
    HttpResponse &operator=(const HttpResponse &other) = delete;

    void set_file_fd(int fd) {
        if (file_fd != -1) close(file_fd);
        file_fd = fd;
    }

    void set_content_type(std::string_view path) {
        for (const auto &[ext, value] : CONTENT_TYPES) {
            if (path.ends_with(ext)) {
                content_type = value;
                return;
            }
        }
    }

    void close_open_file() {
        if (file_fd != -1) close(file_fd);
        file_fd = -1;
    }

    void reset() {
        if (file_fd != -1) close(file_fd);
        file_fd = -1;
        content_length = 0;
        content_type = "application/octet-stream";
        status_code = HttpStatusCode::OK;
    }

    ~HttpResponse() {
        if (file_fd != -1) close(file_fd);
    }
};

class HttpState {
  public:
    HttpRequest req;
    HttpResponse res;
    ConnectionStatus conn_status = ConnectionStatus::NONE;

    HttpState() = default;

    void reset() {
        req.reset();
        res.reset();
        conn_status = ConnectionStatus::NONE;
    };
};