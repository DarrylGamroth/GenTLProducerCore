# Producer integration

## Assemble a CTI

Create a CMake `MODULE` library and link the runtime that matches the backend.

```cmake
find_package(GenTLProducerCore CONFIG REQUIRED)
add_library(my_producer MODULE producer.cpp backend.cpp)
target_link_libraries(my_producer PRIVATE GenTLProducerCore::copy_runtime)
set_target_properties(my_producer PROPERTIES
  PREFIX ""
  SUFFIX ".cti"
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN YES)
```

Use `GenTLProducerCore::queued_runtime` for a queued backend. Link exactly one
runtime into each CTI. The runtime target selects `runtime::RuntimeBackend`,
links the shared helpers, and keeps the GenTL entry points in the module. Link
any vendor SDK libraries to the producer target.

Include `<gentl_producer_core/producer.hpp>` in the assembly source and define
`gentl_producer_core::runtime::producer_definition()`. Return a reference to
a static `ProducerDefinition<RuntimeBackend>` containing the producer version,
CTI filename, the XML filenames and contents for the four local modules,
and a factory returning a new instance of the concrete backend. Keep all
referenced text alive for the lifetime of the runtime. Use the backend's
`make_remote_port_model()` to supply the separate remote-device XML and
registers. A producer using only the helpers can link
`GenTLProducerCore::gentl_producer_core` and include the relevant helper headers.

The installed package also exports `copy_runtime_test` and `queued_runtime_test`
in the same namespace for producer test fixtures that use runtime hooks. Link
the regular runtime targets for production CTIs.

## Choose a buffer ownership model

### Copy acquisition

Implement `CopyBackend::acquire_frame()` to write into the supplied destination.
Use the supplied capacity to bound the write and release access to that
destination before returning. Report timeouts and stopped states through
`AcquireFrameResult::status`, and report an operational failure by returning
false with a diagnostic. `stop_stream()` can run concurrently with acquisition.
If a failed stop can leave the backend armed or holding SDK resources, override
`retry_failed_stop()` so the runtime retains the session for a stop or close retry.

### Queued acquisition

Implement `QueuedBackend::queue_buffer()` to accept the exact supplied address.
The allocation size is the capacity, and the transfer size is the current
payload. On a successful frame, `wait_frame()` returns that exact address
once per submission, with coherent payload memory and the frame metadata.
The backend must prevent stale completions from an earlier use of an address.

The default completion order is FIFO. A backend with arbitrary completion order
can return `BufferCompletionOrder::kAny` and implement a nonblocking
`wait_frame()` for zero timeout. In that mode the runtime can submit all
available input even for finite acquisition, while limiting published frames
to the requested count. It polls by default. To opt into event-driven waits,
implement `set_completion_callback()` and notify for completions, faults and
stopped states, including during start. Keep the state available until the
worker reads it, synchronize removal with in-flight invocations, and quiesce
callbacks before CTI unload.

`stop_stream()` can run concurrently with `wait_frame()`. Return
`StopResult::buffers_released` only after the backend has stopped using all
submitted memory, including retiring any mappings of consumer-owned buffers.
The runtime can report a stop error even when the buffers have been released.
If retirement fails, it keeps outstanding storage and accepts an explicit
stop or close retry. A stopped wait result still requires a stop to confirm
retirement.

A backend that provides native buffer storage can report a fixed pool count
with `native_buffer_count()` and implement the allocation, revoke and release
operations. Consumers use `DSAllocAndAnnounceBuffer` for that pool and return
slots individually with `DSQueueBuffer`. Keep the addresses valid through stop
and until revoke or stream close.

## Report stream configuration and metadata

Return the current payload size, image layout and a positive power-of-two
buffer alignment from `get_stream_description()`. The runtime validates
capacity and alignment when starting acquisition. For writes that must happen
while stopped, implement `remote_write_requires_idle()`. Also implement
`remote_write_changes_stream_description()` for successful idle writes that
change the layout so the runtime can refresh the stream metadata. Buffers
delivered before a configuration change retain their captured descriptions.

Both runtimes expose a contiguous PFNC image without chunk data through the
shared buffer information helper. Report timestamps in nanoseconds and keep
the advertised device timestamp frequency consistent with that representation.
Set `AcquireFrameResult::frame_id` to publish a source-provided ID. The runtime
advances its own sequence by `frame_id_increment` for each completed backend
frame and publishes that sequence value when no source ID is supplied. Report
dropped frames separately in `skipped_frames` for the underrun count.

Consumers can register one new-buffer event per stream and one feature
invalidation event per eligible port. Unregistering or closing the source
discards pending notifications and aborts an in-progress wait. Serialize
operations with destruction of the corresponding module handles.
