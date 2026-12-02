#pragma once

/// @file
/// @brief Per-thread GenTL error reporting.

#include <GenTL.h>

#include <string>
#include <utility>

namespace gentl_producer_core {

/**
 * Save the current thread's GenTL error state, replacing any previous error.
 * @param code GenTL error code to store.
 * @param text Diagnostic text. At most the first 4095 bytes are stored.
 */
void set_last_error(GenTL::GC_ERROR code, std::string text);

/**
 * Read the current thread's GenTL error state without clearing it.
 * @return Saved error code and a copy of its text. The initial value is
 * GC_ERR_SUCCESS and "No Error".
 */
std::pair<GenTL::GC_ERROR, std::string> last_error();

} // namespace gentl_producer_core
