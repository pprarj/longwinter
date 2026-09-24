// test_placeholder.cpp
// Longwinter - proves the harness assembles, builds, links and runs, with
// LongwinterEngine never seeing a CommonLibSSE header. Fase 1 replaces this
// file with real thermal-model tests.

#include "TestFramework.h"

#include "Engine/Placeholder.h"

using namespace Longwinter::Engine;

LW_TEST(PlaceholderAnswer_IsFortyTwo)
{
    LW_CHECK_EQ(PlaceholderAnswer(), 42);
}
