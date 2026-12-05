#pragma once

#include <juce_core/juce_core.h>

// Localización e instalación del binario ffmpeg (para el transporte RTMP).
// Mismo patrón que el localizador de yt-dlp en YouTubeAudioDownloader.
namespace FfmpegLocator
{
// Búsqueda sin iniciar procesos; prioriza resultados ya validados.
juce::File locateFfmpeg();

// Ejecutan procesos/red: llamar solo desde un hilo de trabajo.
juce::Result checkInstallation(juce::File& executable, bool spanishErrors);
juce::Result ensureInstalled(bool spanishErrors);

// Ruta destino de la instalacion (para mensajes de la UI)
juce::File getInstallTargetFile();
}
