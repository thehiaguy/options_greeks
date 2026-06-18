#include <iostream>

#include "test_framework.hpp"

int main() {
    using namespace og::test;
    int failed_cases = 0;
    for (auto& c : registry()) {
        int before = fail_count();
        c.fn();
        bool ok = (fail_count() == before);
        std::cout << (ok ? "[ ok ] " : "[FAIL] ") << c.name << "\n";
        if (!ok) ++failed_cases;
    }
    std::cout << "\n"
              << check_count() << " checks, " << fail_count() << " failures across "
              << registry().size() << " cases (" << failed_cases << " failed)\n";
    return fail_count() ? 1 : 0;
}
