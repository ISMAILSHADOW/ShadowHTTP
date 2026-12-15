#include "server.h"
#include "connection.h"
#include "constants.h"
#include "log.h"
#include <algorithm>
#include <cassert>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <iostream>
#include <sys/epoll.h>
#include <unistd.h>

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
    last_sweep = std::chrono::steady_clock::now();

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

void Server::clear_idle_connections() {
    auto now = std::chrono::steady_clock::now();
    auto since_last_sweep = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_sweep);

    if (since_last_sweep < SWEEP_INTERVAL) return;

    last_sweep = now;

    for (size_t i = 0; i < MAX_ACTIVE_CONNECTIONS; i++) {
        if (now > connections[i].get_timeout() && connections[i].active()) {
            del_epoll_event(connections[i].get_socket_fd());
            connections[i].close_connection();
            dec_conn_count();
        }
    }
}

// Returns the time in milliseconds to next sweep, 0 if it's past due.
int Server::until_next_sweep() {
    auto now = std::chrono::steady_clock::now();
    auto result = std::chrono::duration_cast<std::chrono::milliseconds>((last_sweep + SWEEP_INTERVAL) - now);
    return std::max(static_cast<int>(result.count()), 0);
}

bool Server::main_event_loop() {
    struct epoll_event events[MAX_EVENTS_PER_EPOLL];

    while (true) {
        int num_events = epoll_wait(m_epoll_fd, events, MAX_EVENTS_PER_EPOLL, until_next_sweep());

        if (num_events == -1) {
            if (errno == EINTR) {
                LOG_DEBUG("A signal interrupted epoll_wait()");
                continue;
            }
            perror("epoll_wait failed! This shouldn't happen. WTF did I do?");
            std::abort();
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
                size_t idx = events[i].data.u64;
                assert(idx < MAX_ACTIVE_CONNECTIONS);
                assert(connections[idx].active());
                auto ret = connections[idx].handle_request();
                if (ret == HttpConnErrorCode::CONNECTION_CLOSED) {
                    del_epoll_event(connections[idx].get_socket_fd());
                    connections[idx].close_connection();
                    dec_conn_count();
                } else if (ret == HttpConnErrorCode::OK) {
                    connections[idx].update_timeout();
                    if (connections[idx].get_phase() == ConnectionPhase::SENDING_RESPONSE) {
                        rearm_epoll_event(connections[idx].get_socket_fd(), EPOLLOUT | EPOLLONESHOT, idx);
                    } else {
                        rearm_epoll_event(connections[idx].get_socket_fd(), EPOLLIN | EPOLLONESHOT, idx);
                    }
                }
            }
        }

        clear_idle_connections();
    }

    return true;
}