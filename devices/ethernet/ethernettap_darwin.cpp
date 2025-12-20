/*
DingusPPC - The Experimental PowerPC Macintosh emulator
Copyright (C) 2018-25 divingkatae and maximum
                      (theweirdo)     spatium

(Contact divingkatae#1017 or powermax#2286 on Discord for more info)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

/** @file macOS TAP Ethernet backend implementation. */

#ifdef __APPLE__

#include <devices/ethernet/ethernetbackend.h>
#include <loguru.hpp>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/select.h>
#include <unistd.h>

class EthernetTapDarwin : public EthernetBackEnd {
public:
    EthernetTapDarwin() = default;
    ~EthernetTapDarwin() override { close(); }

    int open(const std::string& dev_name) override {
        // macOS uses /dev/tapN devices (requires tuntaposx or similar)
        std::string dev_path = "/dev/" + dev_name;

        this->tap_fd = ::open(dev_path.c_str(), O_RDWR);
        if (this->tap_fd < 0) {
            LOG_F(ERROR, "EthernetTap: cannot open %s: %s", dev_path.c_str(), strerror(errno));
            return -1;
        }

        // Set non-blocking mode
        int flags = fcntl(this->tap_fd, F_GETFL, 0);
        if (flags < 0 || fcntl(this->tap_fd, F_SETFL, flags | O_NONBLOCK) < 0) {
            LOG_F(WARNING, "EthernetTap: failed to set non-blocking mode: %s", strerror(errno));
        }

        LOG_F(INFO, "EthernetTap: %s opened (fd=%d)", dev_path.c_str(), this->tap_fd);
        this->opened = true;
        return 0;
    }

    void close() override {
        if (this->tap_fd >= 0) {
            ::close(this->tap_fd);
            this->tap_fd = -1;
            this->opened = false;
            LOG_F(INFO, "EthernetTap: interface closed");
        }
    }

    bool has_packet() override {
        if (this->tap_fd < 0) return false;

        fd_set read_fds;
        struct timeval tv = { 0, 0 };  // Non-blocking

        FD_ZERO(&read_fds);
        FD_SET(this->tap_fd, &read_fds);

        int ret = select(this->tap_fd + 1, &read_fds, nullptr, nullptr, &tv);
        return ret > 0 && FD_ISSET(this->tap_fd, &read_fds);
    }

    int recv_packet(uint8_t* buf, int max_len) override {
        if (this->tap_fd < 0) return -1;

        ssize_t len = read(this->tap_fd, buf, max_len);
        if (len < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return 0;  // No data available
            }
            LOG_F(ERROR, "EthernetTap: read error: %s", strerror(errno));
            return -1;
        }
        return static_cast<int>(len);
    }

    int send_packet(const uint8_t* buf, int len) override {
        if (this->tap_fd < 0) return -1;

        ssize_t written = write(this->tap_fd, buf, len);
        if (written < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                LOG_F(WARNING, "EthernetTap: write would block, packet dropped");
                return 0;
            }
            LOG_F(ERROR, "EthernetTap: write error: %s", strerror(errno));
            return -1;
        }
        return static_cast<int>(written);
    }

    bool is_open() const override {
        return this->opened && this->tap_fd >= 0;
    }

private:
    int  tap_fd = -1;
    bool opened = false;
};

std::unique_ptr<EthernetBackEnd> create_ethernet_backend() {
    return std::make_unique<EthernetTapDarwin>();
}

#endif // __APPLE__
