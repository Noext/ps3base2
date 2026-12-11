#pragma once
/* Sysutil event delivery, used by modules that raise system commands
 * (cellNetCtl's connect dialog being the one that matters here) and by the
 * per-frame producer in main.cpp.
 *
 * The queue has a BOUND and a STOP, because its producer does not:
 * the PS3BASE_SYSUTIL_EVENTS thread in runtime/src/main.cpp posts two deliveries
 * every 16 ms for the life of the process, whether or not the title ever calls
 * cellSysutilCheckCallback. A title that stops polling (a load, a menu of its
 * own, a wait on a thread that never wakes) accumulated 120 entries a second
 * with nothing to cap them, and the first CheckCallback after the stall then ran
 * every one of them back to back -- thousands of guest callbacks in a single
 * call, for frames the title had already stopped presenting. */
#include <cstddef>
#include <cstdint>
#include <functional>

namespace ppu {
struct Context;
}

namespace hle {

/* The console's queue has no length to copy: it holds the events the SYSTEM
 * raised, one entry per registered slot (four) per command, and a second
 * DRAWING_BEGIN without its END is refused outright
 * (refs/rpcs3/rpcs3/Emu/Cell/Modules/cellSysutil.cpp:274-281, :295-307). This
 * runtime posts from a host thread at 60 Hz instead, so the bound has to be a
 * number.
 *
 * 64 entries is 32 flips of the producer's pair per flip -- half a second of
 * events the title did not consume. Past that the queue describes frames it has
 * already stopped presenting, and one drain call would run 64 guest callbacks
 * for a title that has visibly stopped polling. */
constexpr std::size_t SYSUTIL_QUEUE_MAX = 64;

uint32_t callback_function(int slot);
uint32_t callback_arg(int slot);

/* Queues one delivery. Refused, counted and logged once when the queue is full
 * (SYSUTIL_QUEUE_MAX) or closed (sysutil_stop), so a producer with no consumer
 * can neither grow the queue nor post into a title that has gone. */
void sysutil_post(std::function<void(ppu::Context&)> fn);

/* Entries waiting to be drained. The frame producer posts a pair only when
 * this is zero -- "post only if the queue has been emptied since the last tick"
 * -- so a title that never drains accumulates ONE pair, not 120 entries a
 * second. */
std::size_t sysutil_queue_depth();

/* How many callbacks have been DELIVERED, incremented before each one:
 * RPCS3's read_counter (refs/.../cellSysutil.cpp:697-702), which its
 * process-termination path reads to know the title reacted to a command. */
uint64_t sysutil_read_counter();

/* The runtime is going away: _sys_process_exit was called, or the title's main
 * thread returned. What is queued is dropped -- the title can no longer run a
 * callback, so those events are not delivered late, they are not delivered --
 * and every later post is refused. Idempotent. */
void sysutil_stop();
bool sysutil_stopped();

}  // namespace hle
