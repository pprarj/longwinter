#include "TestFramework.h"

#include "Mapper/CampPlan.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace
{
    namespace M = Longwinter::Mapper;
    using Point = std::array<float, 3>;

    Point Unit(Point p)
    {
        const float length = std::hypot(p[0], p[1], p[2]);
        for (auto& component : p) {
            component /= length;
        }
        return p;
    }

    Point Cross(const Point& a, const Point& b)
    {
        return { a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0] };
    }

    struct Replay
    {
        const char* label;
        float x, y, yaw, shell_slope, ground_slope, ground_height;
        float across, along;
    };

    std::array<M::LaidPiece, 4> Check(const Replay& r)
    {
        constexpr float to_rad = 0.01745329252f;
        const float s = std::sin(r.yaw), c = std::cos(r.yaw);
        const auto gradient = [&](float slope) {
            return std::array{ slope * (r.across*c + r.along*s), slope * (-r.across*s + r.along*c) };
        };
        const auto [gx, gy] = gradient(std::tan(r.shell_slope * to_rad));
        const Point up = Unit({ -gx, -gy, 1.0f });
        const Point forward = Unit({ s, c, gx*s + gy*c });
        const Point across = Cross(forward, up);
        const Point center{ r.x, r.y, -12005.6f };
        const Point pivot{ center[0] - forward[0]*234.0f, center[1] - forward[1]*234.0f, center[2] - forward[2]*234.0f };
        const auto nominal = M::SpectralBedsOnFloor({ pivot, across, forward, up, 1.5f });
        const auto [tx, ty] = gradient(std::tan(r.ground_slope * to_rad));
        const M::FloorPlane terrain{ center[0], center[1], center[2] + r.ground_height, tx, ty };
        const float floor_z = 0.35f * 1.5f / up[2];
        std::printf("Z2FRAME %s %.5f %.5f %.5f %.8f %.8f %.8f %.8f %.8f %.8f %.8f %.8f %.8f %.6f %.8f %.8f\n",
            r.label, pivot[0], pivot[1], pivot[2], across[0], across[1], across[2], forward[0], forward[1], forward[2],
            up[0], up[1], up[2], r.ground_height, tx, ty);
        for (const auto& bed : nominal) {
            std::array<M::SpectralBearing, 9> samples;
            const auto points = M::SpectralBedBearingPoints(bed);
            float old_min = 1.0e9f;
            for (std::size_t i = 0; i < points.size(); ++i) {
                const auto& point = points[i];
                const float reference = bed.floor->At(point.x, point.y);
                const float bearing = std::max(reference + floor_z, terrain.At(point.x, point.y));
                samples[i] = { point.x, point.y, bearing };
                old_min = std::min(old_min, (reference + *bed.support_z - bed.floor->At(bed.x, bed.y) - bearing) * up[2] - 0.70f);
            }
            const auto fitted = M::FitSpectralBedToSupport(bed, samples);
            LW_CHECK(fitted.has_value());
            if (!fitted) {
                continue;
            }
            const auto& art = fitted->art;
            LW_CHECK_NEAR(fitted->min_clearance, 0.75f, 0.004f);
            LW_CHECK(fitted->max_clearance <= 14.0f);
            LW_CHECK_EQ(art.x, bed.x);
            LW_CHECK_EQ(art.y, bed.y);
            LW_CHECK(art.floor->SlopeDegrees() <= 12.01f);
            if (r.ground_height > 0.0f) {
                LW_CHECK(old_min < -2.0f);
                LW_CHECK(*art.support_z - *bed.support_z > 2.0f);
            } else {
                LW_CHECK_NEAR(*art.support_z - *bed.support_z, 0.5f / up[2], 0.008f);
            }
            std::printf("Z2BED %s %d %.5f %.5f %.5f %.7f %.7f %.7f %.5f %.7f %.7f %.7f %.3f %.3f %.3f\n",
                r.label, bed.index, bed.x, bed.y, *bed.support_z, bed.tilt.x, bed.tilt.y, bed.angle_z,
                *art.support_z, art.tilt.x, art.tilt.y, art.angle_z, old_min, fitted->min_clearance, fitted->max_clearance);
            const auto marker = M::BedMarkerPose(art, M::BedArt::Spectral);
            LW_CHECK_NEAR(std::hypot(marker.x - art.x, marker.y - art.y, *marker.support_z - *art.support_z),
                std::hypot(34.0f, 11.5f), 0.012f);
        }
        return nominal;
    }
}

LW_TEST(Rodada11Z2_SeatsAllFourBedsOnTheMeasuredWalkingSurface)
{
    // 4.10° uses the reported anchor/orientation and a plane suggested by
    // three foot samples. Its slope direction and datum are a reconstruction.
    const float pi = 3.14159265f;
    Check({ "flat", 66213.2f, 98558.7f, 5.397f + pi, 0.0f, 0.0f, -10.0f, 0.0f, 1.0f });
    Check({ "rise", 66213.2f, 98558.7f, 5.397f + pi, 8.0f, 7.0f, -15.0f, 0.0f, 1.0f });
    Check({ "fall", 66213.2f, 98558.7f, 5.397f + pi, 8.0f, 7.0f, -15.0f, 0.0f, -1.0f });
    Check({ "boot410", 66213.2f, 98558.7f, 5.397f + pi, 4.10f, 2.8412f, 16.0558f, -0.98033f, -0.19738f });
    Check({ "boot1133", 66710.6f, 98664.6f, 5.041f + pi, 11.33f, 10.50f, 8.0f, 0.6f, 0.8f });
}

LW_TEST(Rodada11Z2_DoesNotRaiseAnUnstableBedOverALedge)
{
    const M::SpectralFloorFrame frame{ { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, 1.5f };
    const auto bed = M::SpectralBedsOnFloor(frame)[0];
    const auto points = M::SpectralBedBearingPoints(bed);
    std::array<M::SpectralBearing, 9> support;
    for (std::size_t i = 0; i < points.size(); ++i) {
        support[i] = { points[i].x, points[i].y, 0.525f };
    }
    support.back().z += 35.0f;
    LW_CHECK(!M::FitSpectralBedToSupport(bed, support));
    for (auto& p : support) {
        p.z = 37.0f;
    }
    LW_CHECK(!M::FitSpectralBedToSupport(bed, support));
}
