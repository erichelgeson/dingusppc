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

/** @file Ethernet backend fallback for unsupported platforms. */

// Only compile this if we're not on Linux or macOS
#if !defined(__linux__) && !defined(__APPLE__)

#include <devices/ethernet/ethernetbackend.h>
#include <loguru.hpp>

std::unique_ptr<EthernetBackEnd> create_ethernet_backend() {
    LOG_F(WARNING, "EthernetBackend: TAP networking not supported on this platform");
    return std::make_unique<EthernetNull>();
}

#endif
