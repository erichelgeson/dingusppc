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

/** @file Media Access Controller for Ethernet (MACE) emulation. */

#include <core/timermanager.h>
#include <devices/common/dbdma.h>
#include <devices/common/hwinterrupt.h>
#include <devices/deviceregistry.h>
#include <devices/ethernet/mace.h>
#include <machines/machineproperties.h>
#include <loguru.hpp>

#include <cinttypes>
#include <cstring>

using namespace MaceEnet;

// Polling interval for incoming packets (2ms)
constexpr uint64_t RX_POLL_INTERVAL_NS = 2000000;

MaceController::MaceController(uint16_t id) {
    this->chip_id = id;
    this->set_name("MACE");
    this->supports_types(HWCompType::MMIO_DEV | HWCompType::ETHER_MAC);
    std::memset(this->tx_buffer, 0, sizeof(this->tx_buffer));
    std::memset(this->rx_buffer, 0, sizeof(this->rx_buffer));
}

MaceController::~MaceController() {
    stop_rx_polling();
}

uint8_t MaceController::read(uint8_t reg_offset)
{
    switch(reg_offset) {
    case MaceReg::Rcv_Frame_Ctrl:
        return this->rcv_fc;
    case MaceReg::Interrupt: {
        uint8_t ret_val = this->int_stat;
        this->int_stat = 0;
        LOG_F(9, "%s: all interrupt flags cleared", this->name.c_str());
        return ret_val;
    }
    case MaceReg::Interrupt_Mask:
        return this->int_mask;
    case MaceReg::BIU_Config_Ctrl:
        return this->biu_ctrl;
    case MaceReg::Chip_ID_Lo:
        return this->chip_id & 0xFFU;
    case MaceReg::Chip_ID_Hi:
        return (this->chip_id >> 8) & 0xFFU;
    default:
        LOG_F(INFO, "%s: reading from register %d", this->name.c_str(), reg_offset);
    }

    return 0;
}

void MaceController::write(uint8_t reg_offset, uint8_t value)
{
    switch(reg_offset) {
    case MaceReg::Rcv_Frame_Ctrl:
        this->rcv_fc = value;
        break;
    case MaceReg::Interrupt_Mask:
        this->int_mask = value;
        break;
    case MaceReg::MAC_Config_Ctrl:
        this->mac_cfg = value;
        break;
    case MaceReg::BIU_Config_Ctrl:
        if (value & BIU_SWRST) {
            LOG_F(INFO, "%s: soft reset asserted", this->name.c_str());
            value &= ~BIU_SWRST; // acknowledge soft reset
        }
        this->biu_ctrl = value;
        break;
    case MaceReg::PLS_Config_Ctrl:
        if (value != 7)
            LOG_F(WARNING, "%s: unsupported transceiver interface 0x%X in PLSCC",
                  this->name.c_str(), value);
        break;
    case MaceReg::Int_Addr_Config:
        if ((value & IAC_LOGADDR) && (value & IAC_PHYADDR))
            value &= ~IAC_PHYADDR;
        if (value & (IAC_LOGADDR | IAC_PHYADDR))
            this->addr_ptr = 0;
        this->addr_cfg = value;
        break;
    case MaceReg::Log_Addr_Flt:
        if (this->addr_cfg & IAC_LOGADDR) {
            uint64_t mask = ~(0xFFULL << (this->addr_ptr * 8));
            this->log_addr = (this->log_addr & mask) | ((uint64_t)value << (this->addr_ptr * 8));
            if (++this->addr_ptr >= 8) {
                this->addr_cfg &= ~IAC_LOGADDR;
                this->addr_ptr = 0;
            }
        }
        break;
    case MaceReg::Phys_Addr:
        if (this->addr_cfg & IAC_PHYADDR) {
            uint64_t mask = ~(0xFFULL << (this->addr_ptr * 8));
            this->phys_addr = (this->phys_addr & mask) | ((uint64_t)value << (this->addr_ptr * 8));
            if (++this->addr_ptr >= 6) {
                this->addr_cfg &= ~IAC_PHYADDR;
                this->addr_ptr = 0;
                LOG_F(INFO, "%s: MAC address set to %02X:%02X:%02X:%02X:%02X:%02X",
                      this->name.c_str(),
                      (uint8_t)(this->phys_addr),
                      (uint8_t)(this->phys_addr >> 8),
                      (uint8_t)(this->phys_addr >> 16),
                      (uint8_t)(this->phys_addr >> 24),
                      (uint8_t)(this->phys_addr >> 32),
                      (uint8_t)(this->phys_addr >> 40));
            }
        }
        break;
    default:
        LOG_F(INFO, "%s: writing 0x%X to register %d", this->name.c_str(),
              value, reg_offset);
    }
}

