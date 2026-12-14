#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <cstdint>
#include <iostream>

constexpr uint16_t PORT = 6969;
constexpr size_t HEADER_LEN = 2;

// write all n bytes, handling partial writes and EINTR.
// returns false if the connection is dead.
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

int main() {
    std::signal(SIGPIPE, SIG_IGN);

    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd == -1) {
        std::cerr << "socket: " << std::strerror(errno) << "\n";
        return 1;
    }

    int opt = 1;
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) == -1) {
        std::cerr << "setsockopt: " << std::strerror(errno) << "\n";
        return 1;
    }

    sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port        = htons(PORT);

    if (bind(listen_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == -1) {
        std::cerr << "bind: " << std::strerror(errno) << "\n";
        return 1;
    }

    if (listen(listen_fd, 5) == -1) {
        std::cerr << "listen: " << std::strerror(errno) << "\n";
        return 1;
    }

    std::cout << "listening on " << PORT << "\n";

    while (true) {
        int client_fd;
        do {
            client_fd = accept(listen_fd, nullptr, nullptr);
        } while (client_fd == -1 && errno == EINTR);
        if (client_fd == -1) {
            std::cerr << "accept: " << std::strerror(errno) << "\n";
            continue;
        }
        std::cout << "client connected (fd " << client_fd << ")\n";

        // ---- per-connection framing state ----
        uint8_t   buf[4096];
        size_t buf_bytes = 0;      // valid bytes currently in buf

        bool connected = true;
        while (connected) {
            ssize_t n;
            do {
                // TODO: read into the right place, with the right capacity
                n = read(client_fd, /* where? */buf + buf_bytes, /* how much? */ sizeof(buf) - buf_bytes);
            } while (n == -1 && errno == EINTR);

            if (n > 0) {
                buf_bytes += static_cast<size_t>(n);

                // TODO: extract EVERY complete frame now in buf.
                //   - enough bytes to decode the 2-byte length?
                //   - whole frame present (header + length)?
                //   - echo it with write_all(client_fd, ...)
                //   - memmove the remainder to the front, adjust buf_bytes
                //   - repeat until no complete frame remains
                
                // only start if we can get a valid size for first length
                while (buf_bytes >= HEADER_LEN) {
                    // check frame length to expect
                    uint16_t cur_frame_size = static_cast<uint16_t>((buf[0] << 8) | buf[1]);
                    if (buf_bytes >= (HEADER_LEN + cur_frame_size)) {
                        bool w = write_all(client_fd, buf, HEADER_LEN + cur_frame_size);

                        if (w == false) {
                            connected = false;
                            break;
                        }

                        buf_bytes -= (HEADER_LEN + cur_frame_size);
                        std::memmove(buf, buf + HEADER_LEN + cur_frame_size, buf_bytes);
                    } else {
                        break; // valid frame not present
                    }
                }

            } else if (n == 0) {
                std::cout << "client disconnected\n";
                connected = false;
            } else {
                std::cerr << "read: " << std::strerror(errno) << "\n";
                connected = false;
            }
        }
        close(client_fd);
    }
    return 0;
}