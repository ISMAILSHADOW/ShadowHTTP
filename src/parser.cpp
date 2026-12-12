#include "parser.h"
#include "constants.h"
#include "log.h"
#include "state.h"
#include <boost/url.hpp>
#include <boost/url/decode_view.hpp>
#include <boost/url/grammar/alnum_chars.hpp>
#include <boost/url/grammar/ci_string.hpp>
#include <boost/url/grammar/charset.hpp>
#include <boost/url/grammar/lut_chars.hpp>
#include <boost/url/grammar/string_token.hpp>
#include <boost/url/pct_string_view.hpp>
#include <boost/url/string_view.hpp>
#include <cassert>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <sys/types.h>

using namespace boost::urls;

constexpr grammar::lut_chars header_key_charset = grammar::lut_chars(grammar::alnum_chars) + "!#$%&'*+-.^_`|~";

constexpr grammar::lut_chars header_value_charset([](char ch) noexcept {
    return static_cast<unsigned char>(ch) <= 127 && ch != '\0' && ch != '\r' && ch != '\n';
});

HttpParser::HttpParser(std::string_view view) : m_view(view) {}

static bool decode_path(HttpState &state) {
    boost::urls::pct_string_view enc_path = state.req.uri.encoded_path();

    size_t idx = 0;
    for (char c : *enc_path) {
        if (c == '\0') return false;
        state.req.decoded_path[idx++] = c;
    }
    state.req.decoded_path[idx] = '\0';
    state.req.decode_path_view = std::string_view(state.req.decoded_path, idx);
    return true;
}

static bool handle_authority_form(HttpState &state, const std::string_view request_target) {
    state.req.rt_form = RequestTargetForm::AUTHORITY_FORM;
    auto r = parse_authority(request_target);
    if (!r) {
        LOG_DEBUG("Failed to parse authority form of request line.");
        return false;
    }
    state.req.auth_view = *r;
    if (state.req.auth_view.has_userinfo() || state.req.auth_view.port().empty()) return false;
    return true;
}

static bool handle_origin_form(HttpState &state, const std::string_view request_target) {
    state.req.rt_form = RequestTargetForm::ORIGIN_FORM;
    auto r = parse_origin_form(request_target);
    if (!r) {
        LOG_DEBUG("Failed to parse origin form of request line.");
        return false;
    }
    state.req.uri = *r;
    return decode_path(state);
}

static bool handle_asterisk_form(HttpState &state) {
    state.req.rt_form = RequestTargetForm::ASTERISK_FORM;

    if (state.req.method.type != HttpMethodEnum::OPTIONS) return false;
    return true;
}

static bool handle_absolute_form(HttpState &state, const std::string_view request_target) {
    state.req.rt_form = RequestTargetForm::ABSOLUTE_FORM;

    auto r = parse_absolute_uri(request_target);
    if (!r) {
        LOG_DEBUG("Failed to parse absolute form of request line.");
        return false;
    }
    state.req.uri = *r;
    if (state.req.uri.scheme_id() != scheme::http && state.req.uri.scheme_id() != scheme::https) return false;
    if (!state.req.uri.has_authority() || state.req.uri.encoded_host().empty()) return false;
    return true;
}

bool HttpParser::consume_char(const char c) {
    if (!m_view.empty() && m_view.front() == c) {
        m_view.remove_prefix(1);
        return true;
    }
    return false;
}

bool HttpParser::consume_one_space() { return consume_char(' '); }

HttpParserErrorCode HttpParser::parse_request_line(HttpState &state) {
    for (const HttpMethod &m : HTTP_METHODS) {
        if (m_view.starts_with(m.name)) {
            state.req.method = m;
            m_view.remove_prefix(m.name.size());
            break;
        }
    }

    if (state.req.method.type == HttpMethodEnum::NONE) return HttpParserErrorCode::NOT_IMPLEMENTED;
    if (!allowed_method(state.req.method.type)) return HttpParserErrorCode::METHOD_NOT_ALLOWED;

    if (!consume_one_space()) return HttpParserErrorCode::BAD_REQUEST;

    size_t pos = m_view.find_first_of(' ');
    if (pos == NO_POSITION || pos == 0) return HttpParserErrorCode::BAD_REQUEST;

    std::string_view request_target = m_view.substr(0, pos);
    if (request_target.size() >= MAX_REQUEST_TARGET_SIZE) return HttpParserErrorCode::URI_TOO_LONG;

    if (state.req.method.type == HttpMethodEnum::CONNECT) {
        if (!handle_authority_form(state, request_target)) return HttpParserErrorCode::BAD_REQUEST;
        return HttpParserErrorCode::NOT_IMPLEMENTED;
    } else if (m_view.front() == '/') { // Only origin form is currently implemented.
        if (!handle_origin_form(state, request_target)) return HttpParserErrorCode::BAD_REQUEST;
    } else if (request_target == "*") {
        if (!handle_asterisk_form(state)) return HttpParserErrorCode::BAD_REQUEST;
        return HttpParserErrorCode::NOT_IMPLEMENTED;
    } else {
        if (!handle_absolute_form(state, request_target)) return HttpParserErrorCode::BAD_REQUEST;
        return HttpParserErrorCode::NOT_IMPLEMENTED;
    }
    m_view.remove_prefix(pos);

    if (!consume_one_space()) return HttpParserErrorCode::BAD_REQUEST;

    if (m_view.starts_with("HTTP/1.1\r\n"))
        state.req.version = HttpVersion::HTTP_1_1;
    else if (m_view.starts_with("HTTP/1.0\r\n"))
        state.req.version = HttpVersion::HTTP_1_0;
    else
        return HttpParserErrorCode::BAD_REQUEST;

    m_view.remove_prefix(10); // "HTTP/1.x\r\n"

    return HttpParserErrorCode::OK;
}

