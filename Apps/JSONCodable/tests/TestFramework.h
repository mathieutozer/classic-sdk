#ifndef TEST_FRAMEWORK_H
#define TEST_FRAMEWORK_H

/*
 * TestFramework - A minimal test framework for Classic Mac OS
 *
 * Designed to run in the BasiliskII emulator and output results
 * to a log file in the shared folder for easy inspection.
 *
 * IMPORTANT: This framework avoids static initialization to work
 * correctly on Classic Mac OS where memory management isn't
 * available before InitGraf() is called.
 *
 * Usage:
 *   // Define test functions
 *   void test_my_feature() {
 *       EXPECT_EQ(1, 1);
 *       EXPECT_TRUE(someCondition);
 *   }
 *
 *   // Register in main() AFTER toolbox init
 *   int main() {
 *       InitGraf(&qd.thePort);
 *       // ... other init ...
 *
 *       RUN_TEST(test_my_feature, "My Feature Test");
 *
 *       return TestRunner::finish();
 *   }
 */

#include <cstdio>
#include <cstring>
#include <string>

namespace Test {

// Global state for current test - set before each test runs
struct TestState {
    const char* currentTestName;
    bool currentTestPassed;
    int totalPassed;
    int totalFailed;
    FILE* logFile;
    bool initialized;
};

// Get the global test state (initialized on first use, after toolbox init)
inline TestState& getState() {
    static TestState state = {nullptr, true, 0, 0, nullptr, false};
    return state;
}

// Initialize the test runner - call after toolbox init
inline bool init(const char* logPath = "Unix:test_results.log") {
    TestState& state = getState();

    state.logFile = std::fopen(logPath, "w");
    if (!state.logFile) {
        state.logFile = std::fopen(":test_results.log", "w");
    }
    if (!state.logFile) {
        state.logFile = std::fopen("test_results.log", "w");
    }

    if (!state.logFile) {
        return false;
    }

    std::fprintf(state.logFile, "===========================================\n");
    std::fprintf(state.logFile, "Test Suite Results\n");
    std::fprintf(state.logFile, "===========================================\n\n");
    std::fflush(state.logFile);

    state.totalPassed = 0;
    state.totalFailed = 0;
    state.initialized = true;

    return true;
}

// Start a new test
inline void beginTest(const char* name) {
    TestState& state = getState();
    state.currentTestName = name;
    state.currentTestPassed = true;
}

// Record an assertion result
inline void recordAssertion(bool passed, const char* message, const char* file, int line) {
    TestState& state = getState();

    if (!passed) {
        state.currentTestPassed = false;
        if (state.logFile) {
            std::fprintf(state.logFile, "       %s:%d: %s\n", file, line, message);
            std::fflush(state.logFile);
        }
    }
}

// End the current test and record result
inline void endTest() {
    TestState& state = getState();

    if (state.currentTestPassed) {
        state.totalPassed++;
        if (state.logFile) {
            std::fprintf(state.logFile, "[PASS] %s\n", state.currentTestName);
            std::fflush(state.logFile);
        }
    } else {
        state.totalFailed++;
        if (state.logFile) {
            std::fprintf(state.logFile, "[FAIL] %s\n", state.currentTestName);
            std::fflush(state.logFile);
        }
    }
}

// Finish testing and write summary
inline int finish() {
    TestState& state = getState();

    if (state.logFile) {
        std::fprintf(state.logFile, "\n===========================================\n");
        std::fprintf(state.logFile, "Summary: %d passed, %d failed, %d total\n",
            state.totalPassed, state.totalFailed, state.totalPassed + state.totalFailed);
        std::fprintf(state.logFile, "===========================================\n");
        std::fflush(state.logFile);
        std::fclose(state.logFile);
        state.logFile = nullptr;
    }

    return state.totalFailed > 0 ? 1 : 0;
}

} // namespace Test

// Macro to run a test function
#define RUN_TEST(func, name) \
    do { \
        Test::beginTest(name); \
        func(); \
        Test::endTest(); \
    } while(0)

// Assertion macros
#define EXPECT_TRUE(expr) \
    do { \
        bool _result = (expr); \
        if (!_result) { \
            char _buf[256]; \
            std::snprintf(_buf, sizeof(_buf), "Expected true: %s", #expr); \
            Test::recordAssertion(false, _buf, __FILE__, __LINE__); \
        } \
    } while(0)

#define EXPECT_FALSE(expr) \
    do { \
        bool _result = (expr); \
        if (_result) { \
            char _buf[256]; \
            std::snprintf(_buf, sizeof(_buf), "Expected false: %s", #expr); \
            Test::recordAssertion(false, _buf, __FILE__, __LINE__); \
        } \
    } while(0)

#define EXPECT_EQ(expected, actual) \
    do { \
        auto _expected = (expected); \
        auto _actual = (actual); \
        if (!(_expected == _actual)) { \
            char _buf[256]; \
            std::snprintf(_buf, sizeof(_buf), "Expected %s == %s", #expected, #actual); \
            Test::recordAssertion(false, _buf, __FILE__, __LINE__); \
        } \
    } while(0)

#define EXPECT_NE(expected, actual) \
    do { \
        auto _expected = (expected); \
        auto _actual = (actual); \
        if (_expected == _actual) { \
            char _buf[256]; \
            std::snprintf(_buf, sizeof(_buf), "Expected %s != %s", #expected, #actual); \
            Test::recordAssertion(false, _buf, __FILE__, __LINE__); \
        } \
    } while(0)

#define EXPECT_STR_EQ(expected, actual) \
    do { \
        const char* _expected = (expected); \
        const char* _actual = (actual); \
        if (std::strcmp(_expected, _actual) != 0) { \
            char _buf[512]; \
            std::snprintf(_buf, sizeof(_buf), "Expected \"%s\" but got \"%s\"", _expected, _actual); \
            Test::recordAssertion(false, _buf, __FILE__, __LINE__); \
        } \
    } while(0)

#define EXPECT_GT(a, b) \
    do { \
        auto _a = (a); \
        auto _b = (b); \
        if (!(_a > _b)) { \
            char _buf[256]; \
            std::snprintf(_buf, sizeof(_buf), "Expected %s > %s", #a, #b); \
            Test::recordAssertion(false, _buf, __FILE__, __LINE__); \
        } \
    } while(0)

#define EXPECT_LT(a, b) \
    do { \
        auto _a = (a); \
        auto _b = (b); \
        if (!(_a < _b)) { \
            char _buf[256]; \
            std::snprintf(_buf, sizeof(_buf), "Expected %s < %s", #a, #b); \
            Test::recordAssertion(false, _buf, __FILE__, __LINE__); \
        } \
    } while(0)

#define EXPECT_GE(a, b) \
    do { \
        auto _a = (a); \
        auto _b = (b); \
        if (!(_a >= _b)) { \
            char _buf[256]; \
            std::snprintf(_buf, sizeof(_buf), "Expected %s >= %s", #a, #b); \
            Test::recordAssertion(false, _buf, __FILE__, __LINE__); \
        } \
    } while(0)

#define EXPECT_LE(a, b) \
    do { \
        auto _a = (a); \
        auto _b = (b); \
        if (!(_a <= _b)) { \
            char _buf[256]; \
            std::snprintf(_buf, sizeof(_buf), "Expected %s <= %s", #a, #b); \
            Test::recordAssertion(false, _buf, __FILE__, __LINE__); \
        } \
    } while(0)

#endif // TEST_FRAMEWORK_H
