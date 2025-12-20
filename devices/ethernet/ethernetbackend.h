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

/** @file Ethernet backend definitions. */

#ifndef ETHERNET_BACKEND_H
#define ETHERNET_BACKEND_H

#include <cinttypes>
#include <memory>
#include <string>

constexpr int ETHER_MTU = 1518;  // Maximum Ethernet frame size

/** Interface for Ethernet I/O backends. */
class EthernetBackEnd {
public:
    EthernetBackEnd() = default;
    virtual ~EthernetBackEnd() = default;

    /** Open the backend device. Returns 0 on success, -1 on error. */
    virtual int open(const std::string& dev_name) = 0;

    /** Close the backend device. */
    virtual void close() = 0;

    /** Check if a packet is available for reading. */
    virtual bool has_packet() = 0;

    /** Receive a packet. Returns bytes read, or -1 on error. */
    virtual int recv_packet(uint8_t* buf, int max_len) = 0;

    /** Send a packet. Returns bytes written, or -1 on error. */
    virtual int send_packet(const uint8_t* buf, int len) = 0;

    /** Check if the backend is open and ready. */
    virtual bool is_open() const = 0;
};

/** Null Ethernet backend - does nothing, used as fallback. */
class EthernetNull : public EthernetBackEnd {
public:
    EthernetNull() = default;
    ~EthernetNull() override = default;

    int open(const std::string& dev_name) override { return 0; }
    void close() override {}
    bool has_packet() override { return false; }
    int recv_packet(uint8_t* buf, int max_len) override { return 0; }
    int send_packet(const uint8_t* buf, int len) override { return len; }
    bool is_open() const override { return false; }
};

/** Factory function to create the appropriate backend for this platform. */
std::unique_ptr<EthernetBackEnd> create_ethernet_backend();

#endif // ETHERNET_BACKEND_H