HttpParserErrorCode HttpParser::parse_headers(HttpState &state) {
    size_t header_count = 0;

    while (m_view.size() > 2) {
        if (++header_count > MAX_HEADER_COUNT) return HttpParserErrorCode::BAD_REQUEST;

        size_t pos = m_view.find(':');
        if (pos == NO_POSITION || pos == 0) return HttpParserErrorCode::BAD_REQUEST;

        // We know \r\n exists since recv()ing from the socket
        // doesn't return until it finds the mark.
        size_t crlf_pos = m_view.find("\r\n");
        if (crlf_pos < pos) return HttpParserErrorCode::BAD_REQUEST;

        std::string_view key = m_view.substr(0, pos);
        std::string_view value = m_view.substr(pos + 1, crlf_pos - pos - 1);

        // For trimming spaces
        size_t val_start = value.find_first_not_of(" \t");
        if (val_start == NO_POSITION) {
            value = {};
        } else {
            size_t val_end = value.find_last_not_of(" \t");
            value = value.substr(val_start, val_end - val_start + 1);
        }

        if (grammar::find_if_not(key.data(), key.data() + key.size(), header_key_charset) != key.data() + key.size()) {
            LOG_DEBUG("Invalid character used in header key: %.*s", (int)key.size(), key.data());
            return HttpParserErrorCode::BAD_REQUEST;
        }
        if (grammar::find_if_not(value.data(), value.data() + value.size(), header_value_charset) !=
            value.data() + value.size()) {
            LOG_DEBUG("Invalid character used in header value: %.*s", (int)value.size(), value.data());
            return HttpParserErrorCode::BAD_REQUEST;
        }

        if (grammar::ci_is_equal("content-length", key)) {
            auto r = grammar::parse(value, grammar::unsigned_rule<uint32_t>{});

            if (!r || *r > INT_MAX) return HttpParserErrorCode::BAD_REQUEST;
            if (*r > MAX_REQUEST_BODY_SIZE) return HttpParserErrorCode::CONTENT_TOO_LARGE;
            if (state.req.content_length != -1 && (ssize_t)*r != state.req.content_length)
                return HttpParserErrorCode::BAD_REQUEST;

            state.req.content_length = (ssize_t)*r;
        } else if (grammar::ci_is_equal("host", key)) {
            if (!state.req.host.empty()) return HttpParserErrorCode::BAD_REQUEST;
            state.req.host = value;
        } else if (state.conn_status == ConnectionStatus::NONE && grammar::ci_is_equal("connection", key)) {
            if (grammar::ci_is_equal("keep-alive", value)) {
                state.conn_status = ConnectionStatus::KEEP_ALIVE;
            } else {
                state.conn_status = ConnectionStatus::CLOSE;
            }
        } else if (grammar::ci_is_equal("transfer-encoding", key)) {
            return HttpParserErrorCode::NOT_IMPLEMENTED;
        }

        m_view.remove_prefix(crlf_pos + 2);
    }

    assert(m_view == "\r\n");
    m_view.remove_prefix(2);

    if (state.req.version == HttpVersion::HTTP_1_1 && state.req.host.empty()) {
        LOG_DEBUG("No host header was added.");
        return HttpParserErrorCode::BAD_REQUEST;
    }
    if (state.conn_status == ConnectionStatus::NONE) {
        state.conn_status =
            (state.req.version == HttpVersion::HTTP_1_1) ? ConnectionStatus::KEEP_ALIVE : ConnectionStatus::CLOSE;
    }
    if (state.req.content_length == -1 &&
        (state.req.method.type == HttpMethodEnum::POST || state.req.method.type == HttpMethodEnum::PUT ||
         state.req.method.type == HttpMethodEnum::PATCH)) {
        return HttpParserErrorCode::LENGTH_REQUIRED;
    }

    return HttpParserErrorCode::OK;
}