// Included inside the acquisition runtime namespace.

void Runtime::register_event_handle(EventHandleData *event) {
  std::scoped_lock lock(event_registry_mutex_);
  // Mark opaque event IDs as unaligned so module APIs reject them.
  static_assert(alignof(BaseHandle) > 1);
  if (next_event_handle_ > (UINTPTR_MAX >> 1))
    throw std::bad_alloc{};
  const auto id = (next_event_handle_++ << 1) | std::uintptr_t{1};
  event->handle = reinterpret_cast<GenTL::EVENT_HANDLE>(id);
  live_events_.emplace(event->handle, event);
}

EventHandleData *Runtime::acquire_event_handle(GenTL::EVENT_HANDLE handle) {
  std::scoped_lock lock(event_registry_mutex_);
  const auto found = live_events_.find(handle);
  if (found == live_events_.end())
    return nullptr;
  retain_event(found->second);
  return found->second;
}

void Runtime::retire_event_handle(EventHandleData *event) {
  std::scoped_lock lock(event_registry_mutex_);
  live_events_.erase(event->handle);
}

void retire_events_locked(std::vector<EventHandleData *> &events) {
  for (auto *event : events) {
    Runtime::instance().retire_event_handle(event);
    {
      std::scoped_lock lock(event->mutex);
      event->registered = false;
      event->source = nullptr;
      discard_event_buffers_locked(*event);
      event->feature_invalidate_queue.clear();
      event->condition.notify_all();
    }
    release_event(event);
  }
  events.clear();
}

void discard_event_buffers_locked(EventHandleData &event) {
  for (const auto &payload : event.new_buffer_queue) {
    if (auto *buffer = Runtime::as_buffer(payload.BufferHandle)) {
      buffer->awaiting_delivery = false;
      buffer->has_new_data = false;
      buffer->is_incomplete = false;
      buffer->size_filled = 0;
    }
  }
  event.new_buffer_queue.clear();
}
