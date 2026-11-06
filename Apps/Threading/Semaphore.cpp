/*
 * Semaphore.cpp - Simple semaphore implementation for Classic Mac OS
 *
 * Based on PowerPlant's LSemaphore, but simplified for our use case.
 */

#include "Semaphore.h"
#include <string.h>

namespace Thread {

// ============================================================================
// Thread queue element - used to track waiting threads
// ============================================================================

struct ThreadQueueElem {
    QueueLink qLink;
    ThreadID threadId;
    OSErr error;        // Error code to return to waiting thread
};

// ============================================================================
// Semaphore implementation
// ============================================================================

Semaphore::Semaphore(SInt32 initialCount)
    : mExcessSignals(initialCount)
{
    mWaitingThreads.qFlags = 0;
    mWaitingThreads.qHead = nullptr;
    mWaitingThreads.qTail = nullptr;
}

Semaphore::~Semaphore() {
    // Unblock all waiting threads with an error
    ThreadBeginCritical();
    while (mWaitingThreads.qHead != nullptr) {
        QElemPtr qEl = mWaitingThreads.qHead;
        Dequeue(qEl, &mWaitingThreads);

        ThreadQueueElem* elem = reinterpret_cast<ThreadQueueElem*>(qEl);
        elem->error = -1;  // Error: semaphore destroyed

        // Wake the thread
        SetThreadState(elem->threadId, kReadyThreadState, kNoThreadID);
        ++mExcessSignals;
    }
    ThreadEndCritical();
}

void Semaphore::signal() {
    ThreadBeginCritical();

    if (mExcessSignals < 0) {
        // There's a thread waiting - wake it up
        unblockThread(mWaitingThreads.qHead);
    } else {
        // No threads waiting - just increment count
        ++mExcessSignals;
    }

    ThreadEndCritical();

    // Give the unblocked thread a chance to run
    YieldToAnyThread();
}

OSErr Semaphore::wait(SInt32 milliSeconds) {
    ThreadBeginCritical();

    OSErr err = noErr;

    // Is the semaphore already signaled?
    if (mExcessSignals > 0) {
        --mExcessSignals;
        ThreadEndCritical();
        return noErr;
    }

    // No-wait mode - just return timeout
    if (milliSeconds == kNoWait) {
        ThreadEndCritical();
        return -1;  // Would block
    }

    // Need to block - call helper while in critical section
    err = blockThread(milliSeconds);

    // Note: blockThread calls SetThreadStateEndCritical, so we're
    // no longer in a critical section when we return

    return err;
}

OSErr Semaphore::blockThread(SInt32 /* milliSeconds */) {
    // For simplicity, we ignore the timeout and wait forever
    // A full implementation would use Time Manager for timeouts

    // Decrement signal count (negative = threads waiting)
    --mExcessSignals;

    // Create queue element for this thread
    ThreadQueueElem elem;
    elem.qLink.qLink = nullptr;
    elem.qLink.qType = 0;
    GetCurrentThread(&elem.threadId);
    elem.error = noErr;

    // Add ourselves to the waiting queue
    Enqueue(reinterpret_cast<QElemPtr>(&elem.qLink), &mWaitingThreads);

    // Atomically end critical section and stop thread
    // This is the key to correct synchronization!
    OSErr err = SetThreadStateEndCritical(kCurrentThreadID, kStoppedThreadState, kNoThreadID);

    // When we wake up, we're here
    // Enter critical section to safely check our state
    ThreadBeginCritical();

    // Remove ourselves from queue if still there (shouldn't be, but be safe)
    Dequeue(reinterpret_cast<QElemPtr>(&elem.qLink), &mWaitingThreads);

    // Get any error that was set
    err = elem.error;

    ThreadEndCritical();

    return err;
}

void Semaphore::unblockThread(QElemPtr qEl) {
    // Must be called while in critical section!

    if (qEl == nullptr) {
        return;
    }

    // Remove from queue
    Dequeue(qEl, &mWaitingThreads);

    // Get thread info
    ThreadQueueElem* elem = reinterpret_cast<ThreadQueueElem*>(qEl);
    elem->error = noErr;

    // Increment signal count
    ++mExcessSignals;

    // Wake the thread
    SetThreadState(elem->threadId, kReadyThreadState, kNoThreadID);
}

// ============================================================================
// SharedQueue implementation
// ============================================================================

SharedQueue::SharedQueue()
    : mAvailable(0)
{
    mQueue.qFlags = 0;
    mQueue.qHead = nullptr;
    mQueue.qTail = nullptr;
}

SharedQueue::~SharedQueue() {
    clear();
}

void SharedQueue::put(WorkItem* item) {
    if (item == nullptr) {
        return;
    }

    // Add to queue (thread-safe via critical section)
    ThreadBeginCritical();
    item->qLink.qLink = nullptr;
    item->qLink.qType = 0;
    Enqueue(reinterpret_cast<QElemPtr>(&item->qLink), &mQueue);
    ThreadEndCritical();

    // Signal that an item is available
    mAvailable.signal();
}

WorkItem* SharedQueue::next(SInt32 milliSeconds) {
    // Wait for an item to be available
    OSErr err = mAvailable.wait(milliSeconds);
    if (err != noErr) {
        return nullptr;  // Timeout or error
    }

    // Get item from queue
    ThreadBeginCritical();

    QElemPtr qEl = mQueue.qHead;
    if (qEl != nullptr) {
        Dequeue(qEl, &mQueue);
    }

    ThreadEndCritical();

    if (qEl == nullptr) {
        return nullptr;
    }

    // Convert back to WorkItem
    // The qLink is at the start of WorkItem, so this cast works
    return reinterpret_cast<WorkItem*>(qEl);
}

bool SharedQueue::isEmpty() const {
    return mQueue.qHead == nullptr;
}

void SharedQueue::clear() {
    ThreadBeginCritical();
    while (mQueue.qHead != nullptr) {
        QElemPtr qEl = mQueue.qHead;
        Dequeue(qEl, &mQueue);
        // Note: We don't free the items - caller is responsible
    }
    ThreadEndCritical();
}

} // namespace Thread
