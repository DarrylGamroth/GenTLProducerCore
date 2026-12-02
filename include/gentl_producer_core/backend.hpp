#pragma once

/// @file
/// @brief Backend interfaces and acquisition data for the copy and queued runtimes.

#include "gentl_producer_core/port_model.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gentl_producer_core {

/// Device identity and initial metadata returned by backend discovery.
struct DeviceDescriptor {
  /// Backend device index.
  int index = 0;
  /// Backend-specific device handle.
  std::uint64_t native_device_handle = 0;
  /// Unique GenTL device ID within the interface.
  std::string id;
  /// Device vendor.
  std::string vendor;
  /// Device model.
  std::string model;
  /// Device serial number.
  std::string serial_number;
  /// Initial image width in pixels.
  std::size_t width = 0;
  /// Initial image height in pixels.
  std::size_t height = 0;
  /// Sensor pixel width in micrometres.
  float sensor_pixel_width_um = 0.0F;
  /// Sensor pixel height in micrometres.
  float sensor_pixel_height_um = 0.0F;
  /// Initial image bit depth.
  int bit_depth = 16;
  /// Initial frame payload in bytes.
  std::size_t payload_size_bytes = 0;
  /// Device timestamp frequency reported to GenTL.
  std::uint64_t timestamp_frequency_hz = 1000000000ULL;

  /**
   * Compare all descriptor fields. The runtime uses this comparison when
   * checking whether the discovery list has changed.
   * @param other Descriptor to compare.
   * @return True if all fields compare equal.
   */
  bool operator==(const DeviceDescriptor &other) const = default;
};

/// Transport-layer and interface identity reported by a backend.
struct BackendInfo {
  /// Transport-layer module ID.
  std::string system_id;
  /// Producer vendor.
  std::string system_vendor;
  /// Producer model.
  std::string system_model;
  /// Human-readable transport-layer name.
  std::string system_display_name;
  /// ID of the single GenTL interface.
  std::string interface_id;
  /// Human-readable interface name.
  std::string interface_display_name;
  /// GenTL transport-layer type string.
  std::string tl_type;
  /// Advertised GenTL specification major version.
  std::uint32_t tl_specification_major = 1;
  /// Advertised GenTL specification minor version.
  std::uint32_t tl_specification_minor = 2;
};

/// Current image layout and buffer requirements for a data stream.
struct StreamDescription {
  /// Buffer base alignment in bytes, a positive power of two.
  std::size_t buffer_alignment = 1;
  /// Image width in pixels.
  std::size_t width = 0;
  /// Image height in pixels.
  std::size_t height = 0;
  /// Required frame payload capacity in bytes.
  std::size_t payload_size_bytes = 0;
  /// 32-bit PFNC pixel format code.
  std::uint32_t pixel_format = 0;
  /// Pixel size in bits.
  std::uint32_t pixel_size_bits = 0;
  /// Horizontal image offset in pixels.
  std::size_t offset_x = 0;
  /// Vertical image offset in pixels.
  std::size_t offset_y = 0;
  /// Padding bytes at the end of each image row.
  std::size_t x_padding_bytes = 0;
  /// Padding bytes at the end of the image.
  std::size_t y_padding_bytes = 0;
  /// GenTL pixel byte order.
  std::int32_t pixel_endianness = GenTL::PIXELENDIANNESS_LITTLE;
};

/// Outcome of an acquisition call that returned without an operational error.
enum class AcquireFrameStatus {
  kSuccess, ///< A frame or incomplete frame is available.
  kTimeout, ///< No frame is ready within the requested wait.
  kStopped, ///< Acquisition has stopped.
};

/// Frame metadata returned by CopyBackend::acquire_frame or
/// QueuedBackend::wait_frame.
struct AcquireFrameResult {
  /// Acquisition outcome.
  AcquireFrameStatus status = AcquireFrameStatus::kTimeout;
  /// Completed address for queued acquisition. Copy acquisition uses the
  /// supplied destination.
  void *buffer = nullptr;
  /// Number of bytes written to the buffer.
  std::size_t bytes_filled = 0;
  /// Frame acquisition timestamp in nanoseconds.
  std::uint64_t timestamp_ns = 0;
  /// True if the frame is incomplete.
  bool incomplete = false;
  /// Frames to add to the stream underrun count.
  std::uint64_t skipped_frames = 0;
  /// Advance of the runtime frame sequence, independent of underruns.
  std::uint64_t frame_id_increment = 1;
  /// Source frame ID to publish when present. The runtime uses its sequence
  /// otherwise.
  std::optional<std::uint64_t> frame_id{};
};

