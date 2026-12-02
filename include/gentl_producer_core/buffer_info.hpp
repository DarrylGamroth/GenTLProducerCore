#pragma once

/// @file
/// @brief GenTL information queries for contiguous image buffers.

#include <cstddef>
#include <cstdint>
#include <string_view>

#include <GenTL.h>

namespace gentl_producer_core {

/**
 * Caller-supplied metadata for a contiguous PFNC image without chunk data.
 * The caller owns the referenced storage and manages its lifetime.
 */
struct BufferInfo {
  /// Base address of the announced buffer.
  void *base = nullptr;
  /// Announced buffer capacity in bytes.
  std::size_t size = 0;
  /// Consumer-supplied pointer from buffer announcement.
  void *user_ptr = nullptr;
  /// Nanoseconds, used for both GenTL buffer timestamp queries.
  std::uint64_t timestamp = 0;
  /// Whether new data is available.
  bool new_data = false;
  /// Whether the buffer is queued.
  bool is_queued = false;
  /// Whether acquisition is using the buffer.
  bool is_acquiring = false;
  /// Whether delivery was incomplete.
  bool is_incomplete = false;
  /// GenTL transport-layer type string.
  std::string_view tl_type;
  /// Number of bytes written to the buffer.
  std::size_t size_filled = 0;
  /// Image width in pixels.
  std::size_t width = 0;
  /// Configured image height in pixels.
  std::size_t height = 0;
  /// Delivered image height in pixels.
  std::size_t delivered_image_height = 0;
  /// Horizontal image offset in pixels.
  std::size_t x_offset = 0;
  /// Vertical image offset in pixels.
  std::size_t y_offset = 0;
  /// Padding bytes at the end of each row.
  std::size_t x_padding = 0;
  /// Padding bytes at the end of the image.
  std::size_t y_padding = 0;
  /// Frame identifier.
  std::uint64_t frame_id = 0;
  /// Whether the buffer contains an image.
  bool image_present = false;
  /// PFNC pixel format code, reported in the 32-bit PFNC namespace.
  std::uint64_t pixel_format = 0;
  /// GenTL pixel byte order.
  std::int32_t pixel_endianness = GenTL::PIXELENDIANNESS_LITTLE;
  /// Data size in bytes reported by BUFFER_INFO_DATA_SIZE.
  std::size_t data_size = 0;
};

/**
 * Write the GenTL response for a contiguous image buffer information query.
 *
 * The caller validates handles, synchronizes access and keeps
 * BufferInfo::tl_type valid through the call.
 * @param info Caller-supplied buffer metadata.
 * @param command GenTL buffer information command.
 * @param[out] type GenTL data type of the response.
 * @param[out] buffer Destination, or nullptr to query the required length.
 * @param[in,out] size Destination capacity in bytes. Receives the required
 * length for supported queries with valid arguments.
 * @return GC_ERR_SUCCESS on success, GC_ERR_BUFFER_TOO_SMALL when the
 * destination is too short, GC_ERR_INVALID_PARAMETER for null type or size
 * on a supported query, or GC_ERR_NOT_IMPLEMENTED for unsupported commands.
 */
GenTL::GC_ERROR info_buffer(const BufferInfo &info,
                            GenTL::BUFFER_INFO_CMD command,
                            GenTL::INFO_DATATYPE *type, void *buffer,
                            std::size_t *size);

} // namespace gentl_producer_core
