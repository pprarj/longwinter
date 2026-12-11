cmake_minimum_required(VERSION 3.21)

# ---------------------------------------------------------------------------
# Longwinter - SKSE plugin (CommonLibSSE-NG)
#
# Build layout follows the other SKSE plugins of this series (same submodule
# consumption pattern, same vcpkg toolchain wiring, same VS2022 +
# x64-windows-static-md triplet). See CLAUDE.md
# section 3 ("O nucleo de simulacao e PURO") for why this project needs the
# same separation with an extra guarantee the siblings don't have: a test
# target that proves it.
#
# TWO-LAYER SEPARATION, enforced by CMake targets, not just by convention:
#   LongwinterEngine  - pure logic. NO CommonLibSSE header may ever appear
#                       under src/Engine/. This is the ONLY target the unit
#                       tests link against, and the only target Fase 1's
#                       thermal model is allowed to grow inside.
#   LongwinterTests   - standalone executable, links ONLY against
#                       LongwinterEngine. No vcpkg dependency, no SKSE
#                       runtime needed to build or run it - this is what
#                       lets the suite run in milliseconds on the bench
#                       instead of 50-90 seconds per round in game.
#   Longwinter        - the actual SKSE plugin DLL (src/plugin.cpp). Fase 0
#                       ships it as a bare loader with no mechanic; Fase 2's
#                       adaptation layer (clima, celula, armadura) links
#                       against it and against LongwinterEngine.
#
# The Engine target quebrando por falta de header de engine e o
# comportamento CORRETO caso alguem tente incluir CommonLib dentro dele -
# nao e obstaculo a contornar (CLAUDE.md secao 3).
# ---------------------------------------------------------------------------

project(
    Longwinter
    VERSION 1.2.0
    LANGUAGES CXX
)

# CommonLibSSE-NG requires C++23.
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------------------
# Version.h generated from src/Version.h.in. @ONLY: only expands @VAR@.
# ---------------------------------------------------------------------------
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/Version.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/Version.h"
    @ONLY
)

