/*
 * ThreadStubs.cpp - Minimal Thread/Semaphore stubs for preview builds
 *
 * AsyncGraphQLClient references Thread and Semaphore symbols.
 * In sync-only mode (initializeSyncOnly), threading is never used,
 * but the linker still needs these symbols.
 *
 * We can't compile the real Thread.cpp and Semaphore.cpp because they
 * reference QElem members that don't exist in the Retro68 shim's union
 * definition. These stubs provide just enough to satisfy the linker.
 */

#include "Thread.h"
#include "Semaphore.h"

namespace Thread {

bool initialize() { return false; }
void shutdown() {}
bool isAvailable() { return false; }
void yield() {}
int activeThreadCount() { return 0; }
void incrementActiveCount() {}
void decrementActiveCount() {}

// Semaphore stubs - never called in sync-only mode
Semaphore::Semaphore(SInt32) : mExcessSignals(0) {
  mWaitingThreads.qFlags = 0;
  mWaitingThreads.qHead = nullptr;
  mWaitingThreads.qTail = nullptr;
}
Semaphore::~Semaphore() {}
void Semaphore::signal() {}
OSErr Semaphore::wait(SInt32) { return -1; }
OSErr Semaphore::blockThread(SInt32) { return -1; }
void Semaphore::unblockThread(QElemPtr) {}

// SharedQueue stubs
SharedQueue::SharedQueue() : mAvailable(0) {
  mQueue.qFlags = 0;
  mQueue.qHead = nullptr;
  mQueue.qTail = nullptr;
}
SharedQueue::~SharedQueue() {}
void SharedQueue::put(WorkItem*) {}
WorkItem* SharedQueue::next(SInt32) { return nullptr; }
bool SharedQueue::isEmpty() const { return true; }
void SharedQueue::clear() {}

} // namespace Thread
