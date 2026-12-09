// Included in namespace GenTL. EventRuntime names the acquisition runtime's
// state and helpers, and GENTL_REQUIRE_INITIALIZED checks the library state.

namespace {
using EventRuntime::discard_event_buffers_locked;
using EventRuntime::EventHandleData;
using EventRuntime::release_event;
using EventRuntime::retire_events_locked;
using EventRuntime::Runtime;

auto acquire_event(EVENT_HANDLE handle) {
  return std::unique_ptr<EventHandleData, decltype(&release_event)>(
      Runtime::instance().acquire_event_handle(handle), release_event);
}

GC_ERROR register_event(EventRuntime::BaseHandle *source, EVENT_TYPE type,
                        EVENT_HANDLE *handle, std::mutex &mutex,
                        std::vector<EventHandleData *> &events) {
  std::scoped_lock lock(mutex);
  if (!events.empty())
    return GC_ERR_RESOURCE_IN_USE;
  try {
    auto event = std::make_unique<EventHandleData>(source, type);
    events.push_back(event.get());
    try {
      Runtime::instance().register_event_handle(event.get());
    } catch (...) {
      events.pop_back();
      throw;
    }
    *handle = event.release()->handle;
    return GC_ERR_SUCCESS;
  } catch (const std::bad_alloc &) {
    return GC_ERR_OUT_OF_MEMORY;
  }
}

EventRuntime::PortHandleData *feature_event_port(EVENTSRC_HANDLE source) {
  auto *port = Runtime::as_port(source);
  if (port && port->port_kind != EventRuntime::PortKind::kRemoteDevice)
    return nullptr;
  return port;
}
} // namespace

GC_IMPORT_EXPORT GC_ERROR GC_CALLTYPE GCRegisterEvent(EVENTSRC_HANDLE source,
                                                      EVENT_TYPE type,
                                                      EVENT_HANDLE *handle) {
  GENTL_REQUIRE_INITIALIZED();
  if (!handle)
    return GC_ERR_INVALID_PARAMETER;
  *handle = nullptr;
  if (type == EVENT_NEW_BUFFER) {
    auto *stream = Runtime::as_ds(source);
    if (!stream)
      return EventRuntime::invalid_handle();
    return register_event(stream, type, handle, stream->mutex,
                          stream->new_buffer_events);
  }
  if (type == EVENT_FEATURE_INVALIDATE) {
    auto *port = feature_event_port(source);
    if (!port)
      return EventRuntime::invalid_handle();
    return register_event(port, type, handle, port->mutex,
                          port->feature_invalidate_events);
  }
  return EventRuntime::not_implemented(
      "only EVENT_NEW_BUFFER and EVENT_FEATURE_INVALIDATE are implemented");
}

GC_IMPORT_EXPORT GC_ERROR GC_CALLTYPE GCUnregisterEvent(EVENTSRC_HANDLE source,
                                                        EVENT_TYPE type) {
  GENTL_REQUIRE_INITIALIZED();
  if (type == EVENT_NEW_BUFFER) {
    auto *stream = Runtime::as_ds(source);
    if (!stream)
      return EventRuntime::invalid_handle();
    std::scoped_lock lock(stream->mutex);
    if (stream->new_buffer_events.empty())
      return GC_ERR_NOT_INITIALIZED;
    retire_events_locked(stream->new_buffer_events);
  } else if (type == EVENT_FEATURE_INVALIDATE) {
    auto *port = feature_event_port(source);
    if (!port)
      return EventRuntime::invalid_handle();
    std::scoped_lock lock(port->mutex);
    if (port->feature_invalidate_events.empty())
      return GC_ERR_NOT_INITIALIZED;
    retire_events_locked(port->feature_invalidate_events);
  } else {
    return GC_ERR_NOT_IMPLEMENTED;
  }
  return GC_ERR_SUCCESS;
}

