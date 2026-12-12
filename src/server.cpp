#include "server.h"
#include "connection.h"
#include "constants.h"
#include "log.h"
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <fcntl.h>
#include <iostream>
#include <sys/epoll.h>

bool Server::init(int argc, char *argv[]) {
    std::string_view ip_or_domain = "127.0.0.1";
    std::string_view port = "8080";

    if (argc < 2) {
        std::cerr << "Usage: ./server /<path-to-web-root-directory>/ [IP or Domain] [Port]" << std::endl;
        std::cerr << "Example: ./server /var/www/html/ 127.0.0.1 8080" << std::endl;
        return false;
    }

    m_web_root = argv[1];

    if (argc >= 3) ip_or_domain = argv[2];
    if (argc == 4) port = argv[3];
    if (argc > 4) return false;

    if (m_web_root_fd = open(m_web_root.data(), O_DIRECTORY | O_RDONLY); m_web_root_fd == -1) {
        perror("Failed to open web root directory");
        return false;
    }

    if (!m_listen_socket.init(ip_or_domain, port)) return false;
    if (!m_listen_socket.start()) return false;

    if (m_epoll_fd = epoll_create1(0); m_epoll_fd == -1) {
        perror("Couldn't create epoll instance");
        return false;
    }

    add_epoll_event(m_listen_socket.get_sock_fd(), EPOLLIN, LISTENER_TAG);

    connections = std::make_unique<HttpConnection[]>(MAX_ACTIVE_CONNECTIONS);
    return true;
}

void Server::add_epoll_event(int fd, uint32_t events, size_t data) {
    struct epoll_event ev;
    ev.data.u64 = data;
    ev.events = events;
    if (epoll_ctl(m_epoll_fd, EPOLL_CTL_ADD, fd, &ev) == -1) {
        perror("Adding epoll event failed. This shouldn't happen right? Abort!");
        std::abort();
    }
}

void Server::rearm_epoll_event(int fd, uint32_t events, size_t data) {
    struct epoll_event ev;
    ev.data.u64 = data;
    ev.events = events;
    if (epoll_ctl(m_epoll_fd, EPOLL_CTL_MOD, fd, &ev) == -1) {
        perror("Modifying epoll event failed. This shouldn't happen right? Abort!");
        std::abort();
    }
}

void Server::del_epoll_event(int fd) {
    if (epoll_ctl(m_epoll_fd, EPOLL_CTL_DEL, fd, NULL) == -1) {
        perror("Deleting epoll event failed. This shouldn't happen right? Abort!");
        std::abort();
    }
}

// It is the responsibility of the caller to make sure there is a non active slot to prevent an infinite loop.
size_t Server::get_next_free_conn() {
    assert(static_cast<size_t>(m_active_connections) <= MAX_ACTIVE_CONNECTIONS);

    while (connections[m_conn_ptr].active()) {
        m_conn_ptr = (m_conn_ptr + 1) % MAX_ACTIVE_CONNECTIONS;
    }
    return m_conn_ptr;
}

// Returns true if increment succeded, false if connections full.
// Disables the listen socket if connections are full.
bool Server::inc_conn_count() {
    bool increment = !connection_pool_full();
    if (increment) m_active_connections++;

    if (connection_pool_full()) {
        // Disabling the listen socket when connections are full
        // prevents a busy loop of new connection events
        rearm_epoll_event(m_listen_socket.get_sock_fd(), 0, LISTENER_TAG);
        LOG_DEBUG("Connection pool is full. Can't accept more connections.");
    }
    return increment;
}

// Returns true if decremet succeded, false if connections empty.
// Rearms the listen socket if connections was full.
bool Server::dec_conn_count() {
    if (connection_pool_full()) {
        rearm_epoll_event(m_listen_socket.get_sock_fd(), EPOLLIN, LISTENER_TAG);
    }
    if (m_active_connections == 0) return false;
    m_active_connections--;
    return true;
}

bool Server::main_event_loop() {
    struct epoll_event events[MAX_EVENTS_PER_EPOLL];

    while (true) {
        int num_events = epoll_wait(m_epoll_fd, events, MAX_EVENTS_PER_EPOLL, EPOLL_WAIT_TIMEOUT);

        if (num_events == -1) {
            if (errno == EINTR) {
                LOG_DEBUG("A signal interrupted epoll_wait()");
                continue;
            }
            perror("epoll_wait failed! This shouldn't happen. WTF did I do?");
            std::abort();
        } else if (num_events == 0) {
            continue;
        }

        for (int i = 0; i < num_events; i++) {
            if (events[i].data.u64 == LISTENER_TAG) {
                while (!connection_pool_full()) {
                    int sock = m_listen_socket.accept_connection();
                    if (sock == -1) break;
                    inc_conn_count();
                    size_t idx = get_next_free_conn();
                    connections[idx].reset(sock, m_web_root_fd);
                    add_epoll_event(sock, EPOLLIN | EPOLLONESHOT, idx);
                }
            } else {
                assert(events[i].data.u64 < MAX_ACTIVE_CONNECTIONS);
                size_t idx = events[i].data.u64;
                auto ret = connections[idx].handle_request();
                if (ret == HttpConnErrorCode::CONNECTION_CLOSED) {
                    del_epoll_event(connections[idx].get_socket_fd());
                    connections[idx].close_connection();
                    dec_conn_count();
                } else if (ret == HttpConnErrorCode::OK) {
                    if (connections[idx].get_phase() == ConnectionPhase::SENDING_RESPONSE) {
                        rearm_epoll_event(connections[idx].get_socket_fd(), EPOLLOUT | EPOLLONESHOT, idx);
                    } else {
                        rearm_epoll_event(connections[idx].get_socket_fd(), EPOLLIN | EPOLLONESHOT, idx);
                    }
                }
            }
        }
    }

    return true;
}