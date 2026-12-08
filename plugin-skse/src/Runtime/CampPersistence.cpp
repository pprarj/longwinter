#include "Runtime/CampPersistence.h"

#include <unordered_map>

namespace Longwinter::Runtime::CampPersistence
{
    namespace
    {
        constexpr std::uint32_t kUniqueID = 0x4C574E54; // LWNT
        constexpr std::uint32_t kBedRecord = 0x4C574244; // LWBD
        constexpr std::uint32_t kKitRecord = 0x4C574B54; // LWKT
        constexpr std::uint32_t kBedRestRecord = 0x4C57505A; // LWPZ
        constexpr std::uint32_t kVersion = 1;
        static_assert(sizeof(BedLink) == 16 && sizeof(KitOrigin) == 12);

        std::unordered_map<std::uint32_t, BedLink> g_beds;
        std::unordered_map<std::uint32_t, KitOrigin> g_kits;
        std::uint32_t g_bed_rest_marker = 0;

        void Revert(SKSE::SerializationInterface*)
        {
            g_beds.clear();
            g_kits.clear();
            g_bed_rest_marker = 0;
        }

        void Save(SKSE::SerializationInterface* io)
        {
            for (const auto& [id, link] : g_beds) {
                if (!io->WriteRecord(kBedRecord, kVersion, link)) {
                    spdlog::error("CAMP persistence bed record write failed art={:08X}", id);
                }
            }
            if (g_bed_rest_marker && !io->WriteRecord(kBedRestRecord, kVersion, g_bed_rest_marker)) {
                spdlog::error("CAMP bed rest record write failed");
            }
            for (const auto& [id, origin] : g_kits) {
                if (!io->WriteRecord(kKitRecord, kVersion, origin)) {
                    spdlog::error("CAMP persistence kit record write failed placed={:08X}", id);
                }
            }
        }

        void Load(SKSE::SerializationInterface* io)
        {
            Revert(io);
            std::uint32_t type, version, length;
            while (io->GetNextRecordInfo(type, version, length)) {
                if (version != kVersion) {
                    continue;
                }
                if (type == kBedRecord && length == sizeof(BedLink)) {
                    BedLink row{};
                    if (io->ReadRecordData(row) == sizeof(row) && io->ResolveFormID(row.art, row.art) &&
                        io->ResolveFormID(row.marker, row.marker) && io->ResolveFormID(row.tent, row.tent)) {
                        Remember(row);
                    }
                } else if (type == kBedRestRecord && length == sizeof(g_bed_rest_marker)) {
                    std::uint32_t marker = 0;
                    if (io->ReadRecordData(marker) == sizeof(marker) && io->ResolveFormID(marker, marker)) {
                        g_bed_rest_marker = marker;
                    }
                } else if (type == kKitRecord && length == sizeof(KitOrigin)) {
                    KitOrigin row{};
                    if (io->ReadRecordData(row) == sizeof(row) && io->ResolveFormID(row.placed, row.placed)) {
                        if (!row.holder || !io->ResolveFormID(row.holder, row.holder)) {
                            row.holder = 0;
                        }
                        Remember(row);
                    }
                }
            }
            spdlog::info("CAMP persistence load bed_links={} kit_origins={}", g_beds.size(), g_kits.size());
        }
    }

    void Install()
    {
        const auto* io = SKSE::GetSerializationInterface();
        if (!io) {
            spdlog::warn("CAMP persistence unavailable: no SKSE serialization");
            return;
        }
        io->SetUniqueID(kUniqueID);
        io->SetRevertCallback(Revert);
        io->SetSaveCallback(Save);
        io->SetLoadCallback(Load);
    }

    void Remember(BedLink link)
    {
        if (link.art && link.marker && link.tent) {
            g_beds.insert_or_assign(link.art, link);
        }
    }

    void Remember(KitOrigin origin)
    {
        if (origin.placed && origin.kit_local) {
            g_kits.insert_or_assign(origin.placed, origin);
        }
    }

    std::optional<BedLink> FindBed(std::uint32_t art)
    {
        const auto it = g_beds.find(art);
        return it != g_beds.end() ? std::optional{ it->second } : std::nullopt;
    }

    std::optional<BedLink> FindMarker(std::uint32_t marker)
    {
        for (const auto& [id, link] : g_beds) {
            if (link.marker == marker) {
                return link;
            }
        }
        return std::nullopt;
    }

    std::optional<KitOrigin> TakeKit(std::uint32_t placed)
    {
        auto node = g_kits.extract(placed);
        return node.empty() ? std::nullopt : std::optional{ node.mapped() };
    }

    void SetBedRestMarker(std::uint32_t marker) { g_bed_rest_marker = marker; }
    std::uint32_t BedRestMarker() { return g_bed_rest_marker; }

    void Forget(std::uint32_t placed)
    {
        g_kits.erase(placed);
        std::erase_if(g_beds, [placed](const auto& pair) {
            const auto& row = pair.second;
            return row.art == placed || row.marker == placed || row.tent == placed;
        });
    }
}
