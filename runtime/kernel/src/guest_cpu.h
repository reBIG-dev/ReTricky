// The Xbox's single CPU, shared by the game's threads.
//
// The Xbox has one CPU core, and SSX Tricky's code relies on that: for example
// it raises the interrupt level to keep other threads from running while it
// changes shared data. So ReTricky runs one game thread at a time, like the
// console did. Each game thread is a real host thread, but it must hold the
// guest CPU to run game code or kernel functions.
//
// A thread gives the CPU up when it waits or sleeps, and when it has run for a
// whole time slice while another thread is waiting for its turn (checked at
// every loop in the translated code; see RECOMP_BACK_EDGE).
#pragma once

namespace retricky::kernel::guest_cpu {

// Waits for this thread's turn, then holds the CPU. Turns are first come,
// first served.
void acquire();

// Gives the CPU to the next waiting thread, if any.
void release();

// Gives the CPU up if this thread's time slice is over and another thread is
// waiting. Called from loops in the translated code.
void yieldIfTimeSliceOver();

// Holds the CPU for the lifetime of the object.
class Hold {
  public:
    Hold() {
        acquire();
    }
    ~Hold() {
        release();
    }
    Hold(const Hold&) = delete;
    Hold& operator=(const Hold&) = delete;
};

// Gives the CPU up for the lifetime of the object, for example while waiting.
class Release {
  public:
    Release() {
        release();
    }
    ~Release() {
        acquire();
    }
    Release(const Release&) = delete;
    Release& operator=(const Release&) = delete;
};

} // namespace retricky::kernel::guest_cpu
