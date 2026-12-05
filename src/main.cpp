#include "connection.h"
#include "constants.h"
#include "log.h"
#include "socket.h"
#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <string_view>
#include <unistd.h>

std::array<HttpConnection, 10> connections;

void init_web_root() {
    if (GS.web_root_fd = open(GS.web_root.data(), O_DIRECTORY | O_RDONLY); GS.web_root_fd == -1) {
        std::cerr << "Failed to open web root directory: " << strerror(errno) << std::endl;
        exit(1);
    }
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: ./server /<path-to-web-root-directory>/" << std::endl;
        return 1;
    }

    GS.web_root = argv[1];
    init_web_root();

    TcpSocket server;
    if (!server.init("127.0.0.1", "8080")) {
        std::cerr << "Failed to initialize tcp socket! Terminating." << std::endl;
        return 1;
    }
    if (!server.start()) return 1;

    connections[0].reset(server.accept_connection());

    if (connections[0] == -1) {
        LOG_DEBUG("Connection wasn't accepted something is wrong.");
    }

    while (true) {
        if (connections[0].handle_request() == HttpConnErrorCode::CONNECTION_CLOSED) {
            connections[0].close_connection();
            LOG_DEBUG("Connection closed.");
            connections[0].reset(server.accept_connection());
        }
        if (connections[0] == -1) return 1;
    }
    return 0;
}