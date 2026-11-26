# GenTL event lifecycle

The event contract follows GenTL 1.6 §§4.2.3 and 6.3.7.5–6.3.7.7.
The source baseline was `7fb6c7662ddce2bd340cc7f7ec60f491b2e3f54d`.
The change applies to `EVENT_NEW_BUFFER` and `EVENT_FEATURE_INVALIDATE`
in both runtime variants.

| Obligation | Implementation | Verification |
| --- | --- | --- |
| One live registration per source and event type | Source event list and the runtime event handle registry | Both runtime ABI suites |
| Unregister or close discards queued events, aborts entered waits and retires the registration | Shared retirement under the source mutex with references held by entered calls | ABI lifecycle checks and LeakSanitizer |
| Kill cancels one entered wait or the next get, ahead of queued events | Cancellation under the event mutex | ABI cancellation and concurrent-wait checks |
| A retired handle cannot resolve a replacement registration | Monotonic opaque event handles | ABI re-registration checks |

The reported leak reproduced through Iris with five start attempts on
PipeWireGenTL (7,240 bytes) and one acquisition on the Hamamatsu mock
(1,448 bytes). Both reports trace to `GCRegisterEvent` in the copy runtime.
The queued runtime also retained its registry reference on unregister.

The independent review identified pending output buffers that remained marked
as queued. Retirement now discards those buffer events under the stream
mutex. The ABI regression verifies that unregister makes the buffer
revocable and the old event handle invalid.

The Debug and ASan/UBSan builds each passed 11 core tests on Linux x86-64.
The original PipeWireGenTL two-feed integration and Hamamatsu mock acquisition
also passed with LeakSanitizer enabled. The address and undefined-behavior
instrumentation covered the CTIs and shared runtime. The PipeWireAO, Iris,
and GenApi libraries were prebuilt.
