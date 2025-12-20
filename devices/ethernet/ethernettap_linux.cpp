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

/** @file Linux TUN/TAP Ethernet backend implementation. */

#ifdef __linux__

#include <devices/ethernet/ethernetbackend.h>
#include <loguru.hpp>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/if.h>
#include <linux/if_tun.h>

class EthernetTapLinux : public EthernetBackEnd {
public:
    EthernetTapLinux() = default;
    ~EthernetTapLinux() override { close(); }

    int open(const std::string& dev_name) override {
        struct ifreq ifr;

        // Open the clone device
        this->tap_fd = ::open("/dev/net/tun", O_RDWR);
        if (this->tap_fd < 0) {
            LOG_F(ERROR, "EthernetTap: cannot open /dev/net/tun: %s", strerror(errno));
            return -1;
        }

        // Configure as TAP (layer 2) without packet info header
        std::memset(&ifr, 0, sizeof(ifr));
        ifr.ifr_flags = IFF_TAP | IFF_NO_PI;
        if (!dev_name.empty()) {
            std::strncpy(ifr.ifr_name, dev_name.c_str(), IFNAMSIZ - 1);
        }

        if (ioctl(this->tap_fd, TUNSETIFF, &ifr) < 0) {
            LOG_F(ERROR, "EthernetTap: ioctl TUNSETIFF failed: %s", strerror(errno));
            ::close(this->tap_fd);
            this->tap_fd = -1;
            return -1;
        }

        // Set non-blocking mode
        int flags = fcntl(this->tap_fd, F_GETFL, 0);
        if (flags < 0 || fcntl(this->tap_fd, F_SETFL, flags | O_NONBLOCK) < 0) {
            LOG_F(WARNING, "EthernetTap: failed to set non-blocking mode: %s", strerror(errno));
        }

        LOG_F(INFO, "EthernetTap: interface %s opened (fd=%d)", ifr.ifr_name, this->tap_fd);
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

        struct pollfd pfd = { this->tap_fd, POLLIN, 0 };
        int ret = poll(&pfd, 1, 0);  // Non-blocking poll
        return ret > 0 && (pfd.revents & POLLIN);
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
    return std::make_unique<EthernetTapLinux>();
}

#endif // __linux__
