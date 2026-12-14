#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <ratio>
#include <string_view>

inline constexpr size_t KB(size_t x) { return x * 1024; }
inline constexpr size_t MB(size_t x) { return x * 1024 * 1024; }

inline constexpr size_t CONNECTIONS_BACKLOG = 1024;
inline constexpr size_t MAX_REQUEST_TARGET_SIZE = KB(2);
inline constexpr size_t MAX_HEADER_LINE_SIZE = KB(8);
inline constexpr size_t MAX_HEADER_SECTION_SIZE = KB(16);
inline constexpr size_t MAX_HEADER_COUNT = 64;
inline constexpr size_t READ_CHUNK_SIZE = KB(16);
inline constexpr size_t WRITE_CHUNK_SIZE = KB(16);
inline constexpr size_t MAX_REQUEST_BODY_SIZE = MB(10);
inline constexpr size_t MAX_ACTIVE_CONNECTIONS = 1000;

inline constexpr size_t MAX_EVENTS_PER_EPOLL = 128;
inline constexpr size_t EVENT_QUEUE_SIZE = 1000;
inline constexpr size_t LISTENER_TAG = SIZE_MAX;
inline constexpr int EPOLL_WAIT_TIMEOUT = -1;

inline constexpr std::string_view HEADERS_SECTION_MARK = "\r\n\r\n";
inline constexpr std::string_view WHITESPACE = " \t\r\n\v\f";
inline constexpr size_t NO_POSITION = std::string_view::npos;

inline constexpr int MAXIMUM_INT_DIGITS = 20;

// The number of seconds between each connection timeout sweep.
inline constexpr auto SWEEP_INTERVAL = std::chrono::milliseconds(500);
inline constexpr auto IDLE_TIMEOUT = std::chrono::milliseconds(5000);

enum class HttpMethodEnum : std::uint8_t { GET, HEAD, CONNECT, POST, PUT, PATCH, DELETE, OPTIONS, NONE };
struct HttpMethod {
    std::string_view name;
    HttpMethodEnum type;
};

inline constexpr auto ALLOWED_METHODS = std::to_array({
    HttpMethodEnum::GET,
    HttpMethodEnum::HEAD,
});

inline constexpr bool allowed_method(HttpMethodEnum method) noexcept {
    return std::find(ALLOWED_METHODS.begin(), ALLOWED_METHODS.end(), method) != ALLOWED_METHODS.end();
}

inline constexpr auto HTTP_METHODS = std::to_array<HttpMethod>({
    {"GET", HttpMethodEnum::GET},
    {"HEAD", HttpMethodEnum::HEAD},
    {"CONNECT", HttpMethodEnum::CONNECT},
    {"POST", HttpMethodEnum::POST},
    {"PUT", HttpMethodEnum::PUT},
    {"PATCH", HttpMethodEnum::PATCH},
    {"DELETE", HttpMethodEnum::DELETE},
    {"OPTIONS", HttpMethodEnum::OPTIONS},
});

enum class HttpVersion : std::uint8_t { HTTP_1_0, HTTP_1_1, NONE };

enum class HttpStatusCode : std::uint16_t {
    OK = 200,
    NO_CONTENT = 204,

    MOVED_PERMANENTLY = 301,
    FOUND = 302,

    BAD_REQUEST = 400,
    UNAUTHORIZED = 401,
    FORBIDDEN = 403,
    NOT_FOUND = 404,
    METHOD_NOT_ALLOWED = 405,
    PROXY_AUTHENTICATION_REQUIRED = 407,
    LENGTH_REQUIRED = 411,
    CONTENT_TOO_LARGE = 413,
    URI_TOO_LONG = 414,
    UNSUPPORTED_MEDIA_TYPE = 415,
    UPGRADE_REQUIRED = 426,
    PRECONDITION_REQUIRED = 428,
    TOO_MANY_REQUESTS = 429,
    REQUEST_HEADER_FIELDS_TOO_LARGE = 431,

    INTERNAL_SERVER_ERROR = 500,
    NOT_IMPLEMENTED = 501,
    BAD_GATEWAY = 502,
    SERVICE_UNAVAILABLE = 503,
    GATEWAY_TIMEOUT = 504,
    HTTP_VERSION_NOT_SUPPORTED = 505,

    INVALID_STATE = 0xffff,
};

constexpr std::string_view to_reason_phrase(HttpStatusCode code) noexcept {
    switch (code) {
        case HttpStatusCode::OK: return "OK";
        case HttpStatusCode::NO_CONTENT: return "No Content";

        case HttpStatusCode::MOVED_PERMANENTLY: return "Moved Permanently";
        case HttpStatusCode::FOUND: return "Found";

        case HttpStatusCode::BAD_REQUEST: return "Bad Request";
        case HttpStatusCode::UNAUTHORIZED: return "Unauthorized";
        case HttpStatusCode::FORBIDDEN: return "Forbidden";
        case HttpStatusCode::NOT_FOUND: return "Not Found";
        case HttpStatusCode::METHOD_NOT_ALLOWED: return "Method Not Allowed";
        case HttpStatusCode::PROXY_AUTHENTICATION_REQUIRED: return "Proxy Authentication Required";
        case HttpStatusCode::LENGTH_REQUIRED: return "Length Required";
        case HttpStatusCode::CONTENT_TOO_LARGE: return "Content Too Large";
        case HttpStatusCode::URI_TOO_LONG: return "URI Too Long";
        case HttpStatusCode::UNSUPPORTED_MEDIA_TYPE: return "Unsupported Media Type";
        case HttpStatusCode::UPGRADE_REQUIRED: return "Upgrade Required";
        case HttpStatusCode::PRECONDITION_REQUIRED: return "Precondition Required";
        case HttpStatusCode::TOO_MANY_REQUESTS: return "Too Many Requests";
        case HttpStatusCode::REQUEST_HEADER_FIELDS_TOO_LARGE: return "Request Header Fields Too Large";

        case HttpStatusCode::INTERNAL_SERVER_ERROR: return "Internal Server Error";
        case HttpStatusCode::NOT_IMPLEMENTED: return "Not Implemented";
        case HttpStatusCode::BAD_GATEWAY: return "Bad Gateway";
        case HttpStatusCode::SERVICE_UNAVAILABLE: return "Service Unavailable";
        case HttpStatusCode::GATEWAY_TIMEOUT: return "Gateway Timeout";
        case HttpStatusCode::HTTP_VERSION_NOT_SUPPORTED: return "HTTP Version Not Supported";

        default: return "Unknown";
    }
}

struct ContentType {
    std::string_view ext;
    std::string_view value;
};

inline constexpr auto CONTENT_TYPES = std::to_array<ContentType>({

    {".html", "text/html; charset=utf-8"},
    {".css", "text/css"},
    {".js", "application/javascript"},
    {".png", "image/png"},
    {".jpg", "image/jpeg"},
    {".jpeg", "image/jpeg"},
    {".svg", "image/svg+xml"},
    {".json", "application/json"},

});