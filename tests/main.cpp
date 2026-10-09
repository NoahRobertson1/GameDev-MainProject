#include "TestFramework.h"

#include <exception>
#include <iostream>

int main()
{
    int failedTests = 0;

    for (const test::TestCase& testCase : test::Registry())
    {
        test::CurrentFailures() = 0;

        try
        {
            testCase.function();
        }
        catch (const std::exception& exception)
        {
            ++test::CurrentFailures();
            std::cerr << "    Unhandled exception: " << exception.what() << '\n';
        }

        const bool passed = test::CurrentFailures() == 0;
        std::cout << (passed ? "[PASS] " : "[FAIL] ") << testCase.name << '\n';
        if (!passed)
        {
            ++failedTests;
        }
    }

    std::cout << '\n' << test::Registry().size() - failedTests << '/' << test::Registry().size() << " tests passed\n";
    return failedTests == 0 ? 0 : 1;
}