/// The independent operational and memory-retirement outcomes of a queued stop.
struct StopResult {
  /// True if the stop operation succeeded.
  bool success = false;
  /// True once all submitted memory is safe for the runtime to reclaim.
  bool buffers_released = false;
};

/// Discovery, remote-port and stream operations shared by both runtime models.
class ProducerBackend {
public:
  /// Destroy a backend instance and its resources after runtime shutdown.
  virtual ~ProducerBackend() = default;

  /**
   * Access the transport-layer and interface identity.
   * @return Reference to metadata kept alive by this backend.
   */
  virtual const BackendInfo &info() const = 0;

  /**
   * Initialize backend resources for GCInitLib.
   * @param[out] error_text Description of a failure.
   * @return True on success.
   */
  virtual bool initialize(std::string *error_text) = 0;

  /**
   * Discover devices visible on the interface.
   * @param[out] error_text Leave empty on success. Set a diagnostic on failure
   * to prevent the runtime from replacing its cached device list.
   * @return Discovered descriptors. An empty list is valid on success.
   */
  virtual std::vector<DeviceDescriptor>
  enumerate_devices(std::string *error_text) = 0;

  /**
   * Build a device's remote port and keep its register callbacks usable for
   * the lifetime of the port.
   * @param device Device for which to build the port.
   * @return Owned remote port model.
   */
  virtual std::unique_ptr<PortModel>
  make_remote_port_model(const DeviceDescriptor &device) = 0;

  /**
   * Report the current payload size, alignment and image layout.
   * @param device Device whose stream configuration is queried.
   * @param[out] description Current configuration on success.
   * @param[out] error_text Description of a failure.
   * @return True on success.
   */
  virtual bool get_stream_description(const DeviceDescriptor &device,
                                      StreamDescription *description,
                                      std::string *error_text) = 0;

  /**
   * Start the backend acquisition session. The runtime begins frame calls
   * after this method succeeds.
   * @param device Device to start.
   * @param[out] error_text Description of a failure.
   * @return True on success.
   */
  virtual bool start_stream(const DeviceDescriptor &device,
                            std::string *error_text) = 0;

  /**
   * Classify a remote register write before the runtime applies it.
   * @param address First byte address of the write.
   * @param size Write length in bytes.
   * @return True if acquisition must be idle for this write.
   */
  virtual bool remote_write_requires_idle(std::uint64_t address,
                                          std::size_t size) const = 0;

  /**
   * Classify a successful idle remote write for stream metadata refresh.
   *
   * The runtime serializes the refresh with host lifecycle operations. The
   * default is false for backends with fixed stream configuration.
   * @param address First byte address of the write.
   * @param size Write length in bytes.
   * @return True if the runtime should query and publish a new stream description.
   */
  virtual bool remote_write_changes_stream_description(
      [[maybe_unused]] std::uint64_t address,
      [[maybe_unused]] std::size_t size) const {
    return false;
  }

  /**
   * Identify features invalidated by a successful remote write.
   * @param address First byte address of the write.
   * @param size Write length in bytes.
   * @return Feature names to publish through EVENT_FEATURE_INVALIDATE.
   */
  virtual std::vector<std::string>
  remote_invalidated_features(std::uint64_t address,
                              std::size_t size) const = 0;

  /**
   * Identify features whose values depend on acquisition state.
   * @return Feature names to publish on stream acquisition state changes.
   */
  virtual std::vector<std::string> acquisition_invalidated_features() const = 0;
};

