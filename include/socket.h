#pragma once

#include <cstdint>
#include <netdb.h>
#include <string_view>

// The class for the server's tcp socket.
// It supports bind only not connect as for now it acts as a server only.
class TcpSocket {
    int m_sock_fd;
    uint16_t m_port;
    uint16_t get_port();

  public:
    TcpSocket();

    TcpSocket(const TcpSocket &other) = delete;
    TcpSocket &operator=(const TcpSocket &other) = delete;
    TcpSocket(TcpSocket &&other) = delete;
    TcpSocket &operator=(TcpSocket &&other) = delete;

    bool init(const std::string_view ip_or_domain = "127.0.0.1", const std::string_view port = "0");

    bool start();

    int accept_connection();

    int get_sock_fd() const { return m_sock_fd; }

    ~TcpSocket();
};