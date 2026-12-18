#include "BeatUtils.h"

#include <cmath>

namespace
{
    std::optional<double> snapTo (double minBpm, double centerBpm, double maxBpm, double fraction)
    {
        const double snap = std::round (centerBpm * fraction) / fraction;
        if (snap > minBpm && snap < maxBpm)
            return snap;
        return std::nullopt;
    }
}

std::optional<double> BeatUtils::trySnap (double minBpm, double centerBpm, double maxBpm, double fraction)
{
    if (fraction <= 0.0 || centerBpm <= 0.0)
        return std::nullopt;
    return snapTo (minBpm, centerBpm, maxBpm, fraction);
}

double BeatUtils::roundBpmWithinRange (double minBpm, double centerBpm, double maxBpm)
{
    if (! (minBpm > 0.0) || ! (centerBpm > 0.0) || ! (maxBpm > 0.0) || minBpm >= maxBpm)
        return centerBpm;

    // 1. BPM entero
    if (auto s = snapTo (minBpm, centerBpm, maxBpm, 1.0)) return *s;

    // 2. Medios BPM solo si el doble no es absurdo (por debajo de 85).
    if (centerBpm < 85.0)
        if (auto s = snapTo (minBpm, centerBpm, maxBpm, 2.0)) return *s;

    // 3. 2/3 por encima de 127 (cubre 3/2 y 3/4).
    if (centerBpm > 127.0)
        if (auto s = snapTo (minBpm, centerBpm, maxBpm, 2.0 / 3.0)) return *s;

    // 4. Tercios de BPM (3/2, 3/4 y amigos).
    if (auto s = snapTo (minBpm, centerBpm, maxBpm, 3.0)) return *s;

    // 5. Doceavos de BPM (resto de multiplicadores tipicos).
    if (auto s = snapTo (minBpm, centerBpm, maxBpm, 12.0)) return *s;

    return centerBpm;
}