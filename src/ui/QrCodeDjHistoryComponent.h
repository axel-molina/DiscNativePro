#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../services/QrCodeDjService.h"

// Panel «Últimos pedidos» de la pestaña QRCodeDj en Ajustes: lista de los
// pedidos de la sesión con estado, progreso y error. No es interactivo;
// SettingsModalComponent lo refresca con su timer mientras la pestaña está
// visible.

class QrCodeDjHistoryComponent final : public juce::Component
{
public:
    QrCodeDjHistoryComponent();

    void refresh();
    void paint(juce::Graphics& g) override;

private:
    std::vector<QrCodeDjService::HistoryEntry> entries; // más reciente primero
};
