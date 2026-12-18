#ifndef FPGA_XILINX_BITSTREAM_H
#define FPGA_XILINX_BITSTREAM_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <ostream>
#include <string>

#include "absl/container/btree_map.h"
#include "absl/status/status.h"
#include "absl/status/statusor.h"
#include "absl/strings/string_view.h"
#include "fpga/database-parsers.h"
#include "fpga/xilinx/arch-types.h"
#include "fpga/xilinx/bitstream-writer.h"
#include "fpga/xilinx/configuration.h"
#include "fpga/xilinx/frames.h"

namespace fpga {
namespace xilinx {
// Bitstream settings that Vivado sets with BITSTREAM.CONFIG.* properties.
struct BitstreamOptions {
  // SPI flash bus width the device switches to after reading the start of the
  // bitstream: 1, 2 or 4 (SPI_BUSWIDTH). 0 adds no packets for it, as Vivado
  // does when the property is not set.
  int spi_buswidth = 0;
  // Read the SPI flash with 32-bit addresses (SPI_32BIT_ADDR). Without
  // spi_buswidth the bus width is 1, as in Vivado.
  bool spi_32bit_addr = false;
  // Master configuration clock rate in MHz (CONFIGRATE). 0 keeps the device
  // default, 3 MHz.
  int configrate = 0;
};

template <Architecture Arch>
class BitStream {
 private:
  using ArchType = ArchitectureType<Arch>;
  using FrameWords = ArchType::FrameWords;
  using FrameAddress = ArchType::FrameAddress;
  using ConfigurationPackage = ArchType::ConfigurationPackage;
  using Part = ArchType::Part;
  using FramesType = Frames<Arch>;
  using ConfigurationType = Configuration<Arch>;
  using BitstreamWriterType = BitstreamWriter<Arch>;

 public:
  template <typename FramesData>
  static absl::Status Encode(const fpga::Part &part,
                             absl::string_view part_name,
                             absl::string_view source_name,
                             const FramesData &frames_data, std::ostream &out,
                             const BitstreamOptions &options = {}) {
    absl::btree_map<FrameAddress, FrameWords> converted_frames;
    for (const auto &address_words_pair : frames_data) {
      converted_frames.emplace(address_words_pair.first,
                               address_words_pair.second);
    }
    constexpr absl::string_view kGeneratorName = "fpga-assembler";
    FramesType frames(converted_frames);
    absl::StatusOr<Part> xilinx_part_status = Part::FromPart(part);
    if (!xilinx_part_status.ok()) {
      return xilinx_part_status.status();
    }
    std::optional<Part> xilinx_part = xilinx_part_status.value();
    frames.AddMissingFrames(xilinx_part);
    // Create data for the type 2 configuration packet with
    // information about all frames
    typename ConfigurationType::PacketData configuration_packet_data(
      ConfigurationType::CreateType2ConfigurationPacketData(frames.GetFrames(),
                                                            xilinx_part));

    // Put together a configuration package
    ConfigurationPackage configuration_package;
    ConfigurationType::CreateConfigurationPackage(
      configuration_package, configuration_packet_data, xilinx_part);
    size_t extra_padding_words = 0;
    if (options.spi_buswidth != 0 || options.spi_32bit_addr ||
        options.configrate != 0) {
      if constexpr (Arch == Architecture::kXC7) {
        if (options.spi_buswidth != 0 || options.spi_32bit_addr) {
          const absl::Status status = ConfigurationType::AddSpiReadOptions(
            configuration_package,
            options.spi_buswidth != 0 ? options.spi_buswidth : 1,
            options.spi_32bit_addr);
          if (!status.ok()) {
            return status;
          }
        }
        if (options.configrate != 0) {
          const absl::Status status = ConfigurationType::SetConfigRate(
            configuration_package, options.configrate);
          if (!status.ok()) {
            return status;
          }
        }
        // Vivado pads a bitstream for 32-bit SPI addresses with 256 more
        // 0xFF bytes before the bus width detection pattern.
        if (options.spi_32bit_addr) {
          extra_padding_words = 256 / sizeof(uint32_t);
        }
      } else {
        return absl::InvalidArgumentError(
          "SPI bus width, 32-bit SPI addresses and the configuration rate are "
          "only supported for XC7");
      }
    }

    // Write bitstream
    auto bitstream_writer = BitstreamWriterType(configuration_package);
    if (bitstream_writer.writeBitstream(
          configuration_package, std::string(part_name),
          std::string(source_name), std::string(kGeneratorName), out,
          extra_padding_words)) {
      return absl::InternalError("failed generating bitstream");
    }
    return absl::OkStatus();
  }
};
}  // namespace xilinx
}  // namespace fpga
#endif  // FPGA_XILINX_BITSTREAM_H
