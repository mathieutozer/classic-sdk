/*
 * Threads.h - Thread Manager shim for native builds
 *
 * Provides the types and constants from the Classic Mac Thread Manager
 * that are referenced by AsyncGraphQLClient, Thread.cpp, and Semaphore.cpp.
 * The actual Toolbox functions are stubbed in ToolboxStubs.cpp.
 */

#pragma once

#include <MacTypes.h>

// Thread ID type
typedef ULONGINT ThreadID;

// Special thread ID constants
enum {
  kNoThreadID       = 0,
  kCurrentThreadID  = 1
};

// Thread styles
typedef ULONGINT ThreadStyle;
enum {
  kCooperativeThread = 1
};

// Thread states
typedef INTEGER ThreadState;
enum {
  kReadyThreadState   = 0,
  kStoppedThreadState = 1,
  kRunningThreadState = 2
};

// Thread options
typedef ULONGINT ThreadOptions;
enum {
  kCreateIfNeeded    = 1,
  kNewSuspend        = (1 << 2),
  kUsePremadeThread  = (1 << 3)
};

// Thread entry point
typedef pascal void* (*ThreadEntryProcPtr)(void* threadParam);
typedef ThreadEntryProcPtr ThreadEntryTPP;
typedef ThreadEntryProcPtr ThreadEntryUPP;

// Gestalt selector for Thread Manager
enum {
  gestaltThreadMgrAttr    = 'thds',
  gestaltThreadMgrPresent = 0
};

// Create/dispose UPP macros
#define NewThreadEntryUPP(proc) ((ThreadEntryUPP)(proc))
#define DisposeThreadEntryUPP(upp)

// Thread Manager functions (implemented as stubs in ToolboxStubs.cpp)
pascal OSErr NewThread(ThreadStyle style, ThreadEntryTPP entry, void* param,
                       Size stackSize, ThreadOptions options,
                       void** result, ThreadID* threadID);
pascal void DisposeThread(ThreadID threadID, void* result, Boolean recycle);
pascal void YieldToAnyThread(void);
pascal OSErr GetCurrentThread(ThreadID* threadID);
pascal OSErr SetThreadState(ThreadID threadID, ThreadState newState,
                            ThreadID suggestedThread);
pascal OSErr SetThreadStateEndCritical(ThreadID threadID, ThreadState newState,
                                       ThreadID suggestedThread);
pascal void ThreadBeginCritical(void);
pascal void ThreadEndCritical(void);
