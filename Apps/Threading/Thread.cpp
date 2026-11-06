/*
 * Thread.cpp - Implementation of cooperative threading for Classic Mac OS
 */

#include "Thread.h"
#include <Gestalt.h>

namespace Thread {

// ============================================================================
// Global thread system state
// ============================================================================

static bool gInitialized = false;
static bool gAvailable = false;
static ThreadID gMainThreadId = kNoThreadID;
static int gActiveThreadCount = 0;

// ============================================================================
// Thread system initialization
// ============================================================================

bool initialize() {
    if (gInitialized) {
        return gAvailable;
    }

    // Check if Thread Manager is available
    long response = 0;
    OSErr err = Gestalt(gestaltThreadMgrAttr, &response);

    if (err == noErr && (response & (1 << gestaltThreadMgrPresent))) {
        gAvailable = true;

        // Get the main thread ID
        err = GetCurrentThread(&gMainThreadId);
        if (err != noErr) {
            gAvailable = false;
        }
    } else {
    }

    gInitialized = true;
    return gAvailable;
}

void shutdown() {
    if (!gInitialized) {
        return;
    }

    // Wait for active threads to complete
    int waitCount = 0;
    while (gActiveThreadCount > 0 && waitCount < 100) {
        yield();
        waitCount++;
    }

    // If threads are still active, we proceed with shutdown anyway.

    gInitialized = false;
    gAvailable = false;
    gMainThreadId = kNoThreadID;
}

bool isAvailable() {
    return gAvailable && gInitialized;
}

void yield() {
    if (!gAvailable || !gInitialized) {
        return;
    }

    // Only yield if there are background threads
    if (gActiveThreadCount > 0) {
        YieldToAnyThread();
    }
}

int activeThreadCount() {
    return gActiveThreadCount;
}

// ============================================================================
// Thread tracking - called by AsyncNetworkingClient
// ============================================================================

void incrementActiveCount() {
    gActiveThreadCount++;
}

void decrementActiveCount() {
    if (gActiveThreadCount > 0) {
        gActiveThreadCount--;
    }
}

} // namespace Thread
