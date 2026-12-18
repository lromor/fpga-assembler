/*
 * Copyright (C) 2017-2020  The Project X-Ray Authors.
 *
 * Use of this source code is governed by a ISC-style
 * license that can be found in the LICENSE file or at
 * https://opensource.org/licenses/ISC
 *
 * SPDX-License-Identifier: ISC
 */

#include "fpga/xilinx/configuration.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <optional>
#include <utility>

#include "absl/log/check.h"
#include "absl/status/status.h"
#include "fpga/xilinx/arch-types.h"
#include "fpga/xilinx/arch-xc7-configuration-packet.h"
#include "fpga/xilinx/bit-ops.h"
#include "fpga/xilinx/configuration-packet.h"

namespace fpga {
namespace xilinx {
template <>
void Configuration<Architecture::kXC7>::CreateConfigurationPackage(
  ConfigurationPackage &out_packets, const PacketData &packet_data,
  std::optional<Part> &part) {
  // Initialization sequence
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kTIMER,
      {0x0}));
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kWBSTAR,
      {0x0}));
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCMD,
      {static_cast<uint32_t>(xc7::Command::kNOP)}));
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCMD,
      {static_cast<uint32_t>(xc7::Command::kRCRC)}));
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kUNKNOWN,
      {0x0}));

  // Configuration Options 0
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCOR0,
      {static_cast<uint32_t>(
        xc7::ConfigurationOptions0Value()
          .SetAddPipelineStageForDoneIn(true)
          .SetReleaseDonePinAtStartupCycle(
            xc7::ConfigurationOptions0Value::SignalReleaseCycle::Phase4)
          .SetStallAtStartupCycleUntilDciMatch(
            xc7::ConfigurationOptions0Value::StallCycle::NoWait)
          .SetStallAtStartupCycleUntilMmcmLock(
            xc7::ConfigurationOptions0Value::StallCycle::NoWait)
          .SetReleaseGtsSignalAtStartupCycle(
            xc7::ConfigurationOptions0Value::SignalReleaseCycle::Phase5)
          .SetReleaseGweSignalAtStartupCycle(
            xc7::ConfigurationOptions0Value::SignalReleaseCycle::Phase6))}));

  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCOR1,
      {0x0}));
  CHECK(part.has_value());
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kIDCODE,
      {part->idcode()}));
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCMD,
      {static_cast<uint32_t>(xc7::Command::kSWITCH)}));
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kMASK,
      {0x401}));
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCTL0,
      {0x501}));
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kMASK,
      {0x0}));
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCTL1,
      {0x0}));
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kFAR, {0x0}));
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCMD,
      {static_cast<uint32_t>(xc7::Command::kWCFG)}));
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());

  // Frame data write
  out_packets.emplace_back(new ConfigurationPacket(
    static_cast<uint32_t>(ConfigurationPacketType::kTYPE1),
    ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kFDRI, {}));
  out_packets.emplace_back(new ConfigurationPacket(
    static_cast<uint32_t>(ConfigurationPacketType::kTYPE2),
    ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kFDRI,
    packet_data));

  // Finalization sequence
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCMD,
      {static_cast<uint32_t>(xc7::Command::kRCRC)}));
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCMD,
      {static_cast<uint32_t>(xc7::Command::kGRESTORE)}));
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCMD,
      {static_cast<uint32_t>(xc7::Command::kLFRM)}));
  for (int ii = 0; ii < 100; ++ii) {
    out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  }
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCMD,
      {static_cast<uint32_t>(xc7::Command::kSTART)}));
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kFAR,
      {0x3be0000}));
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kMASK,
      {0x501}));
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCTL0,
      {0x501}));
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCMD,
      {static_cast<uint32_t>(xc7::Command::kRCRC)}));
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  out_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCMD,
      {static_cast<uint32_t>(xc7::Command::kDESYNC)}));
  for (int ii = 0; ii < 400; ++ii) {
    out_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  }
}

template <>
absl::Status Configuration<Architecture::kXC7>::AddSpiReadOptions(
  ConfigurationPackage &out_packets, int bus_width, bool address_32bit) {
  // BSPI: bits [9:8] are the bus width, the low byte is the read opcode the
  // device sends to the flash. These are the values Vivado writes: fast read
  // 0x0B, dual output 0x3B and quad output 0x6B, and their 4-byte-address
  // forms 0x0C, 0x3C and 0x6C.
  uint32_t width_field;
  uint32_t opcode;
  switch (bus_width) {
  case 1:
    width_field = 0;
    opcode = 0x0B;
    break;
  case 2:
    width_field = 1;
    opcode = 0x3B;
    break;
  case 4:
    width_field = 2;
    opcode = 0x6B;
    break;
  default: return absl::InvalidArgumentError("SPI bus width must be 1, 2 or 4");
  }
  if (address_32bit) {
    opcode += 1;
  }
  const uint32_t bspi = (width_field << 8) | opcode;

  // Vivado writes these right after the first NOP that follows the sync
  // word, which is the first packet CreateConfigurationPackage adds.
  ConfigurationPackage spi_packets;
  spi_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kBSPI,
      {bspi}));
  spi_packets.emplace_back(
    new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
      ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCMD,
      {static_cast<uint32_t>(xc7::Command::kBSPI_READ)}));
  spi_packets.emplace_back(new NopPacket<ConfigurationPacket>());
  const auto position =
    out_packets.empty() ? out_packets.end() : out_packets.begin() + 1;
  out_packets.insert(position, std::make_move_iterator(spi_packets.begin()),
                     std::make_move_iterator(spi_packets.end()));
  return absl::OkStatus();
}

template <>
absl::Status Configuration<Architecture::kXC7>::SetConfigRate(
  ConfigurationPackage &out_packets, int mhz) {
  // COR0[22:17] (OSCFSEL) for each BITSTREAM.CONFIG.CONFIGRATE value, as
  // Vivado 2025.2 and 2026.1 write it. The codes are not monotonic in the
  // rate, so they are listed rather than computed.
  static constexpr std::pair<int, uint32_t> kOscfsel[] = {
    {3, 0x00},  {6, 0x10},  {9, 0x01},  {12, 0x20}, {16, 0x11}, {22, 0x04},
    {26, 0x12}, {33, 0x21}, {40, 0x0B}, {50, 0x15}, {66, 0x18},
  };
  const auto *oscfsel =
    std::find_if(std::begin(kOscfsel), std::end(kOscfsel),
                 [mhz](const auto &entry) { return entry.first == mhz; });
  if (oscfsel == std::end(kOscfsel)) {
    return absl::InvalidArgumentError(
      "configuration rate must be one of 3, 6, 9, 12, 16, 22, 26, 33, 40, 50 "
      "or 66 MHz");
  }
  for (auto &packet : out_packets) {
    if (packet->opcode() == ConfigurationPacket::Opcode::kWrite &&
        packet->address() == ConfigurationRegister::kCOR0 &&
        packet->data().size() == 1) {
      const uint32_t cor0 =
        bit_field_set<uint32_t>(packet->data()[0], 22, 17, oscfsel->second);
      packet.reset(new ConfigurationPacketWithPayload<1, ConfigurationPacket>(
        ConfigurationPacket::Opcode::kWrite, ConfigurationRegister::kCOR0,
        {cor0}));
      return absl::OkStatus();
    }
  }
  return absl::InvalidArgumentError("configuration package has no COR0 write");
}
}  // namespace xilinx
}  // namespace fpga