GC_IMPORT_EXPORT GC_ERROR GC_CALLTYPE EventGetData(EVENT_HANDLE hEvent,
                                                   void *pBuffer,
                                                   size_t *piSize,
                                                   uint64_t iTimeout) {
  GENTL_REQUIRE_INITIALIZED();
  auto event_reference = acquire_event(hEvent);
  auto *event = event_reference.get();
  if (event == nullptr) {
    return EventRuntime::invalid_handle();
  }
  if (piSize == nullptr) {
    return GC_ERR_INVALID_PARAMETER;
  }

  const auto deadline =
      iTimeout == GENTL_INFINITE
          ? std::nullopt
          : std::optional{std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(iTimeout)};
  std::unique_lock lock(event->mutex);
  const auto was_killed = [&] {
    if (event->pending_kills == 0)
      return false;
    --event->pending_kills;
    return true;
  };
  if (!event->registered || was_killed())
    return GC_ERR_ABORT;

  for (;;) {
    auto has_payload = [&]() {
      switch (event->event_type) {
      case EVENT_NEW_BUFFER:
        return !event->new_buffer_queue.empty();
      case EVENT_FEATURE_INVALIDATE:
        return !event->feature_invalidate_queue.empty();
      default:
        return false;
      }
    };
    if (!has_payload()) {
      EventHandleData::Waiter waiter{event->waiters};
      event->waiters = &waiter;
      const auto ready = [&] {
        return has_payload() || !event->registered || waiter.aborted;
      };
      if (deadline)
        event->condition.wait_until(lock, *deadline, ready);
      else
        event->condition.wait(lock, ready);
      auto **pending = &event->waiters;
      while (*pending != &waiter)
        pending = &(*pending)->next;
      *pending = waiter.next;
      if (!event->registered || waiter.aborted)
        return GC_ERR_ABORT;
      if (!has_payload())
        return GC_ERR_TIMEOUT;
    }

    if (event->event_type == EVENT_NEW_BUFFER) {
      const size_t required_size = sizeof(EVENT_NEW_BUFFER_DATA);
      if (pBuffer != nullptr && *piSize < required_size) {
        *piSize = required_size;
        return GC_ERR_BUFFER_TOO_SMALL;
      }

      // Wait without the stream lock, then transfer queue ownership under the
      // same stream -> event order used by publication and DSFlushQueue.
      auto *stream = static_cast<EventRuntime::DsHandleData *>(event->source);
      const auto stream_mutex = stream->mutex_owner;
      lock.unlock();
      std::scoped_lock stream_lock(*stream_mutex);
      lock.lock();
      if (!event->registered)
        return GC_ERR_ABORT;
      if (was_killed())
        return GC_ERR_ABORT;
      if (event->new_buffer_queue.empty())
        continue; // A concurrent discard consumed it; retain the original
                  // deadline.
      const auto payload = event->new_buffer_queue.front();
      event->new_buffer_queue.pop_front();
      if (auto *delivered =
              EventRuntime::Runtime::as_buffer(payload.BufferHandle);
          delivered != nullptr) {
        delivered->awaiting_delivery = false;
      }
      // A null destination discards the event and releases the output buffer.
      if (pBuffer != nullptr)
        std::memcpy(pBuffer, &payload, required_size);
      *piSize = pBuffer != nullptr ? required_size : 0;
      return GC_ERR_SUCCESS;
    }

    if (event->event_type == EVENT_FEATURE_INVALIDATE) {
      const auto &payload = event->feature_invalidate_queue.front();
      const size_t required_size = payload.size() + 1U;
      if (pBuffer != nullptr && *piSize < required_size) {
        *piSize = required_size;
        return GC_ERR_BUFFER_TOO_SMALL;
      }
      if (pBuffer != nullptr)
        std::memcpy(pBuffer, payload.c_str(), required_size);
      event->feature_invalidate_queue.pop_front();
      *piSize = pBuffer != nullptr ? required_size : 0;
      return GC_ERR_SUCCESS;
    }

    return GC_ERR_NOT_AVAILABLE;
  }
}

GC_IMPORT_EXPORT GC_ERROR GC_CALLTYPE
EventGetDataInfo(EVENT_HANDLE hEvent, const void *pInBuffer, size_t iInSize,
                 EVENT_DATA_INFO_CMD iInfoCmd, INFO_DATATYPE *piType,
                 void *pOutBuffer, size_t *piOutSize) {
  GENTL_REQUIRE_INITIALIZED();
  auto event_reference = acquire_event(hEvent);
  auto *event = event_reference.get();
  if (event == nullptr) {
    return EventRuntime::invalid_handle();
  }
  if (pInBuffer == nullptr || iInSize == 0U) {
    return GC_ERR_INVALID_PARAMETER;
  }

  if (event->event_type == EVENT_NEW_BUFFER) {
    if (iInSize < sizeof(EVENT_NEW_BUFFER_DATA)) {
      return GC_ERR_INVALID_PARAMETER;
    }

    const auto *payload = static_cast<const EVENT_NEW_BUFFER_DATA *>(pInBuffer);
    auto *buffer = EventRuntime::Runtime::as_buffer(payload->BufferHandle);
    if (buffer == nullptr) {
      return EventRuntime::invalid_handle();
    }

    switch (iInfoCmd) {
    case EVENT_DATA_ID:
      return EventRuntime::info_string("NewBuffer", piType, pOutBuffer,
                                       piOutSize);
    case EVENT_DATA_VALUE:
      return EventRuntime::info_scalar<void *>(payload->pUserPointer,
                                               INFO_DATATYPE_PTR, piType,
                                               pOutBuffer, piOutSize);
    case EVENT_DATA_NUMID:
      return EventRuntime::info_scalar<uint64_t>(buffer->frame_id,
                                                 INFO_DATATYPE_UINT64, piType,
                                                 pOutBuffer, piOutSize);
    default:
      return GC_ERR_INVALID_ID;
    }
  }

  if (event->event_type == EVENT_FEATURE_INVALIDATE) {
    const std::string feature_name(
        static_cast<const char *>(pInBuffer),
        strnlen(static_cast<const char *>(pInBuffer), iInSize));
    switch (iInfoCmd) {
    case EVENT_DATA_ID:
    case EVENT_DATA_VALUE:
      return EventRuntime::info_string(feature_name, piType, pOutBuffer,
                                       piOutSize);
    case EVENT_DATA_NUMID:
      return EventRuntime::info_scalar<uint64_t>(0, INFO_DATATYPE_UINT64,
                                                 piType, pOutBuffer, piOutSize);
    default:
      return GC_ERR_INVALID_ID;
    }
  }

  return GC_ERR_NOT_AVAILABLE;
}

