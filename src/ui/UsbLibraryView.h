#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "../services/UsbDriveScanner.h"
#include "../services/LanguageManager.h"
#include "DjButton.h"
#include "LucideIcons.h"
#include "LibraryComponent.h"
#include <vector>
#include <functional>

class UsbLibraryView : public juce::Component,
                       public juce::TableListBoxModel,
                       public juce::Timer,
                       public LanguageManager::Listener
{
public:
    UsbLibraryView(juce::AudioFormatManager& formatManager);
    ~UsbLibraryView() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void timerCallback() override;
    void languageChanged() override;
    void refreshLanguage();

    // TableListBoxModel overrides
    int getNumRows() override;
    void paintRowBackground(juce::Graphics& g, int rowNumber, int width, int height, bool rowIsSelected) override;
    void paintCell(juce::Graphics& g, int rowNumber, int columnId, int width, int height, bool rowIsSelected) override;
    juce::Component* refreshComponentForCell(int rowNumber, int columnId, bool isRowSelected, juce::Component* existingComponentToUpdate) override;
    void cellDoubleClicked(int rowNumber, int columnId, const juce::MouseEvent&) override;
    juce::var getDragSourceDescription(const juce::SparseSet<int>& currentlySelectedRows) override;

    // Callbacks
    std::function<void(int deckIndex, const juce::File& file)> onLoadTrack;

    void refreshDrives();
    void selectDrive(int index);
    const std::vector<TrackItem>& getAllTracks() const { return allUsbTracks; }
    void selectFolder(const juce::String& folderName);
    void openManualFolder();

    // P88: controladora en modo USB (perilla = navegar, push = foco carpeta/
    // tabla y confirmación, load d1/d2 = carga la fila seleccionada).
    void browseNavigate(int delta);
    void browsePush();
    void browseLoad(int deckIndex);

    void sortOrderChanged(int newSortColumnId, bool sortForwards) override;

private:
    void filterTracks(const juce::String& query);
    void updateSyncStatusLabel(int count, bool isScanning, const juce::String& currentFolder = {});
    void applySorting();
    void saveSidebarWidthSetting();
    void layoutSidebarButtons();

    // P90: árbol de carpetas USB (estilo Finder lista)
    struct UsbFolderNode
    {
        juce::String fullPath;   // string `folder` canónico (clave de filtro)
        juce::String label;      // último componente del path (sin el disco)
        int depth { 0 };
        bool hasChildren { false };
        bool expanded { false };
    };

    void rebuildFolderTree();
    void toggleFolderExpanded(const juce::String& fullPath);

    std::vector<UsbFolderNode> folderNodes;         // filas visibles (DFS)
    std::unordered_set<juce::String> expandedPaths; // persiste entre refreshes

    // P88: agarre del borde derecho del sidebar (mismo patrón que el árbol local)
    class EdgeGrip : public juce::Component
    {
    public:
        EdgeGrip()
        {
            setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
            setAccessible(false);
        }

        void paint(juce::Graphics& g) override
        {
            if (hover || isMouseButtonDown())
                g.fillAll(juce::Colour::fromRGB(37, 99, 235).withAlpha(0.35f));
        }

        void mouseEnter(const juce::MouseEvent&) override { hover = true; repaint(); }
        void mouseExit(const juce::MouseEvent&) override { hover = false; repaint(); }
        void mouseDown(const juce::MouseEvent& e) override { if (onMouseDown) onMouseDown(e); }
        void mouseDrag(const juce::MouseEvent& e) override { if (onMouseDrag) onMouseDrag(e); }
        void mouseUp(const juce::MouseEvent& e) override { if (onMouseUp) onMouseUp(e); }

        std::function<void(const juce::MouseEvent&)> onMouseDown, onMouseDrag, onMouseUp;

    private:
        bool hover { false };
    };

    EdgeGrip sidebarGrip;
    int usbSidebarWidth { 210 };
    int gripDragStartWidth { 0 };
    int gripDragStartX { 0 };

    // P88: foco de la controladora (lista de carpetas vs tabla de pistas)
    bool browsingFolders { false };
    int folderNavIndex { -1 };

    int currentSortColumnId { 0 };
    bool currentSortForwards { true };

    juce::AudioFormatManager& formatManager;
    std::unique_ptr<class AsyncFolderScanner> asyncScanner;

    std::vector<UsbDrive> drives;
    int selectedDriveIndex { -1 };
    juce::String selectedFolderName { "Todas las pistas" };
    std::vector<juce::String> availableFolders;
    std::set<juce::String> discoveredFolderSet;
    std::unordered_set<juce::String> knownUsbPaths;

    std::vector<TrackItem> allUsbTracks;
    std::vector<TrackItem> filteredUsbTracks;

    bool isSyncing { false };
    juce::String currentlyScannedDriveId;

    // Left Sidebar controls
    juce::Label sidebarTitle;
    DjButton refreshBtn;
    DjButton addFolderBtn;

    // Sidebar Folder / Drive buttons
    juce::Viewport sidebarViewport;
    juce::Component sidebarContent;
    std::vector<std::unique_ptr<DjButton>> driveButtons;
    std::unique_ptr<DjButton> allTracksButton; // "Todas las pistas" (fuera del árbol)
    std::vector<std::unique_ptr<DjButton>> folderButtons;       // 1:1 con folderNodes
    std::vector<std::unique_ptr<DjButton>> folderChevronButtons;

    // Center controls (when connected)
    juce::Label headerTitle;
    juce::TextEditor searchBox;
    juce::Label trackCountLabel;
    juce::TableListBox table;

    // Center Empty State controls (when no drive)
    DjButton manualExploreBtn;

    std::unique_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UsbLibraryView)
};
