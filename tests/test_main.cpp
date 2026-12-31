#include <iostream>

#include "test_framework.hpp"

int main() {
    int passed = 0;
    int failed = 0;

    for (const auto& tc : termi_rex::test::registry()) {
        try {
            tc.fn();
            ++passed;
            std::cout << "[PASS] " << tc.name << '\n';
        } catch (const std::exception& ex) {
            ++failed;
            std::cerr << "[FAIL] " << tc.name << ": " << ex.what() << '\n';
        }
    }

    std::cout << "\nRan " << (passed + failed) << " tests: "
              << passed << " passed, " << failed << " failed.\n";
    return failed == 0 ? 0 : 1;
}
