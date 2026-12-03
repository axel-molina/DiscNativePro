#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../services/YouTubeService.h"
#include "../services/ThumbnailCache.h"
#include "DjButton.h"
#include "LucideIcons.h"
#include "../services/LanguageManager.h"
#include <vector>
#include <functional>

class YouTubeLibraryView : public juce::Component,
                           public juce::TableListBoxModel,
                           public LanguageManager::Listener
{
public:
    YouTubeLibraryView();
    ~YouTubeLibraryView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void languageChanged() override;
    void refreshLanguage();

    // TableListBoxModel overrides
    int getNumRows() override;
    void paintRowBackground(juce::Graphics& g, int rowNumber, int width, int height, bool rowIsSelected) override;
    void paintCell(juce::Graphics& g, int rowNumber, int columnId, int width, int height, bool rowIsSelected) override;
    juce::Component* refreshComponentForCell(int rowNumber, int columnId, bool isRowSelected, juce::Component* existingComponentToUpdate) override;
    void cellDoubleClicked(int rowNumber, int columnId, const juce::MouseEvent&) override;
    juce::var getDragSourceDescription(const juce::SparseSet<int>& currentlySelectedRows) override;

    void performSearch(const juce::String& query);
    void handlePasteUrl();
    void updateApiStatus();
    void updateModeButtons();

    // P78: flujo sin mouse por controladora.
    void focusSearchBox();      // pone el cursor en el buscador para tipear.
    void runSearchFromBox();    // ejecuta la búsqueda con el texto actual.
    void navigateResults(int delta); // mueve la selección de resultados (rueda).
    void loadSelectedToDeck(int deckIndex); // carga el resaltado en el deck.

    std::function<void(int deckIndex, const YouTubeSearchResult& video)> onLoadTrack;
    // P79: prefetch del audio al navegar resultados con la rueda (caché global por videoId).
    std::function<void(const YouTubeSearchResult&)> onPrefetchResult;
    std::function<void()> onOpenSettings;

private:
    juce::Label headerTitle;
    DjButton audioModeBtn { "Audio" };
    DjButton videoModeBtn { "Video" };
    juce::TextEditor searchBox;
    DjButton searchBtn;
    DjButton pasteUrlBtn;
    juce::Label apiStatusBadge;
    juce::Label statusLabel;

    juce::TableListBox table;
    std::vector<YouTubeSearchResult> searchResults;
    bool isSearching { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(YouTubeLibraryView)
};
