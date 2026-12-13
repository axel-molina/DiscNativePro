#pragma once

// Analizador Armónico Profesional para DiscNativePro (C++20 / JUCE 8)
// Pipeline de vanguardia: Detección de afinación (detuning cents), Spectral Whitening,
// Dual-Band Chroma (Bajo vs Armonía), Perfiles Sha'ath/EDMA con ponderación de tónica en graves.
// Notación dual: Camelot + Musical (ej. "8A / Am") con codificación de color armónico.

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_graphics/juce_graphics.h>
#include <cmath>
#include <functional>
#include <vector>

struct KeyAnalysisResult
{
    juce::String camelot { "--" };      // ej. "8A", "11B"
    juce::String musicalKey { "--" };   // ej. "Am", "C"
    juce::String formattedKey { "--" }; // ej. "8A / Am", "11B / Bb"
    int rootPc { -1 };                  // pitch class 0..11 (0 = C), -1 = desconocido
    bool isMinor { true };
    float confidence { 0.0f };          // 0..1 (margen relativo de certeza)
    float tuningCents { 0.0f };         // Desviación en cents respecto a A=440Hz
};

// F2: tramo de pista con una tonalidad estable (modulaciones).
struct KeySectionResult
{
    double startSec { 0.0 };
    double endSec { 0.0 };
    KeyAnalysisResult key;
};

// F2: valida una lista de tramos de tonalidad venida de caché: cobertura
// completa [0, duracion], contigua, sin solapes y con clave utilizable.
inline bool validKeySections(const std::vector<KeySectionResult>& sections, double duration)
{
    if (sections.empty() || sections.size() > 2048 || !std::isfinite(duration) || duration <= 0.0)
        return false;
    double previousEnd = 0.0;
    for (const auto& section : sections)
    {
        if (!std::isfinite(section.startSec) || !std::isfinite(section.endSec)
            || std::abs(section.startSec - previousEnd) > 1e-4
            || section.endSec <= section.startSec || section.endSec > duration + 1e-4
            || section.key.camelot.isEmpty() || section.key.camelot == "--")
            return false;
        previousEnd = section.endSec;
    }
    return std::abs(previousEnd - duration) < 1e-4;
}

class KeyDetector
{
public:
    // Analiza un archivo de audio con el algoritmo armónico profesional
    static KeyAnalysisResult analyze(juce::AudioFormatReader* reader, double maxSeconds = 60.0);

    // F2: afinación global (cents respecto a A=440Hz) sobre el arranque de la pista.
    // Se estima una sola vez y se reutiliza para todas las ventanas de analyzeSections.
    static float estimateTuningCents(juce::AudioFormatReader* reader);

    // F2: chroma dual-band + perfiles Sha'ath sobre un rango explícito, con la
    // afinación ya resuelta. Devuelve rootPc < 0 si el rango no tiene armonía fiable.
    static KeyAnalysisResult analyzeWindow(juce::AudioFormatReader* reader, double startSec,
                                           double spanSec, float tuningCents);

    // F2: tonalidad por tramos a lo largo de toda la pista. Ventanas deslizantes
    // con histéresis: una modulación solo se acepta si la ventana siguiente la
    // repite. Vacío si el archivo no es legible.
    static std::vector<KeySectionResult> analyzeSections(juce::AudioFormatReader* reader,
                                                        double windowSec = 8.0, double hopSec = 4.0,
                                                        const std::function<bool()>& shouldCancel = {});

    // Invalida la caché de tramos cuando cambia el algoritmo.
    static constexpr int keySectionsVersion = 1;

    // Helpers de notación y conversión
    static juce::String camelotFor(int rootPc, bool minor);
    static juce::String musicalKeyFor(int rootPc, bool minor);
    static juce::String formatFullKey(int rootPc, bool minor);
    static juce::String formatKeyString(const juce::String& rawKey);

    // Rueda Camelot: Color oficial para visualización en Decks y Biblioteca
    static juce::Colour getCamelotColour(const juce::String& keyStr);

    // Compatibilidad armónica (Camelot Wheel: misma clave, +/-1 número, o cambio A<->B)
    static bool areKeysCompatible(const juce::String& keyA, const juce::String& keyB);
};
