/*
 * Copyright (C) 2017-2020  The Project X-Ray Authors.
 *
 * Use of this source code is governed by a ISC-style
 * license that can be found in the LICENSE file or at
 * https://opensource.org/licenses/ISC
 *
 * SPDX-License-Identifier: ISC
 */
/*
 * Takes in a collection of ConfigurationPacket and writes them to specified
 * file This includes the following: -Bus auto detection -Sync Word -FPGA
 * configuration
 */
#ifndef FPGA_XILINX_BITSTREAM_WRITER_H
#define FPGA_XILINX_BITSTREAM_WRITER_H
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"
#include "absl/time/clock.h"
#include "absl/time/time.h"
#include "absl/types/span.h"
#include "fpga/xilinx/arch-types.h"
#include "fpga/xilinx/arch-xc7-configuration-packet.h"

namespace fpga {
namespace xilinx {
uint32_t PacketHeader(const xc7::ConfigurationPacket &packet);

// Writes out the complete Xilinx bitstream including
// header, sync word and configuration sequence.
template <Architecture Arch>
class BitstreamWriter {
 private:
  using ArchType = ArchitectureType<Arch>;
  using FrameWords = ArchType::FrameWords;
  using FrameAddress = ArchType::FrameAddress;
  using ConfigurationPacket = ArchType::ConfigurationPacket;
  using ConfigurationPackage = ArchType::ConfigurationPackage;
  using ConfigurationRegister = ArchType::ConfigurationRegister;

 public:
  using header_t = std::vector<uint32_t>;
  using packets_t = std::vector<std::unique_ptr<ConfigurationPacket>>;
  using BitstreamHeader = std::vector<uint8_t>;
  // Only defined if a packet exists
  using op_data_t = std::optional<absl::Span<const uint32_t>>;
  using data_iterator_t = absl::Span<const uint32_t>::iterator;
  using itr_value_type = uint32_t;

  class packet_iterator {
   public:
    using iterator_category = std::input_iterator_tag;
    using value_type = BitstreamWriter::itr_value_type;
    using difference_type = std::ptrdiff_t;
    using pointer = value_type *;
    using reference = value_type &;

    packet_iterator &operator++();

    bool operator==(const packet_iterator &other) const;
    bool operator!=(const packet_iterator &other) const;

    itr_value_type operator*() const;
    itr_value_type operator->() const;

    using state_t = enum {
      STATE_HEADER = 1,
      STATE_DATA = 2,
      STATE_END = 3,
    };

   protected:
    explicit packet_iterator(const ConfigurationPacket *packet, state_t state,
                             data_iterator_t itr_data);

   private:
    friend class iterator;
    friend BitstreamWriter;

    // Data iterators
    // First over the fixed header, then the configuration data
    state_t state_;
    // Over packet.data()
    data_iterator_t itr_data_;

    const ConfigurationPacket *packet_;
  };

  class iterator {
   public:
    using iterator_category = std::input_iterator_tag;
    using value_type = BitstreamWriter::itr_value_type;
    using difference_type = std::ptrdiff_t;
    using pointer = value_type *;
    using reference = value_type &;

    iterator &operator++();

    bool operator==(const iterator &other) const;
    bool operator!=(const iterator &other) const;

    itr_value_type operator*() const;
    itr_value_type operator->() const;

    packet_iterator packet_begin();
    packet_iterator packet_end();

   protected:
    explicit iterator(header_t::iterator itr_header, const packets_t &packets,
                      typename packets_t::const_iterator itr_packets,
                      std::optional<packet_iterator> op_itr_packet);

   private:
    friend BitstreamWriter;
    // Data iterators
    // First over the fixed header, then the configuration data
    header_t::iterator itr_header_;
    const packets_t &packets_;
    typename packets_t::const_iterator itr_packets_;
    std::optional<packet_iterator> op_itr_packet_;
  };

