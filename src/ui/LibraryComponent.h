#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "DjButton.h"
#include "LucideIcons.h"
#include "FolderTreeComponent.h"
#include "AIMatchView.h"
#include "../audio/TrackSection.h"
#include "../services/LanguageManager.h"
#include <vector>
#include <functional>

class DjLookAndFeel;

struct TrackItem
{
    juce::String id;
    juce::String title;
    juce::String artist;
    juce::String album { "Club Sessions Vol. 1" };
    juce::String key { "8A" };
    double bpm { 124.0 };
    double duration { 0.0 };
    juce::File file;
    juce::String folder { "Todas las Pistas" };
    juce::String rootFolderPath;
    bool isDemo { false };
    // Valoración personal (0 = sin valorar; 1–5 estrellas).
    int rating { 0 };
    // Metadatos extra para la busqueda (year:, genre:, bitrate:).
    int year { 0 };
    juce::String genre;
    int bitrateKbps { 0 };
    // F8: firma de estructura de la caché F0 (p. ej. «I2-V8-B2-D8-O2») y
    // secciones reales para pintar el icono de estructura de la fila.
    juce::String structureSignature;
    std::vector<TrackSection> sections;
};

class LibraryComponent : public juce::Component,
                         public juce::TableListBoxModel,
                         public juce::TableHeaderComponent::Listener,
                         public juce::DragAndDropTarget,
                         public juce::Timer,
                         public LanguageManager::Listener
{
public:
    LibraryComponent(juce::AudioFormatManager& formatManager);
    ~LibraryComponent() override;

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
    void cellClicked(int rowNumber, int columnId, const juce::MouseEvent& e) override;
    juce::var getDragSourceDescription(const juce::SparseSet<int>& currentlySelectedRows) override;
    void sortOrderChanged(int newSortColumnId, bool isForwards) override;

    // TableHeaderComponent::Listener overrides (persistencia de anchos)
    void tableColumnsResized(juce::TableHeaderComponent* tableHeader) override;
    void tableColumnsChanged(juce::TableHeaderComponent* tableHeader) override;
    void tableSortOrderChanged(juce::TableHeaderComponent* tableHeader) override;
    void tableColumnDraggingChanged(juce::TableHeaderComponent* tableHeader, int columnIdNowBeingDragged) override;

    // MouseListener sobre el header (hover/doble clic en la divisoria)
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;

    // DragAndDropTarget overrides (Automix panel drop zone)
    bool isInterestedInDragSource(const SourceDetails& dragSourceDetails) override;
    void itemDragEnter(const SourceDetails& dragSourceDetails) override;
    void itemDragMove(const SourceDetails& dragSourceDetails) override;
    void itemDragExit(const SourceDetails& dragSourceDetails) override;
    void itemDropped(const SourceDetails& dragSourceDetails) override;

    // Keyboard handling (Cmd+A select all)
    bool keyPressed(const juce::KeyPress& key) override;

    // Methods
    void importFiles();
    void importFolder();
    void scanFolderRecursive(const juce::File& folder);
    void scanDownloadsFolder();
    TrackItem addTrack(const juce::File& file, const juce::String& folderTag = "Todas las Pistas", const juce::String& rootFolder = {}, bool isDemo = false);
    void filterTracks(const juce::String& query);
    void reanalyseFilteredTracks();
    void unsyncFolder(const juce::String& folderPath);

    // Automix queue management
    void addToAutomixQueue(const std::vector<TrackItem>& tracks);
    void clearAutomixQueue();
    void setAutomixQueue(const std::vector<TrackItem>& tracks);
    void setAutomixRunning(bool running);
    void setAutomixPlayingIndex(int index);
    void deleteTrackFromAutomixQueue(int index);
    void reorderAutomixQueue(int fromIndex, int toIndex);
    void handleAutomixDropTracks(const juce::String& description);
    const std::vector<TrackItem>& getAutomixQueue() const { return automixQueue; }
    void setQueueMessage(const juce::String& message);
    void setSmartBusy(bool busy);
    bool isSmartBusy() const { return smartBusy; }
    std::vector<TrackItem> allLocalTrackItems() const;
    void updateTrackBpm(const juce::File& file, double bpm);
    void updateTrackKey(const juce::File& file, const juce::String& key);
    // Fix duración (#22): el scanner de fondo también reporta la duración
    // medida, para corregir entradas de cache envenenadas con 0.
    void updateTrackBpmAndKey(const juce::File& file, double bpm, const juce::String& key, double duration = 0.0);
    // F8: el scanner de fondo publica la firma de estructura y sus secciones.
    void updateTrackStructure(const juce::File& file, const juce::String& signature,
                              const std::vector<TrackSection>& sections);

    // P17: playlists
    void refreshPlaylists();
    bool isPlaylistView() const { return currentSelectedFolder.startsWith("playlist:"); }
    juce::String currentPlaylistId() const { return currentSelectedFolder.substring((int) juce::String("playlist:").length()); }

    // MIDI / Hardware Browser Navigation
    void navigateBrowser(int delta);
    void handleBrowseClick();
    void loadSelectedTrack(int deckIndex);
    juce::File getSelectedTrackFile() const;
    bool isFocusOnFolders() const { return isBrowsingFolders; }

    enum class LibraryMode { Local, USB, YouTube, AIMatch, SoundCloud };
    void setLibraryMode(LibraryMode mode);
    LibraryMode getLibraryMode() const { return currentMode; }
    bool isYouTubeMode() const { return currentMode == LibraryMode::YouTube; }
    void refocusYouTubeSearch(); // P78: re-enfoca el buscador de YouTube tras cargar
    void updateActiveTrackContext(const CurrentTrackContext& ctx);

    std::function<void(int deckIndex, const juce::File& file)> onLoadTrack;
    // P45 (Notion #21): clic derecho → editar BPM/beat grid sin cargar bandeja.
    std::function<void(const juce::File& file)> onEditTrackGrid;
    std::function<void(int deckIndex, const struct YouTubeSearchResult& video)> onLoadYouTubeTrack;
    // P79: prefetch de audio de YouTube (caché global por videoId, alcanza con un deck).
    std::function<void(const struct YouTubeSearchResult&)> onPrefetchYouTubeTrack;
    std::function<void(const std::vector<TrackItem>&)> onStartAutomix;
    std::function<void()> onStopAutomix;
    std::function<void()> onSmartAutomix;
    std::function<void(const std::vector<TrackItem>&)> onAutomixQueueChanged;
    std::function<void(int targetTab)> onOpenSettings;

private:
    juce::AudioFormatManager& formatManager;

    class StarRatingComponent;

    LibraryMode currentMode { LibraryMode::Local };
    std::unique_ptr<class YouTubeLibraryView> youtubeView;
    std::unique_ptr<AIMatchView> aiMatchView;
    std::unique_ptr<class UsbLibraryView> usbView;
    std::unique_ptr<class SoundCloudLibraryView> soundcloudView;

    // 1. Far-Left Vertical Icon Rail
    DjButton railLocalBtn;    // Music (cyan)
    DjButton railUsbBtn;      // USB (emerald green / white)
    DjButton railAiBtn;       // AI Match ✨ (purple)
    DjButton railYtBtn;       // YouTube / TV (red/slate)
    DjButton railScBtn;       // SoundCloud (orange)

    // 2. "Mis Archivos" Hierarchical Folder Tree
    FolderTreeComponent folderTree;
    juce::String currentSelectedFolder { "Todas las Pistas" };

    // P83: agarre para redimensionar el borde derecho del árbol de carpetas
    class TreeEdgeGrip : public juce::Component
    {
    public:
        TreeEdgeGrip()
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

    TreeEdgeGrip treeEdgeGrip;
    int folderTreeWidth { 216 };
    int treeDragStartWidth { 0 };
    int treeDragStartX { 0 };
    void saveTreeWidthSetting();

    // 3. Center Table Area
    juce::Label tableHeaderTitle;
    juce::TextEditor searchBox;
    DjButton addBtn;
    DjButton columnsBtn;

    // Declarado antes de `table` para que viva más que el header que lo usa.
    std::unique_ptr<DjLookAndFeel> headerLookAndFeel;
    juce::TableListBox table;

    void saveColumnLayout();
    void restoreColumnLayout();
    int boundaryColumnFromX(int x) const;

    // Selector de columnas (Fase 10): menú propio + invariante «al menos una visible».
    void showColumnChooser();
    void applyColumnVisibility(int columnId, bool shouldBeVisible);
    int countVisibleColumns() const;
    void enforceAtLeastOneVisibleColumn();
    void saveColumnLayoutSoon();

    // Timer propio: el Timer de LibraryComponent ya se usa para el polling de stems.
    class LayoutSaveTimer : public juce::Timer
    {
    public:
        explicit LayoutSaveTimer(LibraryComponent& ownerIn) : owner(ownerIn) {}
        void timerCallback() override { owner.saveColumnLayout(); }

    private:
        LibraryComponent& owner;
    };

    LayoutSaveTimer layoutSaveTimer { *this };
    bool suppressLayoutSave { false };
    bool enforcingColumnVisibility { false };
    int lastVisibleColumnId { 3 };
    int hoveredBoundaryColumn { -1 };
    double lastBoundaryClickMs { 0.0 };
    juce::Point<int> lastBoundaryClickPos;

    // 4. Right Automix Panel
    DjButton automixHeader;
    DjButton startAutomixBtn;
    DjButton smartAutomixBtn;
    DjButton clearQueueBtn;
    juce::Label queueTitle;

    std::vector<TrackItem> allTracks;
    std::vector<TrackItem> filteredTracks;
    void applySorting();
    int currentSortColumnId { 0 };
    bool currentSortForwards { true };

    // P17: playlists (drag reorder dentro de la vista de playlist)
    int playlistDropRow { -1 };
    void showTrackContextMenu(int rowNumber);
    void showPlaylistNameDialog(const juce::String& title, const juce::String& initialName,
                                const std::function<void(const juce::String&)>& onAccepted);

    // Automix state
    std::vector<TrackItem> automixQueue;
    juce::Rectangle<float> automixDropArea;
    bool automixDropHover { false };
    bool automixRunning { false };
    bool smartBusy { false };
    int automixPlayingIndex { -1 };

    // P91: el panel Automix se muestra en Local y USB.
    bool automixPanelVisible() const
    { return currentMode == LibraryMode::Local || currentMode == LibraryMode::USB; }
    void layoutAutomixPanel(juce::Rectangle<int> panelArea);

    // P92: grip + pestaña en el borde izquierdo del panel Automix
    // (ocultar/mostrar y ancho arrastrable persistente).
    TreeEdgeGrip automixEdgeGrip;
    DjButton automixToggleBtn;
    int automixPanelWidth { 250 };
    bool automixPanelHidden { false };
    int automixDragStartWidth { 0 };
    int automixDragStartX { 0 };
    void updateAutomixPanelWidgets();
    void toggleAutomixPanel();
    void saveAutomixPanelSetting();
    void placeAutomixEdge(const juce::Rectangle<int>& contentArea);

    class AutomixQueueView;
    std::unique_ptr<AutomixQueueView> automixQueueView;

    class DownloadsEmptyOverlay;
    std::unique_ptr<DownloadsEmptyOverlay> downloadsEmptyOverlay;
    void updateDownloadsEmptyState();

    class BackgroundBpmScanner;
    std::unique_ptr<BackgroundBpmScanner> bpmScanner;

    std::unique_ptr<class AsyncFolderScanner> folderScanner;
    std::unordered_set<juce::String> knownTrackPaths;
    bool isFolderSyncing { false };
    bool tableNeedsRepaint { false };
    bool stemsRepaintLatch { false };
    void updateSyncStatus(int count, bool isScanning, const juce::String& currentFolder = {});

    // Carpetas importadas por el usuario: se guardan en settings.json y se
    // vuelven a escanear al arrancar (las fichas ya estan en la cache).
    juce::StringArray restoreFolders;
    void startNextRestoreFolder();

    // Hardware browsing state
    bool isBrowsingFolders { false };

    std::unique_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LibraryComponent)
};
