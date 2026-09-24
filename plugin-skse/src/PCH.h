#pragma once

// Precompiled header required by CommonLibSSE-NG. Force-included in every
// file of the Longwinter DLL target (not LongwinterEngine and not
// LongwinterTests - see CMakeLists.txt for the layering rule), guaranteeing
// CommonLib headers are seen before any use of RE/Relocation.h.

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

using namespace std::literals;
