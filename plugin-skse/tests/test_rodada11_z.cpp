#include "TestFramework.h"

#include "Mapper/CampPlan.h"

#include <array>
#include <cmath>
#include <cstdio>

namespace
{
    namespace M = Longwinter::Mapper;
    using Point = std::array<float, 3>;

    Point Cross(const Point& a, const Point& b)
    {
        return { a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0] };
    }

    float Dot(const Point& a, const Point& b)
    {
        return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
    }

    Point Unit(Point p)
    {
        const float length = std::sqrt(Dot(p, p));
        return { p[0] / length, p[1] / length, p[2] / length };
    }

    Point Relative(const M::LaidPiece& pose, const Point& ref)
    {
        return { pose.x - ref[0], pose.y - ref[1], *pose.support_z - ref[2] };
    }
}

LW_TEST(Rodada11Z_FourBedsAndMarkersShareTheRealShellFloorFrame)
{
    constexpr float yaw = 5.041f + 3.14159265f;
    const float s = std::sin(yaw), c = std::cos(yaw);
    const float grade = std::tan(11.33f / 57.2957795f);
    const Point origin{ 66710.6f, 98664.6f, -12041.9f };
    const auto spots = M::BedSpotsOf(M::ShelterGrade::Especial, M::TentModel::Conjurado);
    for (const auto& gradient : std::array<std::array<float, 2>, 5>{
             { {0.0f, 0.0f}, {0.0f, grade}, {0.0f, -grade}, {grade, 0.0f}, {0.6f*grade, 0.8f*grade} } }) {
        const auto [dx, dy] = gradient;
        const Point up = Unit({ -dx, -dy, 1.0f });
        const Point forward = Unit({ s, c, dx*s + dy*c });
        const Point across = Cross(forward, up);
        const auto beds = M::SpectralBedsOnFloor({ origin, across, forward, up, 1.5f });
        for (std::size_t i = 0; i < beds.size(); ++i) {
            const auto& bed = beds[i];
            LW_CHECK_EQ(bed.index, static_cast<int>(i));
            LW_CHECK_NEAR(Dot(Relative(bed, origin), across), -spots[i].x, 0.02f);
            LW_CHECK_NEAR(Dot(Relative(bed, origin), forward), 234.0f - spots[i].y, 0.02f);
            LW_CHECK_NEAR(Dot(Relative(bed, origin), up) - 0.35f*1.5f - 0.70f, 0.25f, 0.008f); // float ULP at the logged world X/Y
            const auto marker = M::BedMarkerPose(bed, M::BedArt::Spectral);
            const auto delta = Relative(marker, { bed.x, bed.y, *bed.support_z });
            LW_CHECK_NEAR(Dot(delta, up), 11.5f, 0.002f);
            LW_CHECK_NEAR(std::sqrt(Dot(delta, delta) - Dot(delta, up)*Dot(delta, up)), 34.0f, 0.02f);
            LW_CHECK_NEAR(marker.angle_z, bed.angle_z, 0.0001f);
            LW_CHECK_NEAR(marker.tilt.x, bed.tilt.x, 0.0001f);
            LW_CHECK_NEAR(marker.tilt.y, bed.tilt.y, 0.0001f);
        }
    }
    std::printf("Z four art/marker pairs, floor normal clearance=0.25u, marker up=11.5u forward=34u\n");
}

LW_TEST(Rodada11Z_PhysicalBedDoesNotAdoptTheSpectralMarkerTransform)
{
    M::LaidPiece bed;
    bed.x = 5.0f;
    bed.y = 10.0f;
    bed.support_z = 20.0f;
    bed.tilt = { 0.17f, -0.13f };
    const auto physical = M::BedMarkerPose(bed, M::BedArt::Normal);
    LW_CHECK_EQ(physical.x, bed.x);
    LW_CHECK_NEAR(physical.y, bed.y + 55.0f*std::cos(bed.tilt.x), 0.001f);
    LW_CHECK_NEAR(*physical.support_z, *bed.support_z - 55.0f*std::sin(bed.tilt.x) + 16.5f, 0.001f);
}
