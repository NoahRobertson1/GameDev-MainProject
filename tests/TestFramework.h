#pragma once

// Minimal self-registering test framework, kept in-repo to avoid another
// downloaded dependency.
//
//   TEST_CASE(SomethingWorks)
//   {
//       CHECK(1 + 1 == 2);
//   }

#include <iostream>
#include <vector>

namespace test
{
    struct TestCase
    {
        const char* name;
        void (*function)();
    };

    inline std::vector<TestCase>& Registry()
    {
        static std::vector<TestCase> tests;
        return tests;
    }

    inline int& CurrentFailures()
    {
        static int failures = 0;
        return failures;
    }

    struct Registrar
    {
        Registrar(const char* name, void (*function)())
        {
            Registry().push_back({ name, function });
        }
    };

    inline void ReportFailure(const char* expression, const char* file, int line)
    {
        ++CurrentFailures();
        std::cerr << "    " << file << '(' << line << "): CHECK failed: " << expression << '\n';
    }
}

#define TEST_CASE(name)                                               \
    static void name();                                               \
    static const ::test::Registrar name##Registrar(#name, &name);     \
    static void name()

#define CHECK(expression)                                                     \
    do                                                                        \
    {                                                                         \
        if (!(expression))                                                    \
        {                                                                     \
            ::test::ReportFailure(#expression, __FILE__, __LINE__);           \
        }                                                                     \
    } while (false)