// DmaDevice interface - called by DBDMA to get data from device (for TX)
int MaceController::xfer_from(uint8_t *buf, int len) {
    // For TX, the DMA is pushing data TO us, then we send it out
    // This method is called when DMA wants to read FROM us
    // For ethernet TX, we accumulate in tx_buffer, then send on complete
    int bytes_to_copy = std::min(len, this->tx_pos);
    if (bytes_to_copy > 0) {
        std::memcpy(buf, this->tx_buffer, bytes_to_copy);
    }
    return bytes_to_copy;
}

void MaceController::set_backend(std::unique_ptr<EthernetBackEnd> be) {
    this->backend = std::move(be);
    if (this->backend && this->backend->is_open()) {
        LOG_F(INFO, "%s: TAP backend connected", this->name.c_str());
        start_rx_polling();
    }
}

void MaceController::set_rx_dma(DMAChannel* dma) {
    this->rx_dma = dma;
}

void MaceController::set_int_ctrl(InterruptCtrl* ctrl, uint64_t irq) {
    this->int_ctrl = ctrl;
    this->irq_id = irq;
}

void MaceController::dma_tx_start() {
    LOG_F(9, "%s: TX DMA started", this->name.c_str());
    this->tx_pos = 0;
}

void MaceController::dma_tx_stop() {
    LOG_F(9, "%s: TX DMA stopped", this->name.c_str());
}

void MaceController::dma_tx_complete() {
    // Called when OUTPUT_LAST completes - send the accumulated frame
    if (this->tx_pos > 0 && this->backend && this->backend->is_open()) {
        int sent = this->backend->send_packet(this->tx_buffer, this->tx_pos);
        if (sent > 0) {
            LOG_F(9, "%s: sent %d byte packet", this->name.c_str(), sent);
        } else {
            LOG_F(WARNING, "%s: failed to send %d byte packet", this->name.c_str(), this->tx_pos);
        }
    }
    this->tx_pos = 0;
    raise_interrupt(INT_XMTINT);
}

void MaceController::start_rx_polling() {
    if (this->poll_timer_id != 0)
        return;

    this->poll_timer_id = TimerManager::get_instance()->add_cyclic_timer(
        RX_POLL_INTERVAL_NS,
        [this]() { this->poll_rx_packets(); }
    );
    LOG_F(INFO, "%s: RX polling started", this->name.c_str());
}

void MaceController::stop_rx_polling() {
    if (this->poll_timer_id != 0) {
        TimerManager::get_instance()->cancel_timer(this->poll_timer_id);
        this->poll_timer_id = 0;
        LOG_F(INFO, "%s: RX polling stopped", this->name.c_str());
    }
}

void MaceController::poll_rx_packets() {
    if (!this->backend || !this->backend->is_open())
        return;

    // Check if RX DMA is active
    if (!this->rx_dma || !this->rx_dma->is_in_active())
        return;

    // Process available packets
    while (this->backend->has_packet()) {
        int len = this->backend->recv_packet(this->rx_buffer, sizeof(this->rx_buffer));
        if (len > 0) {
            LOG_F(9, "%s: received %d byte packet", this->name.c_str(), len);

            // Push to RX DMA channel
            int pushed = this->rx_dma->push_data((char*)this->rx_buffer, len);
            if (pushed != len) {
                LOG_F(WARNING, "%s: DMA only accepted %d of %d bytes",
                      this->name.c_str(), pushed, len);
            }

            // Signal end of packet and raise interrupt
            this->rx_dma->end_push_data();
            raise_interrupt(INT_RCVINT);
        }
    }
}

void MaceController::raise_interrupt(uint8_t status) {
    this->int_stat |= status;

    // Check if this interrupt is masked (0 = enabled in MACE)
    if (!(this->int_mask & status)) {
        if (this->int_ctrl) {
            this->int_ctrl->ack_int(this->irq_id, 1);
        }
    }
}

static const PropMap Mace_Properties = {
    {"tap_dev", new StrProperty("")},
};

static const DeviceDescription Mace_Descriptor = {
    MaceController::create, {}, Mace_Properties, HWCompType::MMIO_DEV | HWCompType::ETHER_MAC
};

REGISTER_DEVICE(Mace, Mace_Descriptor);
