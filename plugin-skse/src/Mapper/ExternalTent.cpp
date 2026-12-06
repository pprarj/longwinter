#include "Mapper/ExternalTent.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <istream>
#include <sstream>
#include <string>
#include <unordered_set>

namespace Longwinter::Mapper
{
    namespace
    {
        float Cross(const GroundPoint& a, const GroundPoint& b, const GroundPoint& point)
        {
            return (b.x - a.x) * (point.y - a.y) - (b.y - a.y) * (point.x - a.x);
        }

        bool IsConvex(const std::vector<GroundPoint>& outline)
        {
            for (std::size_t i = 0; i < outline.size(); ++i) {
                const auto j = (i + 1) % outline.size();
                for (std::size_t k = 0; k < outline.size(); ++k) {
                    if (k != i && k != j && !(Cross(outline[i], outline[j], outline[k]) > 0.0f)) {
                        return false;
                    }
                }
            }
            return true;
        }
    }

    std::optional<std::vector<ExternalTent>> ReadExternalTents(std::istream& catalogue, bool plugin_loaded)
    {
        std::vector<ExternalTent> out;
        if (!plugin_loaded || !catalogue) {
            return out;
        }
        std::unordered_set<std::uint32_t> ids;
        for (std::string line; std::getline(catalogue, line);) {
            std::istringstream fields(line.substr(0, line.find('#')));
            fields.imbue(std::locale::classic());
            std::string id, size, material;
            if (!(fields >> id)) {
                continue;
            }
            ExternalTent tent;
            const auto parsed = std::from_chars(id.data(), id.data() + id.size(), tent.local_id, 16);
            if (parsed.ec != std::errc{} || parsed.ptr != id.data() + id.size() ||
                tent.local_id == 0 || tent.local_id > 0xFFFFFF || !ids.insert(tent.local_id).second ||
                !(fields >> size >> material >> tent.floor >> tent.ceiling) ||
                !std::isfinite(tent.floor) || !std::isfinite(tent.ceiling) ||
                tent.floor >= tent.ceiling || (size != "small" && size != "large") ||
                (material != "lined" && material != "waxed")) {
                return std::nullopt;
            }
            tent.shelter.grade = size == "small" ? ShelterGrade::Basica : ShelterGrade::Especial;
            tent.shelter.material = material == "lined" ? ShelterMaterial::Forrada : ShelterMaterial::Encerada;
            while (!(fields >> std::ws).eof()) {
                GroundPoint p;
                if (!(fields >> p.x >> p.y) || !std::isfinite(p.x) || !std::isfinite(p.y) ||
                    tent.outline.size() == 8) {
                    return std::nullopt;
                }
                tent.outline.push_back(p);
            }
            if (tent.outline.size() < 3 || !IsConvex(tent.outline)) {
                return std::nullopt;
            }
            out.push_back(std::move(tent));
        }
        return out;
    }

    bool InsideExternalTent(const ExternalTent& tent, const TentPoint& offset, const TentAxes& rotation, float scale)
    {
        if (!(std::isfinite(scale) && scale > 0.0f) || tent.outline.size() < 3) {
            return false;
        }
        // Inverse of the reference transform. A tilted tent keeps its own foot
        // and roof planes rather than sharing the world's horizontal band.
        const auto local = [&](std::size_t axis) {
            return (rotation[0][axis] * offset[0] + rotation[1][axis] * offset[1] + rotation[2][axis] * offset[2]) / scale;
        };
        const float height = local(2);
        if (!(height >= tent.floor && height <= tent.ceiling)) {
            return false;
        }
        const GroundPoint point{ local(0), local(1) };
        for (std::size_t i = 0; i < tent.outline.size(); ++i) {
            if (!(Cross(tent.outline[i], tent.outline[(i + 1) % tent.outline.size()], point) >= 0.0f)) {
                return false;
            }
        }
        return true;
    }

    bool PreferExternalTent(const Shelter& candidate, const Shelter& current)
    {
        return candidate.grade > current.grade ||
            (candidate.grade == current.grade && candidate.material == ShelterMaterial::Forrada &&
                current.material != ShelterMaterial::Forrada);
    }
}
