// main.cpp
// Longwinter - unit test runner entry point.

#include "TestFramework.h"

int main()
{
    int total = 0;
    for (const auto& test : Longwinter::Tests::Registry()) {
        std::cout << "[RUN]  " << test.name << "\n";
        test.fn();
        ++total;
    }

    const int failures = Longwinter::Tests::FailureCount();
    if (failures > 0) {
        std::cerr << total << " test case(s) run, " << failures << " assertion failure(s).\n";
        return 1;
    }

    std::cout << total << " test case(s) run, all assertions passed.\n";
    return 0;
}
