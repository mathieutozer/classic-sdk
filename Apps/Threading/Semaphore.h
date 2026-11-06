/*
 * Semaphore.h - Simple semaphore for Classic Mac OS threading
 *
 * Based on PowerPlant's LSemaphore implementation.
 * Provides proper blocking synchronization for the worker thread.
 */

#pragma once

#include <Threads.h>
#include <OSUtils.h>

namespace Thread {

// The fields every Toolbox queue element starts with, which Enqueue and
// Dequeue use. QElem itself differs between interfaces: Apple's is a struct
// with these fields, the open interfaces' a union of whole queue elements.
struct QueueLink {
    QElemPtr qLink;
    short qType;
};

// Wait forever constant
const SInt32 kWaitForever = -1;
const SInt32 kNoWait = 0;

/*
 * Simple counting semaphore for thread synchronization.
 *
 * Usage:
 *   Semaphore sem;  // Create with count 0
 *
 *   // Worker thread:
 *   sem.wait();  // Blocks until signaled
 *
 *   // Main thread:
 *   sem.signal();  // Wakes waiting thread
 */
class Semaphore {
public:
    // Create semaphore with initial count (default 0)
    Semaphore(SInt32 initialCount = 0);
    ~Semaphore();

    // Signal the semaphore (increment count, wake one waiter)
    void signal();

    // Wait on the semaphore (decrement count, block if count <= 0)
    // Returns noErr on success, or error code on timeout/failure
    OSErr wait(SInt32 milliSeconds = kWaitForever);

    // Non-copyable
    Semaphore(const Semaphore&) = delete;
    Semaphore& operator=(const Semaphore&) = delete;

private:
    SInt32 mExcessSignals;  // Signal count (positive = available, negative = waiting)
    QHdr mWaitingThreads;   // Queue of threads waiting on this semaphore

    // Block the current thread
    OSErr blockThread(SInt32 milliSeconds);

    // Unblock a waiting thread
    void unblockThread(QElemPtr qEl);
};

/*
 * Simple shared queue for passing work to worker thread.
 *
 * Uses a semaphore for blocking - the worker blocks on Next()
 * until an item is available.
 */
struct WorkItem {
    QueueLink qLink;    // For linking in queue
    void* data;         // User data
    int type;           // Item type/command
};

class SharedQueue {
public:
    SharedQueue();
    ~SharedQueue();

    // Add an item to the queue (called from main thread)
    void put(WorkItem* item);

    // Get next item, blocking until one is available
    // Called from worker thread
    WorkItem* next(SInt32 milliSeconds = kWaitForever);

    // Check if queue is empty (non-blocking)
    bool isEmpty() const;

    // Clear all items from queue
    void clear();

private:
    QHdr mQueue;
    Semaphore mAvailable;
};

} // namespace Thread