# ---------------------------------------------------------------------------
# Engine layer: pure logic, zero CommonLibSSE dependency. Built and linked
# BEFORE the CommonLibSSE submodule is even considered, so this target has
# no include path into extern/commonlibsse-ng at all - the separation is
# structural, not a promise.
#
# Fase 1 (Engine/Thermal/): the pure thermal model, decided in full before
# it was written, in the private workspace. Fase 0's
# Placeholder.* is gone - this is the real model it stood in for.
# ---------------------------------------------------------------------------
add_library(LongwinterEngine STATIC
    src/Engine/Thermal/ThermalModel.cpp
    src/Engine/Thermal/DifficultyTable.cpp
    src/Engine/Thermal/RacialTable.cpp
    src/Engine/Thermal/StageTable.cpp
)
target_compile_features(LongwinterEngine PUBLIC cxx_std_23)
target_include_directories(LongwinterEngine PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

# ---------------------------------------------------------------------------
# Apply layer (Fase 4): what the thermal output DOES to the actor - damage,
# death, faint, continuous penalties, cast-time offset - decided as plain
# numbers. Same rule as the Engine: NO CommonLibSSE header under src/Apply/.
# The runtime touches the actor; this only says what to touch it with, which
# is what lets every consequence be tested on the bench.
# ---------------------------------------------------------------------------
add_library(LongwinterApply STATIC
    src/Apply/ActorAxes.cpp
    src/Apply/Consequences.cpp
    src/Apply/NpcConsequences.cpp
    src/Apply/FollowerConsequences.cpp
    src/Apply/Visual.cpp
    src/Apply/Thermometer.cpp
    src/Apply/Reading.cpp
    src/Apply/Frostbite.cpp
    src/Apply/Faint.cpp
    src/Apply/StageEffect.cpp
    src/Apply/Markers.cpp
    src/Apply/Intro.cpp
    src/Apply/IntroMemory.cpp
)
target_compile_features(LongwinterApply PUBLIC cxx_std_23)
target_link_libraries(LongwinterApply PUBLIC LongwinterEngine)

# ---------------------------------------------------------------------------
# Mapper layer (Fase 2): the pure half of the harvest layer. It receives
# plain structs the engine-facing reader filled (worn pieces as keyword
# EditorIDs, a cell snapshot, nearby heat as tier + distance) and turns
# them into ThermalInput. Same rule as the Engine: NO CommonLibSSE header
# under src/Mapper/ - which is what lets the tests cover the whole mapping,
# not just the model, on the bench.
# ---------------------------------------------------------------------------
add_library(LongwinterMapper STATIC
    src/Mapper/Clothing.cpp
    src/Mapper/ClothingOverrides.cpp
    src/Mapper/CellClimate.cpp
    src/Mapper/Body.cpp
    src/Mapper/HeatSeed.cpp
    src/Mapper/Ini.cpp
    src/Mapper/IniWriter.cpp
    src/Mapper/SettingsCatalog.cpp
    src/Mapper/Assemble.cpp
    src/Mapper/ExternalTent.cpp
    src/Mapper/ExternalMagic.cpp
    src/Mapper/NaturalHeat.cpp
    src/Mapper/ExternalFire.cpp
    src/Mapper/Dump.cpp
    src/Mapper/Camp.cpp
    src/Mapper/CampPlan.cpp
    src/Mapper/CampWheel.cpp
    src/Mapper/Campfire.cpp
    src/Mapper/Rest.cpp
    src/Mapper/Magic.cpp
    src/Mapper/MagicCatalog.cpp
    src/Mapper/ActorTier.cpp
    src/Mapper/ActorRoster.cpp
    src/Mapper/WornArmor.cpp
    src/Mapper/Contract.cpp
    src/Mapper/Weather.cpp
    src/Mapper/KeyNames.cpp
    src/Mapper/Clock.cpp
    src/Mapper/Food.cpp
    src/Mapper/Skill.cpp
    src/Mapper/LoadArm.cpp
)
target_compile_features(LongwinterMapper PUBLIC cxx_std_23)
target_link_libraries(LongwinterMapper PUBLIC LongwinterEngine LongwinterApply)

# ---------------------------------------------------------------------------
# Unit tests: standalone executable, no vcpkg/SKSE toolchain required to
# build or run. Fase 1: the real thermal-model suite - entregavel 2 of the
# phase document, as much the deliverable as the model itself.
# ---------------------------------------------------------------------------
add_executable(LongwinterTests
    src/Runtime/PreferenceFiles.cpp
    tests/main.cpp
    tests/test_thermal_stages.cpp
    tests/test_thermal_inertia.cpp
    tests/test_thermal_heat_rate.cpp
    tests/test_thermal_frostbite.cpp
    tests/test_thermal_extremes.cpp
    tests/test_thermal_volume.cpp
    tests/test_thermal_difficulty.cpp
    tests/test_thermal_debt.cpp
    tests/test_thermal_degenerate.cpp
    tests/test_thermal_transform.cpp
    tests/test_thermal_wetness.cpp
    tests/test_thermal_clothing_form.cpp
    tests/test_mapper_clothing.cpp
    tests/test_clothing_overrides.cpp
    tests/test_mapper_cell.cpp
    tests/test_natural_heat.cpp
    tests/test_lined_slope.cpp
    tests/test_external_tents.cpp
    tests/test_external_fires.cpp
    tests/test_rodada11_x.cpp
    tests/test_rodada11_y.cpp
    tests/test_rodada11_z.cpp
    tests/test_rodada11_z1.cpp
    tests/test_rodada11_z2.cpp
    tests/test_release_101.cpp
    tests/test_mapper_body.cpp
    tests/test_mapper_heat_ini.cpp
    tests/test_mapper_perks.cpp
    tests/test_mapper_camp.cpp
    tests/test_mapper_camp_plan.cpp
    tests/test_mapper_camp_site.cpp
    tests/test_rest.cpp
    tests/test_mapper_magic.cpp
    tests/test_mapper_magic_catalog.cpp
    tests/test_mapper_actor_tier.cpp
    tests/test_mapper_roster.cpp
    tests/test_mapper_worn_armor.cpp
    tests/test_mapper_contract.cpp
    tests/test_apply_thermometer.cpp
    tests/test_mapper_ini_writer.cpp
    tests/test_preference_files.cpp
    tests/test_mapper_settings_catalog.cpp
    tests/test_apply_npc.cpp
    tests/test_apply_follower.cpp
    tests/test_apply_axes.cpp
    tests/test_apply_consequences.cpp
    tests/test_apply_debt.cpp
    tests/test_apply_ledger.cpp
    tests/test_apply_visual.cpp
    tests/test_heat_wipe.cpp
    tests/test_fase10_etapaA.cpp
    tests/test_fase10_wet_cold.cpp
    tests/test_fase10_umidade.cpp
    tests/test_apply_faint.cpp
    tests/test_conserto_1104.cpp
    tests/test_conserto_1104_noite.cpp
    tests/test_conserto_efeitos_nome.cpp
    tests/test_fase10f_g.cpp
    tests/test_fase10g_c.cpp
    tests/test_conserto_1113.cpp
    tests/test_conserto_1114.cpp
    tests/test_conserto_frio_local.cpp
    tests/test_conserto_rodada3.cpp
    tests/test_conserto_rodada4.cpp
    tests/test_conserto_rodada4b.cpp
    tests/test_conserto_rodada5.cpp
    tests/test_conserto_rodada5b.cpp
    tests/test_conserto_rodada6.cpp
    tests/test_conserto_rodada7.cpp
    tests/test_fase12_a.cpp
    tests/test_fase12_b.cpp
    tests/test_fase12_c.cpp
    tests/test_fase13.cpp
    tests/test_fase14.cpp
    tests/test_fase14_b.cpp
    tests/test_fase12_d.cpp
    tests/test_fase12_e.cpp
    tests/test_fase12_f.cpp
    tests/test_fase12_f2.cpp
    tests/test_fase15.cpp
    tests/test_fase16.cpp
    tests/test_fase17.cpp
    tests/test_conserto_r9a.cpp
    tests/test_conserto_r9b.cpp
    tests/test_fase18.cpp
    tests/test_conserto_crash_carga.cpp
    tests/test_conserto_r10a.cpp
    tests/test_conserto_r10b.cpp
    tests/test_conserto_r10c.cpp
    tests/test_conserto_1_7_104.cpp
)
target_link_libraries(LongwinterTests PRIVATE LongwinterMapper)
# The shipped INI template, so a test can hold it and the binding table in
# sync (every key it documents must apply without rejection).
target_compile_definitions(LongwinterTests PRIVATE
    LW_INI_TEMPLATE="${CMAKE_CURRENT_SOURCE_DIR}/../SKSE/Plugins/Longwinter.ini"
    LW_INI_REAL="${CMAKE_CURRENT_SOURCE_DIR}/tests/data/Longwinter-installed.ini"
)
target_compile_features(LongwinterTests PRIVATE cxx_std_23)

enable_testing()
add_test(NAME LongwinterTests COMMAND LongwinterTests)

# ---------------------------------------------------------------------------
# CommonLibSSE-NG comes from the git submodule at extern/commonlibsse-ng
# (alandtse/CommonLibVR, branch ng, pinned to v6.7.1 - same fork and version
# as every other C++ project in this tree). BUILD_TESTS is the submodule's
# own option (default ON); its Catch2 tests are not ours to run.
# ---------------------------------------------------------------------------
set(BUILD_TESTS OFF CACHE BOOL "Disable CommonLibSSE-NG tests in consumer" FORCE)

# Longwinter targets SE/AE only (CLAUDE.md - nenhuma mencao a VR no
# levantamento). The submodule defaults ENABLE_SKYRIM_VR to ON, which
# requires a vendored openvr.h this project has no reason to carry - same
# rationale as the other plugins of this series.
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "Longwinter does not target VR" FORCE)

