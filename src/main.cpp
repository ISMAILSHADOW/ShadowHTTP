#include "server.h"
#include <fcntl.h>
#include <iostream>
#include <sys/epoll.h>
#include <unistd.h>

int main(int argc, char *argv[]) {
    Server server;
    if (!server.init(argc, argv)) {
        std::cerr << "Failed to initialize server! Terminating." << std::endl;
        return 1;
    }

    server.main_event_loop();
    return 0;
}