GC_IMPORT_EXPORT GC_ERROR GC_CALLTYPE EventGetInfo(EVENT_HANDLE hEvent,
                                                   EVENT_INFO_CMD iInfoCmd,
                                                   INFO_DATATYPE *piType,
                                                   void *pBuffer,
                                                   size_t *piSize) {
  GENTL_REQUIRE_INITIALIZED();
  auto event_reference = acquire_event(hEvent);
  auto *event = event_reference.get();
  if (event == nullptr) {
    return EventRuntime::invalid_handle();
  }

  std::scoped_lock lock(event->mutex);
  const auto queue_size = event->event_type == EVENT_NEW_BUFFER
                              ? event->new_buffer_queue.size()
                              : event->feature_invalidate_queue.size();
  const auto size_max = event->event_type == EVENT_NEW_BUFFER
                            ? sizeof(EVENT_NEW_BUFFER_DATA)
                            : static_cast<size_t>(128);
  switch (iInfoCmd) {
  case EVENT_EVENT_TYPE:
    return EventRuntime::info_scalar<int32_t>(
        event->event_type, INFO_DATATYPE_INT32, piType, pBuffer, piSize);
  case EVENT_NUM_IN_QUEUE:
    return EventRuntime::info_scalar<size_t>(queue_size, INFO_DATATYPE_SIZET,
                                             piType, pBuffer, piSize);
  case EVENT_NUM_FIRED:
    return EventRuntime::info_scalar<uint64_t>(
        event->fired_count, INFO_DATATYPE_UINT64, piType, pBuffer, piSize);
  case EVENT_SIZE_MAX:
  case EVENT_INFO_DATA_SIZE_MAX:
    return EventRuntime::info_scalar<size_t>(size_max, INFO_DATATYPE_SIZET,
                                             piType, pBuffer, piSize);
  default:
    return GC_ERR_INVALID_ID;
  }
}

GC_IMPORT_EXPORT GC_ERROR GC_CALLTYPE EventFlush(EVENT_HANDLE hEvent) {
  GENTL_REQUIRE_INITIALIZED();
  auto event_reference = acquire_event(hEvent);
  auto *event = event_reference.get();
  if (event == nullptr) {
    return EventRuntime::invalid_handle();
  }
  std::unique_lock event_lock(event->mutex);
  if (event->event_type != EVENT_NEW_BUFFER || event->source == nullptr ||
      !event->registered) {
    event->new_buffer_queue.clear();
    event->feature_invalidate_queue.clear();
    return GC_ERR_SUCCESS;
  }
  auto *stream = static_cast<EventRuntime::DsHandleData *>(event->source);
  const auto stream_mutex = stream->mutex_owner;
  event_lock.unlock();
  std::scoped_lock stream_lock(*stream_mutex);
  event_lock.lock();
  if (event->registered && event->source == stream) {
#ifdef GENTL_RUNTIME_TEST_HOOKS
    EventRuntime::buffer_publication_test_hook(2);
#endif
    discard_event_buffers_locked(*event);
  }
  event->new_buffer_queue.clear();
  event->feature_invalidate_queue.clear();
  return GC_ERR_SUCCESS;
}

GC_IMPORT_EXPORT GC_ERROR GC_CALLTYPE EventKill(EVENT_HANDLE handle) {
  GENTL_REQUIRE_INITIALIZED();
  auto event = acquire_event(handle);
  if (!event)
    return EventRuntime::invalid_handle();

  std::scoped_lock lock(event->mutex);
  if (!event->registered)
    return EventRuntime::invalid_handle();
  for (auto *waiter = event->waiters; waiter; waiter = waiter->next) {
    if (!waiter->aborted) {
      waiter->aborted = true;
      event->condition.notify_all();
      return GC_ERR_SUCCESS;
    }
  }
  ++event->pending_kills;
  return GC_ERR_SUCCESS;
}
