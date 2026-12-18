#pragma once

#include <juce_core/juce_core.h>

// Busqueda avanzada de la biblioteca, inspirada en el SearchQueryParser de
// Mixxx (GPL-2.0-or-later, src/library/searchqueryparser.cpp):
//   - palabras sueltas: coincidencia parcial en titulo/artista/album
//   - campo:valor para filtrar (title/t, artist/a, album/al, key/k,
//     bpm/b, duration/du, rating/r, folder/dir, path, type/ext, structure)
//   - year/y, genre/g y bitrate/br (kbps) tambien se pueden filtrar
//   - key/k admite notacion musical o Camelot; con ~key: busca claves compatibles
//     (misma, relativa mayor/menor y vecinas +-1 en la rueda)
//   - texto entre comillas ("artist:\"Daft Punk\"")
//   - "=" delante para coincidencia exacta
//   - varios terminos = AND; "|" o " OR " separan grupos alternativos (OR)
//   - prefijo "-" niega el termino
//   - bpm: rangos (120-130), comparadores (>=120, <130), "120+" / "130-"
//     y "~" para tolerancia (+-2%)
namespace LibrarySearch
{
    struct TrackFields
    {
        juce::String title;
        juce::String artist;
        juce::String album;
        juce::String key;
        juce::String folder;
        juce::String filePath;
        juce::String structure;
        double bpm { 0.0 };
        double duration { 0.0 };
        int rating { 0 };
        int year { 0 };
        juce::String genre;
        int bitrateKbps { 0 };
    };

    bool matches (const TrackFields& fields, const juce::String& query);
}