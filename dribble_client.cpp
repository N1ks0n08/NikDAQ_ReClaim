#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <cstdint>
#include <iostream>

constexpr uint16_t PORT       = 6969;
constexpr size_t   HEADER_LEN = 2;

// write all n bytes, handling partial writes and EINTR.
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

// send n bytes one at a time, 50ms apart, to force fragmentation.
static bool write_dribbled(int fd, const uint8_t* data, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        if (!write_all(fd, data + i, 1)) return false;
        usleep(50000);
    }
    return true;
}

// [2-byte BE length][1-byte type][payload]; length counts type + payload.
// returns bytes written to dst.
static size_t build_frame(uint8_t* dst, uint8_t type,
                          const char* payload, uint16_t payload_len) {
    uint16_t frame_len = static_cast<uint16_t>(1 + payload_len);
    dst[0] = static_cast<uint8_t>((frame_len >> 8) & 0xFF);
    dst[1] = static_cast<uint8_t>(frame_len & 0xFF);
    dst[2] = type;
    std::memcpy(dst + 3, payload, payload_len);
    return HEADER_LEN + frame_len;
}

int main(int argc, char** argv) {
    const bool dribble = (argc > 1 && std::strcmp(argv[1], "--dribble") == 0);

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) {
        std::cerr << "socket: " << std::strerror(errno) << "\n";
        return 1;
    }

    sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(PORT);
    if (inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr) != 1) {
        std::cerr << "inet_pton failed\n";
        return 1;
    }

    if (connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == -1) {
        std::cerr << "connect: " << std::strerror(errno) << "\n";
        return 1;
    }
    std::cout << "connected (" << (dribble ? "dribbled" : "single write") << ")\n";

    // ---- build two frames back to back ----
    uint8_t buf[256];
    size_t  total = 0;
    total += build_frame(buf + total, 'U', "S24 GC",    6);
    total += build_frame(buf + total, 'U', "1000 WINS", 9);

    // ---- send ----
    bool ok = dribble ? write_dribbled(fd, buf, total)
                      : write_all(fd, buf, total);
    if (!ok) {
        std::cerr << "send failed\n";
        close(fd);
        return 1;
    }

    // ---- read the echo back ----
    uint8_t recv_buf[sizeof(buf)];
    size_t  buf_bytes = 0;
    bool    err = false;

    while (buf_bytes < total) {
        ssize_t n;
        do {
            n = read(fd, recv_buf + buf_bytes, total - buf_bytes);
        } while (n == -1 && errno == EINTR);

        if (n > 0) {
            buf_bytes += static_cast<size_t>(n);
        } else if (n == 0) {
            std::cerr << "server disconnected after " << buf_bytes
                      << " of " << total << " bytes\n";
            err = true;
            break;
        } else {
            std::cerr << "read: " << std::strerror(errno) << "\n";
            err = true;
            break;
        }
    }

    if (err) {
        std::cout << "ERROR DURING READ/WRITE\n";
    } else if (std::memcmp(buf, recv_buf, total) == 0) {
        std::cout << "PASSED (" << total << " bytes)\n";
    } else {
        std::cout << "FAILED: echo differs\n";
    }

    close(fd);
    return 0;
}