#include <sys/socket.h>   // socket(), bind(), listen(), accept()
#include <netinet/in.h>   // sockaddr_in
#include <arpa/inet.h>    // htons() (also pulls in inet-related decls)
#include <unistd.h>       // read(), write(), close()
#include <cerrno>         // errno
#include <csignal>         // std::signal, SIGPIPE
#include <cstring>        // strerror() — and now also memmove(), since that moved into main.cpp
#include <cstdint>        // uint8_t, uint16_t, etc.
#include <iostream>       // std::cerr, std::cout

int main() {
    // ignore SIGPIPE
    std::signal(SIGPIPE, SIG_IGN);
    // create server socket fd
    int server_socket_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket_fd == -1) {
        std::cerr << "Error creating server socket: " << strerror(errno) << std::endl;
        return 1;
    }

    int opt = 1;
    if (setsockopt(server_socket_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) == -1) {
        std::cerr << "Error setting sockopt: " << strerror(errno) << std::endl;
        return 1;
    }

    // create address to bind server socket to
    sockaddr_in server_socket_address;
    memset(&server_socket_address, 0, sizeof(server_socket_address));
    server_socket_address.sin_family = AF_INET;
    server_socket_address.sin_port = htons(6969);
    server_socket_address.sin_addr.s_addr = INADDR_ANY;

    // bind server socket to address
    if (bind(server_socket_fd, reinterpret_cast<sockaddr*>(&server_socket_address), sizeof(server_socket_address)) == -1) {
        std::cerr << "Error binding socket to address: " << strerror(errno) << std::endl;
        return 1;
    }

    // listen for traffic
    if (listen(server_socket_fd, 5) == -1) {
        std::cerr << "Error listeining on server socket: " << strerror(errno) << std::endl;
        return 1;
    }

    while (true) {
        
    }

    return 0;
}