  explicit BitstreamWriter(const packets_t &packets) : packets_(packets) {}

  // Writes out the complete bitstream for Xilinx FPGA based on
  // the Configuration Package which holds the complete programming
  // sequence. extra_padding_words adds that many 0xFFFFFFFF words before the
  // bus width detection pattern; Vivado adds 64 of them (256 bytes) for
  // BITSTREAM.CONFIG.SPI_32BIT_ADDR.
  int writeBitstream(const typename ArchType::ConfigurationPackage &packets,
                     const std::string &part_name,
                     const std::string &source_name,
                     const std::string &generator_name, std::ostream &out,
                     size_t extra_padding_words = 0);
  iterator begin();
  iterator end();

 private:
  static header_t header_;
  const packets_t &packets_;

  // Creates a Xilinx bit header which is mostly a
  // Tag-Length-Value(TLV) format documented here:
  // http://www.fpga-faq.com/FAQ_Pages/0026_Tell_me_about_bit_files.htm
  //
  // The last field ('e') holds the length in bytes of the configuration data
  // that follows the header.
  BitstreamHeader create_header(const std::string &part_name,
                                const std::string &source_name,
                                const std::string &generator_name,
                                uint32_t data_length);
};

template <Architecture Arch>
int BitstreamWriter<Arch>::writeBitstream(const ConfigurationPackage &packets,
                                          const std::string &part_name,
                                          const std::string &source_name,
                                          const std::string &generator_name,
                                          std::ostream &out,
                                          size_t extra_padding_words) {
  // The header holds the length of the configuration data. Compute it before
  // writing anything, because the output stream is not always seekable: it is
  // not when it is a pipe, and std::cout on macOS is not even when it is
  // redirected to a file. Patching the length in afterwards does not work then.
  BitstreamWriter<Arch> out_bitstream_writer(packets);
  constexpr int bytes_per_word = sizeof(typename FrameWords::value_type);
  const auto num_words =
    static_cast<uint64_t>(
      std::distance(out_bitstream_writer.begin(), out_bitstream_writer.end())) +
    extra_padding_words;
  const uint64_t length_of_data = num_words * bytes_per_word;
  if (length_of_data > UINT32_MAX) {
    std::cerr << "Configuration data is too long for the bitstream header\n";
    return 1;
  }

  BitstreamHeader bit_header(
    create_header(part_name, source_name, generator_name,
                  static_cast<uint32_t>(length_of_data)));
  out.write(reinterpret_cast<const char *>(bit_header.data()),
            bit_header.size());

  for (size_t word = 0; word < extra_padding_words; word++) {
    for (int byte = 0; byte < bytes_per_word; byte++) {
      out.put(static_cast<char>(0xFF));
    }
  }
  for (uint32_t word : out_bitstream_writer) {
    for (int byte = bytes_per_word - 1; byte >= 0; byte--) {
      out.put((word >> (byte * 8)) & 0xFF);
    }
  }

  return out ? 0 : 1;
}

template <Architecture Arch>
typename BitstreamWriter<Arch>::BitstreamHeader
BitstreamWriter<Arch>::create_header(const std::string &part_name,
                                     const std::string &source_name,
                                     const std::string &generator_name,
                                     uint32_t data_length) {
  // Sync header
  BitstreamHeader bit_header{0x0,  0x9,  0x0f, 0xf0, 0x0f, 0xf0, 0x0f,
                             0xf0, 0x0f, 0xf0, 0x00, 0x00, 0x01, 'a'};
  auto build_source = absl::StrCat(source_name, ";Generator=" + generator_name);
  bit_header.push_back(static_cast<uint8_t>((build_source.size() + 1) >> 8));
  bit_header.push_back(static_cast<uint8_t>(build_source.size() + 1));
  bit_header.insert(bit_header.end(), build_source.begin(), build_source.end());
  bit_header.push_back(0x0);

  // Source file.
  bit_header.push_back('b');
  bit_header.push_back(static_cast<uint8_t>((part_name.size() + 1) >> 8));
  bit_header.push_back(static_cast<uint8_t>(part_name.size() + 1));
  bit_header.insert(bit_header.end(), part_name.begin(), part_name.end());
  bit_header.push_back(0x0);

  // Build timestamp.
  auto build_time = absl::Now();
  auto build_date_string =
    absl::FormatTime("%E4Y/%m/%d", build_time, absl::UTCTimeZone());
  auto build_time_string =
    absl::FormatTime("%H:%M:%S", build_time, absl::UTCTimeZone());

  bit_header.push_back('c');
  bit_header.push_back(
    static_cast<uint8_t>((build_date_string.size() + 1) >> 8));
  bit_header.push_back(static_cast<uint8_t>(build_date_string.size() + 1));
  bit_header.insert(bit_header.end(), build_date_string.begin(),
                    build_date_string.end());
  bit_header.push_back(0x0);

  bit_header.push_back('d');
  bit_header.push_back(
    static_cast<uint8_t>((build_time_string.size() + 1) >> 8));
  bit_header.push_back(static_cast<uint8_t>(build_time_string.size() + 1));
  bit_header.insert(bit_header.end(), build_time_string.begin(),
                    build_time_string.end());
  bit_header.push_back(0x0);
  bit_header.push_back('e');
  for (int byte = 3; byte >= 0; byte--) {
    bit_header.push_back(static_cast<uint8_t>(data_length >> (byte * 8)));
  }
  return bit_header;
}

template <Architecture Arch>
typename BitstreamWriter<Arch>::packet_iterator
BitstreamWriter<Arch>::iterator::packet_begin() {
  // itr_packets = packets.begin();
  const ConfigurationPacket &packet = **itr_packets_;

  return BitstreamWriter::packet_iterator(
    &packet, BitstreamWriter::packet_iterator::STATE_HEADER,
    packet.data().begin());
}

template <Architecture Arch>
typename BitstreamWriter<Arch>::packet_iterator
BitstreamWriter<Arch>::iterator::packet_end() {
  const ConfigurationPacket &packet = **itr_packets_;

  return BitstreamWriter<Arch>::packet_iterator(
    &packet, BitstreamWriter::packet_iterator::STATE_END,
    // Essentially ignored
    packet.data().end());
}

template <Architecture Arch>
BitstreamWriter<Arch>::packet_iterator::packet_iterator(
  const ConfigurationPacket *packet, state_t state, data_iterator_t itr_data)
    : state_(state), itr_data_(itr_data), packet_(packet) {}

template <Architecture Arch>
typename BitstreamWriter<Arch>::packet_iterator &
BitstreamWriter<Arch>::packet_iterator::operator++() {
  if (state_ == STATE_HEADER) {
    itr_data_ = packet_->data().begin();
    if (itr_data_ == packet_->data().end()) {
      state_ = STATE_END;
    } else {
      state_ = STATE_DATA;
    }
  } else if (state_ == STATE_DATA) {
    /// Advance. data must be valid while not at end
    itr_data_++;
    // Reached this end of this packet?
    if (itr_data_ == packet_->data().end()) {
      state_ = STATE_END;
    }
  }
  return *this;
}

template <Architecture Arch>
bool BitstreamWriter<Arch>::packet_iterator::operator==(
  const packet_iterator &other) const {
  return state_ == other.state_ && itr_data_ == other.itr_data_;
}

template <Architecture Arch>
bool BitstreamWriter<Arch>::packet_iterator::operator!=(
  const packet_iterator &other) const {
  return !(*this == other);
}

template <Architecture Arch>
typename BitstreamWriter<Arch>::itr_value_type
BitstreamWriter<Arch>::packet_iterator::operator*() const {
  if (state_ == STATE_HEADER) {
    return PacketHeader(*packet_);
  }
  if (state_ == STATE_DATA) {
    return *itr_data_;
  }
  CHECK(false) << "unreachable state";
}

template <Architecture Arch>
typename BitstreamWriter<Arch>::itr_value_type
BitstreamWriter<Arch>::packet_iterator::operator->() const {
  return *(*this);
}

template <Architecture Arch>
typename BitstreamWriter<Arch>::iterator BitstreamWriter<Arch>::begin() {
  typename packets_t::const_iterator itr_packets = packets_.begin();
  std::optional<packet_iterator> op_packet_itr;

  // May have no packets
  if (itr_packets != packets_.end()) {
    // op_packet_itr = packet_begin();
    // FIXME: de-duplicate this
    const ConfigurationPacket &packet = **itr_packets;
    packet_iterator packet_itr = packet_iterator(
      &packet, packet_iterator::STATE_HEADER, packet.data().begin());
    op_packet_itr = packet_itr;
  }
  return iterator(header_.begin(), packets_, itr_packets, op_packet_itr);
}

template <Architecture Arch>
typename BitstreamWriter<Arch>::iterator BitstreamWriter<Arch>::end() {
  return iterator(header_.end(), packets_, packets_.end(),
                  std::optional<packet_iterator>());
}

template <Architecture Arch>
BitstreamWriter<Arch>::iterator::iterator(
  header_t::iterator itr_header,
  const typename BitstreamWriter<Arch>::packets_t &packets,
  typename BitstreamWriter<Arch>::packets_t::const_iterator itr_packets,
  std::optional<packet_iterator> itr_packet)
    : itr_header_(itr_header),
      packets_(packets),
      itr_packets_(itr_packets),
      op_itr_packet_(itr_packet) {}

template <Architecture Arch>
typename BitstreamWriter<Arch>::iterator &
BitstreamWriter<Arch>::iterator::operator++() {
  // Still generating header?
  if (itr_header_ != header_.end()) {
    itr_header_++;
    // Finished header?
    // Will advance to initialized itr_packets value
    // XXX: maybe should just overwrite here
    if (itr_header_ == header_.end()) {
      itr_packets_ = packets_.begin();
      if (itr_packets_ != packets_.end()) {
        op_itr_packet_ = packet_begin();
      }
    }
    // Then somewhere in packets
  } else {
    // We are either at end() in which case this operation is
    // invalid Or there is a packet in progress packet in progress?
    // Advance it
    ++(*op_itr_packet_);
    // Done with this packet?
    if (*op_itr_packet_ == packet_end()) {
      itr_packets_++;
      if (itr_packets_ == packets_.end()) {
        // we are at the very end
        // invalidate data to be neat
        op_itr_packet_.reset();
      } else {
        op_itr_packet_ = packet_begin();
      }
    }
  }
  return *this;
}

template <Architecture Arch>
bool BitstreamWriter<Arch>::iterator::operator==(const iterator &other) const {
  return itr_header_ == other.itr_header_ &&
         itr_packets_ == other.itr_packets_ &&
         op_itr_packet_ == other.op_itr_packet_;
}

template <Architecture Arch>
bool BitstreamWriter<Arch>::iterator::operator!=(const iterator &other) const {
  return !(*this == other);
}

template <Architecture Arch>
typename BitstreamWriter<Arch>::itr_value_type
BitstreamWriter<Arch>::iterator::operator*() const {
  if (itr_header_ != header_.end()) {
    return *itr_header_;
  }
  // Iterating over packets, get data from current packet position
  return *(*op_itr_packet_);
}

template <Architecture Arch>
typename BitstreamWriter<Arch>::itr_value_type
BitstreamWriter<Arch>::iterator::operator->() const {
  return *(*this);
}
}  // namespace xilinx
}  // namespace fpga
#endif  // FPGA_XILINX_XC7SERIES_BITSTREAM_WRITER_H