/// Pull frames into a runtime-selected destination using a single worker.
class CopyBackend : public ProducerBackend {
public:
  /**
   * Stop acquisition and synchronize with any in-flight acquire_frame call
   * before the runtime reclaims its storage. The host may call this while
   * acquire_frame is running.
   * @param device Device to stop.
   * @param[out] error_text Description of a failure.
   * @return True on success. See retry_failed_stop for recovery after failure.
   */
  virtual bool stop_stream(const DeviceDescriptor &device,
                           std::string *error_text) = 0;

  /**
   * Fill a runtime-selected destination. Release all access to the destination
   * before returning. Report timeout or stopped status without delivering a frame.
   * @param device Device to acquire from.
   * @param timeout_ms Maximum wait in milliseconds.
   * @param[out] buffer Destination for frame bytes.
   * @param buffer_size Capacity of the destination in bytes.
   * @param[out] result Frame metadata or status on a successful call.
   * @param[out] error_text Description of an operational failure.
   * @return True if the call produced a valid status, including timeout or stopped.
   */
  virtual bool acquire_frame(const DeviceDescriptor &device,
                             std::uint64_t timeout_ms, void *buffer,
                             std::size_t buffer_size,
                             AcquireFrameResult *result,
                             std::string *error_text) = 0;

  /**
   * Select explicit stop recovery for backends that may stay armed or retain
   * SDK resources after a failed stop.
   * @return True to retain the acquisition session and stream handle so the
   * caller can retry stop or close. Defaults to false.
   */
  virtual bool retry_failed_stop() const noexcept { return false; }
};

/// Order in which QueuedBackend::wait_frame can report submitted addresses.
enum class BufferCompletionOrder {
  kFifo, ///< Complete the oldest outstanding submission first.
  kAny,  ///< Complete any outstanding submission, once per submission.
};

/**
 * Submit individual destinations for backend acquisition and receive completed
 * addresses. Accepted buffers remain borrowed until completion or confirmed
 * retirement. The runtime calls stop_stream to confirm retirement after a
 * stopped wait result.
 */
class QueuedBackend : public ProducerBackend {
public:
  /**
   * Select completion order for the acquisition session.
   *
   * In kAny mode wait_frame must support a nonblocking poll. The runtime can
   * submit more buffers than the finite delivery limit so that returning one
   * address can unblock another. It publishes at most the requested frame count.
   * @param device Device whose stream is starting.
   * @return Completion order, fixed until the session ends. Defaults to kFifo.
   */
  virtual BufferCompletionOrder
  completion_order([[maybe_unused]] const DeviceDescriptor &device) const {
    return BufferCompletionOrder::kFifo;
  }

  /**
   * Register an optional kAny notification source so the runtime can sleep
   * until work arrives. Notify on newly available completions, faults and
   * stopped states, including during start_stream. The runtime can poll for
   * fault or stop status even when no submissions are outstanding.
   *
   * Invoke the callback without blocking, throwing or re-entering the backend.
   * Synchronize replacement and removal with any in-flight invocation. The
   * runtime registers before start and clears after confirmed retirement and
   * worker join, or when start fails.
   * @param device Device whose stream uses the callback.
   * @param callback Callback to retain, or an empty function to unregister.
   * @return True if notifications are supported and the request was handled.
   * False for a nonempty callback selects polling and requires discarding it.
   */
  virtual bool
  set_completion_callback([[maybe_unused]] const DeviceDescriptor &device,
                          [[maybe_unused]] std::function<void()> callback) {
    return false;
  }

  /**
   * Stop acquisition and flush borrowed buffers. The host may call this
   * concurrently with wait_frame. If memory is still borrowed, preserve
   * ownership and allow a later stop to retry retirement.
   * @param device Device to stop.
   * @param[out] error_text Description of any stop or retirement failure.
   * @return Independent stop success and buffer retirement results.
   */
  virtual StopResult stop_stream(const DeviceDescriptor &device,
                                 std::string *error_text) = 0;

  /**
   * Open the device before the runtime constructs its ports.
   * @param[in,out] device Discovered descriptor. It may be updated with
   * opened-device data while preserving its GenTL ID.
   * @param[out] error_text Description of a failure.
   * @return True on success.
   */
  virtual bool open_device(DeviceDescriptor *device,
                           std::string *error_text) = 0;

