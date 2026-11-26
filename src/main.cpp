#include "connection.h"
#include "constants.h"
#include "socket.h"
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <format>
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
    }

    GS.web_root = argv[1];
    init_web_root();

    TcpSocket server;
    if (!server.init("127.0.0.1", "8080")) {
        std::cerr << "Failed to initialize tcp socket! Terminating." << std::endl;
        exit(1);
    }
    if (!server.start()) exit(1);

    connections[0].reset(server.accept_connection());

    while (true) {
        if (connections[0].receive() == HttpConnErrorCode::CONNECTION_CLOSED) {
            std::cerr << "Connection closed." << std::endl;
            connections[0].reset(server.accept_connection());
        }
        if (connections[0] == -1) exit(1);
    }
    return 0;
}