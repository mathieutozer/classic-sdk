/*
 * Thread.h - Simple cooperative threading for Classic Mac OS
 *
 * A lightweight wrapper around the Mac OS Thread Manager.
 * Designed to be simple and safe - avoids complex C++ features
 * that can cause issues on Classic Mac OS.
 *
 * Usage:
 *
 *   // Initialize threading system (call once at startup)
 *   Thread::initialize();
 *
 *   // In your event loop
 *   while (window.processEvent()) {
 *       Thread::yield();  // Give background threads CPU time
 *   }
 */

#pragma once

#include <Threads.h>

namespace Thread {

// ============================================================================
// Thread system initialization and control
// ============================================================================

// Initialize the threading system. Call once at application startup.
// Returns true if Thread Manager is available and initialization succeeded.
bool initialize();

// Shutdown the threading system. Call before application exit.
void shutdown();

// Check if threading system is available and initialized
bool isAvailable();

// Yield CPU time to other threads. Call this regularly in your event loop.
void yield();

// Get the number of background threads currently running
int activeThreadCount();

// Track active threads (called by AsyncNetworkingClient)
void incrementActiveCount();
void decrementActiveCount();

// ============================================================================
// Simple Future - poll-based result checking
// ============================================================================

// Status of an async operation
enum class FutureStatus {
    Pending,    // Operation in progress
    Ready,      // Operation completed successfully
    Error       // Operation failed
};

// Non-template future base for status checking
struct FutureBase {
    volatile FutureStatus status = FutureStatus::Pending;
    ThreadID threadId = kNoThreadID;
};

// ============================================================================
// Typed futures for specific result types
// These use fixed storage instead of dynamic allocation
// ============================================================================

// Forward declarations
struct PageListFuture;
struct PageBlocksFuture;
struct SyncOpFuture;

} // namespace Thread
