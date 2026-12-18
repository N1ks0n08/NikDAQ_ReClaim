#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <cstdint>
#include <iostream>
#include <unordered_map>

constexpr uint16_t PORT        = 6969;
constexpr size_t   HEADER_LEN  = 2;
constexpr int      MAX_EVENTS  = 64;

struct Connection {
    int     fd        = -1;
    uint8_t buf[4096] = {};
    size_t  buf_bytes = 0;
};

static bool set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1) return false;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK) != -1;
}

// NOTE: on a non-blocking socket this can now return "incomplete".
// You will need to rethink its contract in this milestone.
static bool write_all(int fd, const uint8_t* data, size_t n) {
    size_t total = 0;
    while (total < n) {
        ssize_t w;
        do {
            w = write(fd, data + total, n - total);
        } while (w == -1 && errno == EINTR);
        if (w == -1) {
            std::cerr << "write: " << std::strerror(errno) << "\n";
            return false;
        }
        total += static_cast<size_t>(w);
    }
    return true;
}

static int make_listener() {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) { std::cerr << "socket: " << std::strerror(errno) << "\n"; return -1; }

    int opt = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) == -1) {
        std::cerr << "setsockopt: " << std::strerror(errno) << "\n"; return -1;
    }

    sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port        = htons(PORT);

    if (bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == -1) {
        std::cerr << "bind: " << std::strerror(errno) << "\n"; return -1;
    }
    if (listen(fd, 128) == -1) {
        std::cerr << "listen: " << std::strerror(errno) << "\n"; return -1;
    }
    if (!set_nonblocking(fd)) {
        std::cerr << "set_nonblocking(listener) failed\n"; return -1;
    }
    return fd;
}

int main() {
    std::signal(SIGPIPE, SIG_IGN);

    int listen_fd = make_listener();
    if (listen_fd == -1) return 1;

    int ep = epoll_create1(0);
    if (ep == -1) { std::cerr << "epoll_create1: " << std::strerror(errno) << "\n"; return 1; }

    epoll_event ev{};
    ev.events  = EPOLLIN;
    ev.data.fd = listen_fd;
    if (epoll_ctl(ep, EPOLL_CTL_ADD, listen_fd, &ev) == -1) {
        std::cerr << "epoll_ctl(listener): " << std::strerror(errno) << "\n"; return 1;
    }

    std::unordered_map<int, Connection> conns;
    epoll_event events[MAX_EVENTS];

    std::cout << "listening on " << PORT << "\n";

    while (true) {
        int n = epoll_wait(ep, events, MAX_EVENTS, -1);
        if (n == -1) {
            if (errno == EINTR) continue;
            std::cerr << "epoll_wait: " << std::strerror(errno) << "\n";
            break;
        }

        for (int i = 0; i < n; ++i) {
            int fd = events[i].data.fd;

            if (fd == listen_fd) {
                // TODO: accept — in a loop, until EAGAIN. why a loop?
                //   set_nonblocking, epoll_ctl ADD, create the Connection
                while (true) {
                    int client_fd;
                    do {
                        client_fd = accept(listen_fd, nullptr, nullptr);
                    } while (client_fd == -1 && errno == EINTR);
                    if (client_fd >= 0) {
                        if (!set_nonblocking(client_fd)) {
                            std::cerr << "set_nonblocking: " << std::strerror(errno) << "\n";
                            close(client_fd);
                            continue;
                        }

                        epoll_event cev{};
                        cev.events = EPOLLIN;
                        cev.data.fd = client_fd;
                        if (epoll_ctl(ep, EPOLL_CTL_ADD, client_fd, &cev) == -1) {
                            std::cerr << "epoll_ctl(add): " << std::strerror(errno) << "\n";
                            close(client_fd);
                            continue;
                        }

                        conns[client_fd].fd = client_fd;
                        std::cout << "client connected (fd " << client_fd << ")\n";
                    } else if (client_fd == -1 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                        break;
                    } else {
                        std::cerr << "accept: " << std::strerror(errno) << "\n";
                        break;
                    }
                }

            } else {
                // TODO: readable connection
                //   read into c.buf + c.buf_bytes, capacity - c.buf_bytes
                //   EAGAIN  -> done for now, move to the next fd
                //   0       -> peer closed: epoll_ctl DEL, close, erase
                //   >0      -> extract every complete frame (your M2 loop)
                Connection& c = conns[fd];
                bool connected = true;
                while (connected) {
                    ssize_t r;
                    do {
                        r = read(fd, c.buf + c.buf_bytes, sizeof(c.buf) - c.buf_bytes);
                    } while (r == -1 && (errno == EINTR));

                    if (r > 0) {
                        c.buf_bytes += static_cast<size_t>(r);

                        // TODO: extract EVERY complete frame now in buf.
                        //   - enough bytes to decode the 2-byte length?
                        //   - whole frame present (header + length)?
                        //   - echo it with write_all(client_fd, ...)
                        //   - memmove the remainder to the front, adjust buf_bytes
                        //   - repeat until no complete frame remains
                        
                        // only start if we can get a valid size for first length
                        while (c.buf_bytes >= HEADER_LEN) {
                            // check frame length to expect
                            uint16_t cur_frame_size = static_cast<uint16_t>((c.buf[0] << 8) | c.buf[1]);
                            if (c.buf_bytes >= (HEADER_LEN + cur_frame_size)) {
                                bool w = write_all(fd, c.buf, HEADER_LEN + cur_frame_size);

                                if (w == false) {
                                    epoll_ctl(ep, EPOLL_CTL_DEL, fd, nullptr);
                                    close(fd);
                                    conns.erase(fd);
                                    connected = false;
                                    break;
                                }
                                std::cout << "echoed " << (HEADER_LEN + cur_frame_size)
                                        << " bytes on fd " << fd << "\n";
                                c.buf_bytes -= (HEADER_LEN + cur_frame_size);
                                std::memmove(c.buf, c.buf + HEADER_LEN + cur_frame_size, c.buf_bytes);
                            } else {
                                break; // valid frame not present
                            }
                        }

                    } else if (r == 0) {
                        epoll_ctl(ep, EPOLL_CTL_DEL, fd, nullptr);
                        close(fd);
                        conns.erase(fd);
                        connected = false;
                        std::cout << "client disconnected (fd " << fd << ")\n";
                    } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
                        break;
                    } else {
                        std::cerr << "read (fd " << fd << "): " << std::strerror(errno) << "\n";
                        epoll_ctl(ep, EPOLL_CTL_DEL, fd, nullptr);
                        close(fd);
                        conns.erase(fd);
                        connected = false;
                    }
                }

                
            }
        }
    }
    close(listen_fd);
    close(ep);
    return 0;
}