  /**
   * Close an opened device after stream cleanup. Preserve resources needed
   * to retry if close fails.
   * @param device Descriptor returned by open_device.
   * @param[out] error_text Description of a failure.
   * @return True on success.
   */
  virtual bool close_device(const DeviceDescriptor &device,
                            std::string *error_text) = 0;

  /**
   * Allow stop_stream to cancel a blocking wait with one outstanding
   * destination. The runtime suppresses incomplete-buffer publication on KILL
   * for this mode.
   * @param device Device being acquired from.
   * @return True to use a single destination and cancel its wait even on
   * DEFAULT stop.
   */
  virtual bool
  cancel_wait_on_stop([[maybe_unused]] const DeviceDescriptor &device) const {
    return false;
  }

  /**
   * Select a fixed pool of backend-allocated buffers. Pool addresses must
   * remain valid through stop and until revoke or stream close.
   * @param device Device whose stream uses the pool.
   * @return Required pool size in buffers, or zero to use runtime or consumer
   * allocations.
   */
  virtual std::size_t
  native_buffer_count([[maybe_unused]] const DeviceDescriptor &device) const {
    return 0;
  }

  /**
   * Provide a slot for DSAllocAndAnnounceBuffer when a native pool is in use.
   * @param device Device whose pool provides storage.
   * @param size Requested capacity in bytes.
   * @param[out] error_text Description of an allocation failure.
   * @return Address with sufficient capacity and stream alignment, or nullptr
   * on failure.
   */
  virtual void *
  allocate_native_buffer([[maybe_unused]] const DeviceDescriptor &device,
                         [[maybe_unused]] std::size_t size,
                         [[maybe_unused]] std::string *error_text) {
    return nullptr;
  }

  /**
   * Release native pool resources at stream close, after buffer retirement
   * and worker join. Preserve resources needed to retry on failure.
   * @param device Device whose pool is being released.
   * @param[out] error_text Description of a failure.
   * @return True when the pool is released or no pool exists.
   */
  virtual bool
  release_native_buffers([[maybe_unused]] const DeviceDescriptor &device,
                         [[maybe_unused]] std::string *error_text) {
    return true;
  }

  /**
   * Submit storage for one frame. Borrow the address on success only.
   * @param device Device that will fill the buffer.
   * @param buffer Address of the submitted storage.
   * @param allocation_size Capacity of the storage in bytes.
   * @param transfer_size Current payload length in bytes.
   * @param[out] error_text Description of a submission failure.
   * @return True if the backend accepted the buffer.
   */
  virtual bool queue_buffer(const DeviceDescriptor &device, void *buffer,
                            std::size_t allocation_size,
                            std::size_t transfer_size,
                            std::string *error_text) = 0;

  /**
   * Detach the address from any registration that outlives completion. A
   * failed revoke must leave the address valid for retry. A confirmed stop
   * must retire backend mappings of consumer-owned storage, while native
   * pools may live until stream close.
   * @param device Device that used the buffer.
   * @param buffer Address being revoked.
   * @param[out] error_text Description of a failure.
   * @return True when the runtime can revoke the address safely.
   */
  virtual bool revoke_buffer([[maybe_unused]] const DeviceDescriptor &device,
                             [[maybe_unused]] void *buffer,
                             [[maybe_unused]] std::string *error_text) {
    return true;
  }

  /**
   * Return a completed address according to the selected completion order.
   * In kAny mode a zero timeout must poll without blocking. Report timeout
   * or stopped status without completing a submission. stop_stream can run
   * concurrently.
   * @param device Device being acquired from.
   * @param timeout_ms Maximum wait in milliseconds. The runtime polls with
   * zero in kAny mode.
   * @param[out] result Status and, on frame success, the completed address and
   * frame metadata.
   * @param[out] error_text Description of an operational failure.
   * @return True if the call produced a valid status, including timeout or stopped.
   */
  virtual bool wait_frame(const DeviceDescriptor &device,
                          std::uint64_t timeout_ms, AcquireFrameResult *result,
                          std::string *error_text) = 0;
};

} // namespace gentl_producer_core
