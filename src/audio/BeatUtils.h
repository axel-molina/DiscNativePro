#pragma once

#include <optional>

// Adaptado de Mixxx (licencia GPL-2.0-or-later):
//   src/track/beatutils.cpp  (BeatUtils::trySnap / roundBpmWithinRange)
// Se conserva la idea original: si el BPM detectado cae a menos de la
// incertidumbre de un valor "redondo" (entero, 1/2, 2/3, 1/3, 1/12), se usa
// el redondo. Las demas utilidades de BeatUtils (regiones constantes,
// ajuste de fase sobre una lista de beats) no se portaron porque nuestro
// detector no produce una lista de beats.
namespace BeatUtils
{
    // Devuelve el valor redondeado a 1/fraction si queda estrictamente dentro
    // de (minBpm, maxBpm); nullptr si no.
    std::optional<double> trySnap (double minBpm, double centerBpm, double maxBpm, double fraction);

    // Redondea centerBpm al valor "tipico" mas cercano que caiga dentro del
    // rango; si ninguno cae, devuelve centerBpm sin tocar.
    double roundBpmWithinRange (double minBpm, double centerBpm, double maxBpm);
}