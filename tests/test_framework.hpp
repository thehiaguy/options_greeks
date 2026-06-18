// Minimal self-registering test harness (no external dependency).
//
// Each TEST_CASE registers itself into a shared registry; tests/test_main.cpp
// provides main() and runs them. CHECK / CHECK_CLOSE record failures without
// aborting, so one bad assertion doesn't hide the rest of a case.
#pragma once

#include <cmath>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

namespace og::test {

struct Case {
    std::string name;
    std::function<void()> fn;
};

inline std::vector<Case>& registry() {
    static std::vector<Case> r;
    return r;
}
inline int& check_count() {
    static int c = 0;
    return c;
}
inline int& fail_count() {
    static int f = 0;
    return f;
}

struct Registrar {
    Registrar(std::string name, std::function<void()> fn) {
        registry().push_back({std::move(name), std::move(fn)});
    }
};

inline void fail(const std::string& msg, const char* file, int line) {
    ++fail_count();
    std::cerr << "    FAIL " << file << ":" << line << "  " << msg << "\n";
}

}  // namespace og::test

#define OG_CAT2(a, b) a##b
#define OG_CAT(a, b) OG_CAT2(a, b)

#define TEST_CASE(NAME)                                                       \
    static void OG_CAT(og_tc_, __LINE__)();                                   \
    static ::og::test::Registrar OG_CAT(og_reg_, __LINE__)(                   \
        NAME, &OG_CAT(og_tc_, __LINE__));                                     \
    static void OG_CAT(og_tc_, __LINE__)()

#define CHECK(COND)                                                          \
    do {                                                                     \
        ++::og::test::check_count();                                         \
        if (!(COND))                                                         \
            ::og::test::fail("CHECK(" #COND ")", __FILE__, __LINE__);        \
    } while (0)

#define CHECK_CLOSE(A, B, TOL)                                               \
    do {                                                                     \
        ++::og::test::check_count();                                         \
        double _a = (A), _b = (B), _t = (TOL);                              \
        if (!(std::fabs(_a - _b) <= _t))                                     \
            ::og::test::fail("CHECK_CLOSE(" #A ", " #B "): " +              \
                                 std::to_string(_a) + " vs " +              \
                                 std::to_string(_b) + "  (|d|=" +           \
                                 std::to_string(std::fabs(_a - _b)) +       \
                                 " > " + std::to_string(_t) + ")",          \
                             __FILE__, __LINE__);                            \
    } while (0)
