#pragma once

/// @file
/// @brief GenTL information response formatting for strings and scalars.

#include <cstddef>
#include <cstring>
#include <string_view>
#include <type_traits>

#include <GenTL.h>

/**
 * @namespace gentl_producer_core
 * @brief Helpers and backend interfaces for implementing a GenTL producer.
 */
namespace gentl_producer_core {

/**
 * Copy a string and its terminating null byte into a GenTL response buffer.
 * @param value Text to return, excluding its terminator.
 * @param type Data type supplied by the caller.
 * @param expected_type Data type required for the response.
 * @param[out] buffer Destination, or nullptr to query the required length.
 * @param[in,out] size Destination capacity in bytes. Receives the required
 * length including the terminator on success or when the buffer is too small.
 * @return GC_ERR_SUCCESS on success, GC_ERR_BUFFER_TOO_SMALL for insufficient
 * capacity, or GC_ERR_INVALID_PARAMETER if the types differ or size is null.
 */
GenTL::GC_ERROR copy_string(std::string_view value, GenTL::INFO_DATATYPE type,
                            GenTL::INFO_DATATYPE expected_type, void *buffer,
                            std::size_t *size);

/**
 * Copy the object representation of a scalar into a GenTL response buffer.
 * @tparam T Trivially copyable type matching the required GenTL representation.
 * @param value Value to return.
 * @param type Data type supplied by the caller.
 * @param expected_type Data type required for the response.
 * @param[out] buffer Destination, or nullptr to query the required length.
 * @param[in,out] size Destination capacity in bytes. Receives sizeof(T) on
 * success or when the buffer is too small.
 * @return GC_ERR_SUCCESS on success, GC_ERR_BUFFER_TOO_SMALL for insufficient
 * capacity, or GC_ERR_INVALID_PARAMETER if the types differ or size is null.
 */
template <typename T>
GenTL::GC_ERROR copy_scalar(const T &value, GenTL::INFO_DATATYPE type,
                            GenTL::INFO_DATATYPE expected_type, void *buffer,
                            std::size_t *size) {
  static_assert(std::is_trivially_copyable_v<T>);
  if (type != expected_type || size == nullptr) {
    return GenTL::GC_ERR_INVALID_PARAMETER;
  }

  constexpr std::size_t required_size = sizeof(T);
  if (buffer == nullptr) {
    *size = required_size;
    return GenTL::GC_ERR_SUCCESS;
  }
  if (*size < required_size) {
    *size = required_size;
    return GenTL::GC_ERR_BUFFER_TOO_SMALL;
  }

  std::memcpy(buffer, &value, required_size);
  *size = required_size;
  return GenTL::GC_ERR_SUCCESS;
}

/**
 * Set the GenTL response type to INFO_DATATYPE_STRING and copy the string.
 * @param value Text to return, excluding its terminator.
 * @param[out] type Response data type, set when the pointer is valid.
 * @param[out] buffer Destination, or nullptr to query the required length.
 * @param[in,out] size Destination capacity in bytes. Receives the required
 * length including the terminator on success or when the buffer is too small.
 * @return GC_ERR_SUCCESS on success, GC_ERR_BUFFER_TOO_SMALL for insufficient
 * capacity, or GC_ERR_INVALID_PARAMETER if type or size is null.
 */
GenTL::GC_ERROR info_string(std::string_view value, GenTL::INFO_DATATYPE *type,
                            void *buffer, std::size_t *size);

/**
 * Set the GenTL response type and copy the scalar value.
 * @tparam T Trivially copyable type matching the required GenTL representation.
 * @param value Value to return.
 * @param expected_type Data type to report for this value.
 * @param[out] type Response data type, set when the pointer is valid.
 * @param[out] buffer Destination, or nullptr to query the required length.
 * @param[in,out] size Destination capacity in bytes. Receives sizeof(T) on
 * success or when the buffer is too small.
 * @return GC_ERR_SUCCESS on success, GC_ERR_BUFFER_TOO_SMALL for insufficient
 * capacity, or GC_ERR_INVALID_PARAMETER if type or size is null.
 */
template <typename T>
GenTL::GC_ERROR info_scalar(const T &value, GenTL::INFO_DATATYPE expected_type,
                            GenTL::INFO_DATATYPE *type, void *buffer,
                            std::size_t *size) {
  if (type == nullptr) {
    return GenTL::GC_ERR_INVALID_PARAMETER;
  }
  *type = expected_type;
  return copy_scalar(value, *type, expected_type, buffer, size);
}

} // namespace gentl_producer_core
