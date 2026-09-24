// TestFramework.h
// Longwinter - minimal self-registering test harness.
//
// No external dependency on purpose: the Engine layer must stay buildable
// and testable without pulling in CommonLibSSE or any vcpkg package, so the
// test runner itself has to live on the standard library alone.

#pragma once

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace Longwinter::Tests
{
    using TestFn = void (*)();

    struct TestCase
    {
        std::string name;
        TestFn fn;
    };

    inline std::vector<TestCase>& Registry()
    {
        static std::vector<TestCase> registry;
        return registry;
    }

    inline int& FailureCount()
    {
        static int failures = 0;
        return failures;
    }

    struct Registrar
    {
        Registrar(const char* name, TestFn fn) { Registry().push_back({ name, fn }); }
    };
}

#define LW_TEST(name)                                                                     \
    static void name();                                                                   \
    static ::Longwinter::Tests::Registrar registrar_##name(#name, &name);                 \
    static void name()

#define LW_CHECK(cond)                                                                    \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::cerr << "  FAIL: " << #cond << " (" << __FILE__ << ":" << __LINE__ << ")\n"; \
            ++::Longwinter::Tests::FailureCount();                                        \
        }                                                                                 \
    } while (0)

#define LW_CHECK_EQ(a, b)                                                                  \
    do {                                                                                  \
        auto lw_a = (a);                                                                  \
        auto lw_b = (b);                                                                  \
        if (!(lw_a == lw_b)) {                                                            \
            std::cerr << "  FAIL: " << #a << " == " << #b << " (got " << lw_a             \
                      << ", expected " << lw_b << ") (" << __FILE__ << ":" << __LINE__ << ")\n"; \
            ++::Longwinter::Tests::FailureCount();                                        \
        }                                                                                 \
    } while (0)

// Comparacao com tolerancia, para aritmetica de ponto flutuante do modelo
// termico - igualdade exata (LW_CHECK_EQ) nao serve para floats derivados
// de uma cadeia de multiplicacoes.
#define LW_CHECK_NEAR(a, b, eps)                                                          \
    do {                                                                                  \
        auto lw_a = (a);                                                                  \
        auto lw_b = (b);                                                                  \
        auto lw_diff = std::fabs(static_cast<double>(lw_a) - static_cast<double>(lw_b));  \
        if (lw_diff > (eps)) {                                                            \
            std::cerr << "  FAIL: " << #a << " ~= " << #b << " (got " << lw_a             \
                      << ", expected " << lw_b << ", diff " << lw_diff << " > " << (eps)   \
                      << ") (" << __FILE__ << ":" << __LINE__ << ")\n";                   \
            ++::Longwinter::Tests::FailureCount();                                        \
        }                                                                                 \
    } while (0)
