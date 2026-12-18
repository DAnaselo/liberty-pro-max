// Help while waiting: a thread that waits for its jobs (00460D50) first
// runs those of them that no worker has taken yet, the way a worker would
// (00460AC0), instead of sleeping until a worker gets to them. Main waits
// so for the render list (25-50 jobs a frame on 3 workers) and the
// physics step. GTAIV_JOBS_HELP=0 turns it off.
//
// The game's job pools (gtaDefSched and the others, 0x18E7514[n]) each
// queue their jobs in a ring at pool+8:
//   +0x000 256 job slot pointers   +0x400 CRITICAL_SECTION
//   +0x420 last written index      +0x424 last read index
//   +0x428 queued count            +0x42C semaphore, one count a job
// A worker waits on the semaphore, then pops the ring under the critical
// section. Here a job is taken only if it is at the ring's head and one of
// the waited ones, with the semaphore count taken first (a zero-timeout
// wait), so a worker never finds an empty ring.
//
// A job slot (0xA0 bytes) holds the job's name, its function, 0x94 bytes
// of arguments and, at +0x9C, the event set when it is done. The worker
// copies the slot to its frame, points arguments+0x38 at its scratch
// buffer (the pool's size, worker+0x18) and calls function(&arguments).
// The helper builds the same frame and scratch on its own guest stack, so
// it helps only with room for them (workers' 64 KB stacks do not).

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include "runtime/lifted.h"
#include "runtime/runtime.h"
#include "runtime/hle/kernel32_state.h"

namespace recomp::gen {

namespace {

constexpr uint32_t kPools = 0x18E7514;      // job pool pointers
constexpr uint32_t kPoolCount = 0x018E7534;
constexpr uint32_t kWaitForSingleObject = 0x00D6B1D4;  // IAT entry
constexpr uint32_t kStackMargin = 0x10000;  // left for the job itself

bool HelpOn() {
  static const bool on = [] {
    const char* e = std::getenv("GTAIV_JOBS_HELP");
    return !e || *e != '0';
  }();
  return on;
}

uint64_t Import(Ctx& c, uint32_t iat, std::initializer_list<uint64_t> args) {
  return CallGuest(c, Rd32(iat), args);
}

// Helper membership check against a preloaded local copy of the waited job
// pointers (avoids repeated guest memory reads inside the queue critical section).
bool InWaitedJobs(uint32_t head, uint32_t count, const uint32_t* local_jobs, uint32_t guest_jobs) {
  if (local_jobs) {
    for (uint32_t i = 0; i < count; i++)
      if (local_jobs[i] == head) return true;
    return false;
  }
  for (uint32_t i = 0; i < count; i++)
    if (Rd32(guest_jobs + i * 4) == head) return true;
  return false;
}

// Takes the job at the head of `queue` if it is one of `jobs`; 0 if none.
uint32_t TakeHead(Ctx& c, uint32_t queue, uint32_t count, const uint32_t* local_jobs, uint32_t guest_jobs) {
  if (Rd32(queue + 0x428) == 0) return 0;  // racy peek, rechecked below
  // §11: Racy head-membership peek outside the critical section avoids
  // acquiring the pool lock when another caller's job is at the head.
  const uint32_t peek_next = (Rd32(queue + 0x424) + 1) & 0xFF;
  if (!InWaitedJobs(Rd32(queue + peek_next * 4), count, local_jobs, guest_jobs)) return 0;

  const uint32_t cs = queue + 0x400;
  const bool locked = Rd32(cs) != 0;  // as the game: no lock before it is made
  if (locked) hle::EnterCs(cs);
  uint32_t job = 0;
  if (Rd32(queue + 0x428) != 0) {
    const uint32_t next = (Rd32(queue + 0x424) + 1) & 0xFF;
    const uint32_t head = Rd32(queue + next * 4);
    if (InWaitedJobs(head, count, local_jobs, guest_jobs) &&
        Import(c, kWaitForSingleObject, {Rd32(queue + 0x42C), 0}) == 0) {
      Wr32(queue + 0x424, next);
      Wr32(queue + 0x428, Rd32(queue + 0x428) - 1);
      job = head;
    }
  }
  if (locked) hle::LeaveCs(cs);
  return job;
}

void Run(Ctx& c, uint32_t pool, uint32_t job) {
  const uint32_t scratch_size = Rd32(Rd32(pool) + 0x18);  // first worker's
  const uint32_t esp = c.esp;
  c.esp = (esp - scratch_size) & ~0xFu;
  const uint32_t scratch = c.esp;
  c.esp = (c.esp - 0xA0) & ~0xFu;
  const uint32_t frame = c.esp;  // the worker's +0x20: the slot's copy
  std::memcpy(GPtr(frame), GPtr(job), 0x9C);
  Wr32(frame + 0x40, scratch);  // arguments+0x38
  CallGuest(c, Rd32(frame + 4), {frame + 8});
  c.esp = esp;
  SignalEventHandle(Rd32(job + 0x9C), false);
}

}  // namespace

// Before a wait for `count` jobs (cdecl: count, jobs, wait all).
// Returns the number of jobs executed by this helper.
uint32_t HelpWithJobs(Ctx& c) {
  if (!HelpOn()) return 0;
  const uint32_t count = Rd32(c.esp + 4), jobs = Rd32(c.esp + 8);
  if (count == 0) return 0;
  const uint32_t pools = Rd32(kPoolCount);
  Thread* t = CurrentThread();
  if (!t || pools == 0) return 0;
  uint32_t local_buf[64];
  const uint32_t* local_jobs = nullptr;
  if (count <= 64) {
    for (uint32_t i = 0; i < count; i++) local_buf[i] = Rd32(jobs + i * 4);
    local_jobs = local_buf;
  }
  uint32_t helped = 0;
  for (bool took = true; took;) {
    took = false;
    for (uint32_t p = 0; p < pools; p++) {
      const uint32_t pool = Rd32(kPools + p * 4);
      if (!pool) continue;
      const uint32_t need = Rd32(Rd32(pool) + 0x18) + 0xA0 + kStackMargin;
      if (c.esp - t->stack_lo < need) continue;
      if (const uint32_t job = TakeHead(c, pool + 8, count, local_jobs, jobs)) {
        Run(c, pool, job);
        helped++;
        took = true;
      }
    }
  }
  return helped;
}

}  // namespace recomp::gen