add_subdirectory(extern/commonlibsse-ng EXCLUDE_FROM_ALL)

include(extern/commonlibsse-ng/cmake/CommonLibSSE.cmake)

# add_commonlibsse_plugin creates the DLL target, wires up CommonLibSSE
# linkage, and auto-generates the SKSE version boilerplate. AUTHOR is the
# public author name - never the developer's real name.
add_commonlibsse_plugin(
    ${PROJECT_NAME}
    AUTHOR "Awrawra"
    SOURCES
        src/plugin.cpp
        src/PluginDeclaration.cpp
        src/Runtime/Camp.cpp
        src/Runtime/CampPersistence.cpp
        src/Runtime/Wardrobe.cpp
        src/Runtime/BedRest.cpp
        src/Runtime/Config.cpp
        src/Runtime/PreferenceFiles.cpp
        src/Runtime/Consequences.cpp
        src/Runtime/Contract.cpp
        src/Runtime/Magic.cpp
    src/Runtime/ExternalMagic.cpp
    src/Runtime/NaturalHeat.cpp
        src/Runtime/Markers.cpp
        src/Runtime/Npcs.cpp
        src/Runtime/Hud.cpp
        src/Runtime/Reader.cpp
        src/Runtime/Rescue.cpp
        src/Runtime/Rest.cpp
        src/Runtime/Settings.cpp
        src/Runtime/SettingsPage.cpp
        src/Runtime/ClothingPage.cpp
        src/Runtime/CampWheel.cpp
        src/Runtime/StageEffect.cpp
        src/Runtime/Thermometer.cpp
        src/Runtime/Skill.cpp
        src/Runtime/Intro.cpp
        src/Runtime/Tick.cpp
        src/Runtime/WalkingStick.cpp
        src/Runtime/HotMeal.cpp
        src/Runtime/FoodCard.cpp
        src/Runtime/Visual.cpp
        src/Runtime/HeatIdle.cpp
)

