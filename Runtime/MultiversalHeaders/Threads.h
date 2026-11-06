#pragma once
// The Thread Manager, which the open interfaces leave out. Declarations and
// _ThreadDispatch selectors follow Apple's Threads.h; each selector's high
// byte is the size of the parameters in words.
#include <Multiverse.h>

typedef unsigned long ThreadID;
typedef unsigned short ThreadState;
typedef unsigned long ThreadStyle;
typedef unsigned long ThreadOptions;
typedef void* ThreadTaskRef;

enum {
    kNoThreadID = 0,
    kCurrentThreadID = 1,
    kApplicationThreadID = 2
};

enum {
    kReadyThreadState = 0,
    kStoppedThreadState = 1,
    kRunningThreadState = 2
};

enum {
    kCooperativeThread = 1L << 0,
    kPreemptiveThread = 1L << 1
};

enum {
    kNewSuspend = 1L << 0,
    kUsePremadeThread = 1L << 1,
    kCreateIfNeeded = 1L << 2,
    kFPUNotNeeded = 1L << 3,
    kExactMatchThread = 1L << 4
};

#ifndef gestaltThreadMgrAttr
enum {
    gestaltThreadMgrAttr = 'thds',
    gestaltThreadMgrPresent = 0,
    gestaltSpecificMatchSupport = 1,
    gestaltThreadsLibraryPresent = 2
};
#endif

typedef pascal void* (*ThreadEntryProcPtr)(void* threadParam);
typedef ThreadEntryProcPtr ThreadEntryUPP;
typedef ThreadEntryUPP ThreadEntryTPP;

// 68K has no routine descriptors: a UPP is the procedure itself.
inline ThreadEntryUPP NewThreadEntryUPP(ThreadEntryProcPtr proc) { return proc; }
inline void DisposeThreadEntryUPP(ThreadEntryUPP) {}

pascal OSErr NewThread(ThreadStyle threadStyle, ThreadEntryTPP threadEntry, void* threadParam, Size stackSize,
    ThreadOptions options, void** threadResult, ThreadID* threadMade) M68K_INLINE(0x303C, 0x0E03, 0xABF2);
pascal OSErr CreateThreadPool(ThreadStyle threadStyle, SInt16 numToCreate, Size stackSize)
    M68K_INLINE(0x303C, 0x0501, 0xABF2);
pascal OSErr GetDefaultThreadStackSize(ThreadStyle threadStyle, Size* stackSize)
    M68K_INLINE(0x303C, 0x0413, 0xABF2);
pascal OSErr ThreadCurrentStackSpace(ThreadID thread, unsigned long* freeStack)
    M68K_INLINE(0x303C, 0x0414, 0xABF2);
pascal OSErr DisposeThread(ThreadID threadToDump, void* threadResult, Boolean recycleThread)
    M68K_INLINE(0x303C, 0x0504, 0xABF2);
pascal OSErr YieldToThread(ThreadID suggestedThread) M68K_INLINE(0x303C, 0x0205, 0xABF2);
pascal OSErr YieldToAnyThread(void) M68K_INLINE(0x42A7, 0x303C, 0x0205, 0xABF2);
pascal OSErr GetCurrentThread(ThreadID* currentThreadID) M68K_INLINE(0x303C, 0x0206, 0xABF2);
pascal OSErr GetThreadState(ThreadID threadToGet, ThreadState* threadState) M68K_INLINE(0x303C, 0x0407, 0xABF2);
pascal OSErr SetThreadState(ThreadID threadToSet, ThreadState newState, ThreadID suggestedThread)
    M68K_INLINE(0x303C, 0x0508, 0xABF2);
pascal OSErr SetThreadStateEndCritical(ThreadID threadToSet, ThreadState newState, ThreadID suggestedThread)
    M68K_INLINE(0x303C, 0x0512, 0xABF2);
pascal OSErr ThreadBeginCritical(void) M68K_INLINE(0x303C, 0x000B, 0xABF2);
pascal OSErr ThreadEndCritical(void) M68K_INLINE(0x303C, 0x000C, 0xABF2);
