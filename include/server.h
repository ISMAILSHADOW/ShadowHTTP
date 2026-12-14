#pragma once

#include "connection.h"
#include "constants.h"
#include "socket.h"
#include <chrono>
#include <cstdint>
#include <memory>
#include <string_view>
#include <sys/epoll.h>
#include <unistd.h>

class Server {
    std::unique_ptr<HttpConnection[]> connections;
    std::string_view m_web_root = "";
    TcpSocket m_listen_socket;
    std::chrono::time_point<std::chrono::steady_clock> last_sweep;
    size_t m_conn_ptr = 0;
    int m_web_root_fd = -1;
    int m_epoll_fd = -1;
    int m_active_connections = 0;

    size_t get_next_free_conn();
    bool inc_conn_count();
    bool dec_conn_count();
    void clear_idle_connections();
    int until_next_sweep();

  public:
    Server() = default;

    Server(const Server &other) = delete;
    Server(Server &&other) = delete;
    Server &operator=(const Server &other) = delete;
    Server &operator=(Server &&other) = delete;

    bool init(int argc, char *argv[]);
    void add_epoll_event(int fd, uint32_t events, size_t data);
    void del_epoll_event(int fd);
    void rearm_epoll_event(int fd, uint32_t events, size_t data);
    bool main_event_loop();
    bool connection_pool_full() const { return m_active_connections == MAX_ACTIVE_CONNECTIONS; }

    ~Server() {
        if (m_web_root_fd != -1) close(m_web_root_fd);
        if (m_epoll_fd != -1) close(m_epoll_fd);
    }
};