# The generated __LongwinterPlugin.cpp declares StructCompatibility::Independent only; the hand-written
# src/PluginDeclaration.cpp adds the Address Library v5 bit (D159), so the generated unit leaves the
# target - two definitions of SKSEPlugin_Version would not link.
get_target_property(Longwinter_sources ${PROJECT_NAME} SOURCES)
list(REMOVE_ITEM Longwinter_sources "${CMAKE_CURRENT_BINARY_DIR}/__${PROJECT_NAME}Plugin.cpp")
set_target_properties(${PROJECT_NAME} PROPERTIES SOURCES "${Longwinter_sources}")

target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_23)

find_package(directxtk CONFIG REQUIRED)
target_link_libraries(${PROJECT_NAME} PRIVATE
    LongwinterMapper
    Microsoft::DirectXTK
)

# ---------------------------------------------------------------------------
# Reproducible build of the shipped DLL (decision D102, recorded in the
# private workspace; a sibling project measured the mechanism first).
#
# Without /Brepro the linker stamps the wall clock into the PE TimeDateStamp -
# once in the COFF header and once more in the IMAGE_DEBUG_DIRECTORY entry
# that mirrors it. That was measured exactly: two clean builds
# of identical source differed by 4 bytes out of 724992, every one of them
# timestamp, which is enough to break any comparison by hash.
#
# /Brepro replaces the timestamp with a deterministic value derived from the
# link inputs, so rebuilding a given commit reproduces the same bytes. Two
# reasons, and they are independent:
#
#  - IDENTITY: a hash names the code again, not a build event. This project
#    had three different binaries called 0.2.2; with this line, "this DLL came
#    from this commit" is checkable.
#  - DEVELOPMENT COST, every day: the deploy below is copy_if_different, and
#    without this line the bytes ALWAYS differ, so every build - even one that
#    changed nothing - rewrites the DLL the game loads. With the game running
#    that fails on a locked file; with another session measuring in game it
#    swaps the binary under the measurement in silence. With it, a build that
#    changed nothing copies nothing.
#
# Applied only to the plugin DLL: it is the distributed artifact. The test
# executable never ships and nobody compares its hash.
# ---------------------------------------------------------------------------
if(MSVC)
    target_link_options(${PROJECT_NAME} PRIVATE "/Brepro")
endif()

# Where the generated Version.h is found by #include "Version.h".
# SKSE Menu Framework (D149): optional settings pages. Vendored consumer
# header, resolved at run time - no import library (extern/SKSEMenuFramework/README.txt).
target_include_directories(${PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/extern/SKSEMenuFramework"
)
target_include_directories(${PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
)

# PCH.h is mandatory for CommonLibSSE-NG. Applies ONLY to the plugin DLL
# target - LongwinterEngine and LongwinterTests never see it, which is what
# keeps them free of the CommonLib dependency.
target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)

# ---------------------------------------------------------------------------
# Copies the DLL to the deploy mod folder after each build. Mirrors the
# LODESTONE_OUTPUT_FOLDER pattern, but Longwinter is a two-repository project
# (decision D001, in the private workspace): the artifact MO2 reads lives in
# the PRIVATE root
# (..\..\SKSE\Plugins from here - plugin-skse -> longwinter-src -> root), not
# in this public repository's own SKSE\ folder.
# ---------------------------------------------------------------------------
if(NOT DEFINED LONGWINTER_OUTPUT_FOLDER AND DEFINED ENV{LONGWINTER_OUTPUT_FOLDER})
    set(LONGWINTER_OUTPUT_FOLDER "$ENV{LONGWINTER_OUTPUT_FOLDER}")
endif()

if(NOT DEFINED LONGWINTER_OUTPUT_FOLDER)
    set(LONGWINTER_OUTPUT_FOLDER "${CMAKE_CURRENT_SOURCE_DIR}/../../SKSE/Plugins")
endif()

if(LONGWINTER_OUTPUT_FOLDER)
    message(STATUS "DLL deploy folder: ${LONGWINTER_OUTPUT_FOLDER}")
    add_custom_command(
        TARGET ${PROJECT_NAME}
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${LONGWINTER_OUTPUT_FOLDER}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:${PROJECT_NAME}>" "${LONGWINTER_OUTPUT_FOLDER}"
        VERBATIM
    )
endif()
