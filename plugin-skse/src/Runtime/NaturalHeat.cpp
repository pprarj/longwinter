#include "Runtime/NaturalHeat.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>

namespace Longwinter::Runtime
{
    namespace
    {
        bool IsFireBase(RE::FormType type)
        {
            switch (type) {
            case RE::FormType::Static:
            case RE::FormType::MovableStatic:
            case RE::FormType::Activator:
            case RE::FormType::Light:
            case RE::FormType::Furniture:
                return true;
            default:
                return false;
            }
        }

        RE::TESWaterForm* WaterType(RE::TESObjectCELL& cell, RE::TESWorldSpace& world)
        {
            if (!cell.cellFlags.all(RE::TESObjectCELL::Flag::kHasWater)) {
                return nullptr;
            }
            if (const auto* own = cell.extraList.GetByType<RE::ExtraCellWaterType>(); own && own->water) {
                return own->water;
            }
            auto* source = &world;
            for (int i = 0; i < 8 && source->parentWorld &&
                source->parentUseFlags.any(RE::TESWorldSpace::ParentUseFlag::kUseWaterData); ++i) {
                source = source->parentWorld;
            }
            return source->worldWater;
        }
    }

    void ReadNaturalHeatCatalog(RE::TESDataHandler& handler, Mapper::NaturalHeatCatalog& catalog)
    {
        catalog = {};
        const std::filesystem::path directory("Data/SKSE/Plugins/Longwinter/NaturalHeat");
        std::error_code error;
        std::filesystem::directory_iterator next(directory, error);
        const std::filesystem::directory_iterator end;
        std::vector<std::filesystem::path> files;
        for (; !error && next != end; next.increment(error)) {
            std::error_code type_error;
            if (next->path().extension() == L".txt" && next->is_regular_file(type_error)) {
                files.push_back(next->path());
            }
        }
        if (error && error != std::errc::no_such_file_or_directory) {
            spdlog::warn("NATURAL_HEAT cannot read directory: {}", error.message());
        }
        std::ranges::sort(files);
        constexpr std::array types{ RE::FormType::Region, RE::FormType::WorldSpace, RE::FormType::Climate,
            RE::FormType::Water, RE::FormType::Static, RE::FormType::Activator, RE::FormType::MovableStatic };
        const auto resolve = [&](Mapper::NaturalHeatForm kind, const std::string& plugin,
                                 std::uint32_t local) -> Mapper::NaturalHeatCatalog::Record {
            const bool regular = handler.LookupLoadedModByName(plugin) != nullptr;
            const bool light = !regular && handler.LookupLoadedLightModByName(plugin) != nullptr;
            if (!regular && !light) {
                return {};
            }
            auto* form = !light || local <= 0xFFF ? handler.LookupForm(local, plugin) : nullptr;
            if (!form || form->IsDeleted()) {
                return { 0, true };
            }
            const auto form_type = form->GetFormType();
            const bool valid_type = kind == Mapper::NaturalHeatForm::Fire ? IsFireBase(form_type) :
                form_type == types[static_cast<std::size_t>(kind)];
            if (!valid_type) {
                return { 0, true };
            }
            return { form->GetFormID(), true };
        };
        for (const auto& path : files) {
            std::ifstream file(path);
            const auto utf8 = path.filename().u8string();
            const std::string name(reinterpret_cast<const char*>(utf8.data()), utf8.size());
            if (!file) {
                spdlog::warn("NATURAL_HEAT {} cannot read file", name);
                continue;
            }
            const auto counts = catalog.Read(file, resolve);
            spdlog::info("NATURAL_HEAT {} resolved {}/{} rejected={}", name, counts.resolved, counts.total, counts.rejected);
        }
    }

    bool SampleLavaWater(RE::Actor* actor, const Mapper::NaturalHeatCatalog& catalog,
        float radius, std::optional<Mapper::LavaSource>& nearest)
    {
        radius = (std::min)(radius, 4095.0f);
        if (!catalog.HasLavaWater() || !(radius > 0.0f)) {
            return false;
        }
        auto* cell = actor->GetParentCell();
        auto* world = cell && cell->IsExteriorCell() ? cell->GetRuntimeData().worldSpace : nullptr;
        auto* tes = RE::TES::GetSingleton();
        const auto pos = actor->GetPosition();
        if (!world || !tes || !std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z)) {
            return false;
        }

        const auto lava_at = [&](const RE::NiPoint3& point) -> std::pair<RE::TESObjectCELL*, std::uint32_t> {
            auto* sampled = tes->GetCell(point);
            if (!sampled || !sampled->IsExteriorCell() || sampled->GetRuntimeData().worldSpace != world) {
                return {};
            }
            const auto* water = WaterType(*sampled, *world);
            return water && catalog.IsLavaWater(water->GetFormID())
                ? std::pair{ sampled, water->GetFormID() } : std::pair<RE::TESObjectCELL*, std::uint32_t>{};
        };

        // Radius is below a cell width. Probe each possible neighbour once
        // before sampling banks, leaving ordinary cells without lava samples.
        constexpr float cell_size = 4096.0f;
        const auto cell_index = [cell_size](float coordinate) { return std::floor(coordinate / cell_size); };
        const auto neighbour_offsets = [&](float coordinate) {
            const auto index = cell_index(coordinate);
            return std::array{
                cell_index(coordinate - radius) != index ? -radius : 0.0f,
                0.0f,
                cell_index(coordinate + radius) != index ? radius : 0.0f
            };
        };
        bool possible = false;
        const auto xs = neighbour_offsets(pos.x);
        const auto ys = neighbour_offsets(pos.y);
        for (std::size_t y = 0; y < ys.size() && !possible; ++y) {
            if (y != 1 && ys[y] == 0.0f) {
                continue;
            }
            for (std::size_t x = 0; x < xs.size() && !possible; ++x) {
                if (x == 1 || xs[x] != 0.0f) {
                    possible = lava_at({ pos.x + xs[x], pos.y + ys[y], pos.z }).first != nullptr;
                }
            }
        }
        if (!possible) {
            return false;
        }
        const auto sample = [&](RE::NiPoint3 point) {
            const auto [sampled, form] = lava_at(point);
            float land = 0.0f;
            float surface = 0.0f;
            if (sampled && tes->GetLandHeight(point, land) && std::isfinite(land) &&
                sampled->GetWaterHeight(point, surface) && std::isfinite(surface) && land < surface) {
                point.z = surface;
                const float distance = pos.GetDistance(point);
                Mapper::ConsiderLava(nearest, form, distance, radius);
                return distance <= radius;
            }
            return false;
        };
        const bool over_lava_water = sample(pos);
        constexpr float diagonal = 0.70710678f;
        constexpr float directions[][2] = { { 1, 0 }, { diagonal, diagonal }, { 0, 1 }, { -diagonal, diagonal },
            { -1, 0 }, { -diagonal, -diagonal }, { 0, -1 }, { diagonal, -diagonal } };
        for (const float part : { 0.10f, 0.25f, 0.50f, 0.75f, 1.0f }) {
            const float range = radius * part;
            if (nearest && nearest->distance_units <= range) {
                break;
            }
            for (const auto& dir : directions) {
                sample({ pos.x + dir[0] * range, pos.y + dir[1] * range, pos.z });
            }
        }
        return over_lava_water;
    }
}
