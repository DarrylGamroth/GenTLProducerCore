#pragma once

/// @file
/// @brief Producer CTI assembly and backend selection.

#include "gentl_producer_core/backend.hpp"

#include <string_view>

namespace gentl_producer_core {

/// Embedded GenApi XML for a local GenTL module port.
struct ModuleXml {
  /// XML filename reported in the port's local URL.
  std::string_view filename;
  /// Complete XML document bytes.
  std::string_view xml;
};

/**
 * Identity, local-module XML and backend factory supplied by a producer CTI.
 * @tparam Backend Backend interface selected by the linked runtime target.
 */
template <typename Backend> struct ProducerDefinition {
  /// Producer version string.
  std::string_view version;
  /// CTI filename used as a loader-path fallback.
  std::string_view cti_filename;
  /// XML for the transport-layer module.
  ModuleXml tl;
  /// XML for the interface module.
  ModuleXml interface;
  /// XML for the local device module.
  ModuleXml device;
  /// XML for the data stream module.
  ModuleXml stream;
  /// Factory that returns a fresh, non-null backend instance.
  std::unique_ptr<Backend> (*make_backend)();
};

/// Producer assembly symbols selected by the linked runtime target.
namespace runtime {

#if defined(GENTL_RUNTIME_COPY)
/// Backend interface selected by the linked runtime target.
using RuntimeBackend = CopyBackend;
#elif defined(GENTL_RUNTIME_QUEUED)
/// Backend interface selected by the linked runtime target.
using RuntimeBackend = QueuedBackend;
#else
#error                                                                         \
    "Link one GenTLProducerCore runtime target to select its buffer ownership model"
#endif

/**
 * Supply the definition for this CTI. Define this function in the producer
 * assembly. Keep the definition and all referenced strings alive for the
 * lifetime of the runtime.
 * @return Reference to the definition for the selected runtime.
 */
__attribute__((visibility("hidden"))) const ProducerDefinition<RuntimeBackend> &
producer_definition();

} // namespace runtime

} // namespace gentl_producer_core
