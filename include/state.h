#pragma once

#include "constants.h"
#include <boost/url/url_view.hpp>
#include <cstdint>

enum class HttpParserErrorCode : std::uint8_t {
    INVALID_METHOD,
    UNSUPPORTED_VERSION,
    BAD_REQUEST,
    URI_TOO_LONG,
    LENGTH_REQUIRED,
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

class HttpState {
  public:
    char decoded_path[MAX_REQUEST_TARGET_SIZE];
    boost::urls::url_view uri{};
    boost::urls::authority_view auth_view{};
    std::string_view host{};
    int m_resp_content_length = 0;
    int m_req_content_length = -1;
    ConnectionStatus conn_status = ConnectionStatus::NONE;
    HttpMethod method = HttpMethod::NONE;
    RequestTargetForm rt_form = RequestTargetForm::NONE;
    HttpVersion version = HttpVersion::NONE;

    HttpState() = default;

    void reset() { *this = HttpState(); };
};