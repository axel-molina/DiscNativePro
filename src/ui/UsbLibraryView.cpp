#include "UsbLibraryView.h"
#include "../services/AsyncFolderScanner.h"
#include "../audio/AudioEngine.h"
#include <algorithm>
#include <map>
#include <set>
#include "UiPalette.h"

namespace
{
    constexpr const char* usbSidebarWidthProperty = "library.usbSidebarWidth";

    // P90: la ruta relativa de una carpeta sin el prefijo "NombreDelDisco / "
    // que agrega AsyncFolderScanner (el disco ya se muestra en su botón).
    juce::String stripDrivePrefixUsb(const juce::String& folder, const juce::String& drivePrefix)
    {
        if (drivePrefix.isNotEmpty())
        {
            const juce::String prefix = drivePrefix + " / ";
            if (folder.startsWith(prefix))
                return folder.substring(prefix.length());
            if (folder == drivePrefix)
                return {};
        }
        return folder;
    }

    // P90: componentes del path relativo de una carpeta.
    juce::StringArray splitFolderPathUsb(const juce::String& folder, const juce::String& drivePrefix)
    {
        juce::StringArray parts;
        parts.addTokens(stripDrivePrefixUsb(folder, drivePrefix), "/", "\"");
        parts.removeEmptyStrings();
        for (auto& p : parts)
            p = p.trim();
        return parts;
    }

    // Carpetas abiertas a mano y ultima unidad/carpeta de la vista USB: antes
    // se perdian al cerrar la app y habia que volver a abrir la carpeta.
    constexpr const char* usbCustomFoldersProperty = "library.usbCustomFolders";
    constexpr const char* usbLastDriveProperty     = "library.usbLastDrive";
    constexpr const char* usbLastFolderProperty    = "library.usbLastFolder";

    juce::var readSettingsObject()
    {
        const auto file = AudioEngine::getSettingsFile();
        if (file.existsAsFile())
        {
            const auto json = juce::JSON::parse (file);
            if (json.isObject())
                return json;
        }
        return juce::var (new juce::DynamicObject());
    }

    void writeSettingsObject (const juce::var& json)
    {
        AudioEngine::getSettingsFile().replaceWithText (juce::JSON::toString (json));
    }

    juce::StringArray readUsbStringArraySetting (const char* prop)
    {
        juce::StringArray out;
        const auto json = readSettingsObject();
        const auto v = json.getProperty (prop, {});
        if (const auto* arr = v.getArray())
            for (const auto& item : *arr)
            {
                const auto s = item.toString();
                if (s.isNotEmpty() && ! out.contains (s))
                    out.add (s);
            }
        return out;
    }

    void saveUsbStringArraySetting (const char* prop, const juce::StringArray& values)
    {
        auto json = readSettingsObject();
        juce::Array<juce::var> arr;
        for (const auto& s : values)
            arr.add (s);
        if (auto* obj = json.getDynamicObject())
            obj->setProperty (prop, arr);
        writeSettingsObject (json);
    }

    juce::String readUsbStringSetting (const char* prop)
    {
        return readSettingsObject().getProperty (prop, {}).toString();
    }

    void saveUsbStringSetting (const char* prop, const juce::String& value)
    {
        auto json = readSettingsObject();
        if (auto* obj = json.getDynamicObject())
            obj->setProperty (prop, value);
        writeSettingsObject (json);
    }
    // P88: ancho del sidebar USB persistido (mismo patrón que el árbol local P83).
    int readUsbSidebarWidthSetting()
    {
        auto file = AudioEngine::getSettingsFile();
        if (!file.existsAsFile())
            return 210;

        auto json = juce::JSON::parse(file);
        if (!json.isObject() || !json.hasProperty(usbSidebarWidthProperty))
            return 210;

        return juce::jlimit(140, 420, (int) (double) json[usbSidebarWidthProperty]);
    }

    void writeUsbSidebarWidthSetting(int width)
    {
        auto file = AudioEngine::getSettingsFile();
        juce::var json;
        if (file.existsAsFile())
            json = juce::JSON::parse(file);
        if (!json.isObject())
            json = juce::var(new juce::DynamicObject());

        if (auto* obj = json.getDynamicObject())
            obj->setProperty(usbSidebarWidthProperty, (double) width);

        file.replaceWithText(juce::JSON::toString(json));
    }

    class UsbLoadButtonsComponent : public juce::Component
    {
    public:
        UsbLoadButtonsComponent(std::function<void(int)> cb)
        {
            btnDeck1.setText("1");
            btnDeck1.setFontSize(10.5f);
            btnDeck1.setCornerRadius(3.0f);
            btnDeck1.setCustomColours(UiPalette::accent.withAlpha(0.25f),
                                     UiPalette::accentBright,
                                     UiPalette::accentBright,
                                     UiPalette::accent.withAlpha(0.45f));
            btnDeck1.onClick = [this]() { if (onDeckLoad) onDeckLoad(0); };
            addAndMakeVisible(btnDeck1);

            btnDeck2.setText("2");
            btnDeck2.setFontSize(10.5f);
            btnDeck2.setCornerRadius(3.0f);
            btnDeck2.setCustomColours(UiPalette::deckTwoLoadFill,
                                      UiPalette::deckTwoLoadText,
                                      UiPalette::deckTwoLoadText,
                                      UiPalette::deckTwoLoadBorder);
            btnDeck2.onClick = [this]() { if (onDeckLoad) onDeckLoad(1); };
            addAndMakeVisible(btnDeck2);

            setCallbacks(std::move(cb));
        }

        // P88: las celdas de TableListBox se reciclan al hacer scroll/ordenar;
        // el callback se reasigna en cada refresh con la fila ACTUAL.
        void setCallbacks(std::function<void(int)> cb) { onDeckLoad = std::move(cb); }

        void resized() override
        {
            auto area = getLocalBounds().reduced(2, 4);
            int btnW = 32;
            btnDeck1.setBounds(area.removeFromLeft(btnW));
            area.removeFromLeft(4);
            btnDeck2.setBounds(area.removeFromLeft(btnW));
        }

    private:
        DjButton btnDeck1;
        DjButton btnDeck2;
        std::function<void(int)> onDeckLoad;
    };

    juce::String formatDuration(double seconds)
    {
        if (seconds <= 0.0) return "--:--";
        int totalSec = static_cast<int>(seconds);
        int mins = totalSec / 60;
        int secs = totalSec % 60;
        return juce::String::formatted("%02d:%02d", mins, secs);
    }
}

UsbLibraryView::UsbLibraryView(juce::AudioFormatManager& fm)
    : formatManager(fm)
{
    // 1. Sidebar Header
    sidebarTitle.setText(LanguageManager::trUtf8("Biblioteca USB", "USB Library"), juce::dontSendNotification);
    sidebarTitle.setFont(juce::FontOptions(13.5f, juce::Font::bold));
    sidebarTitle.setColour(juce::Label::textColourId, juce::Colour::fromRGB(220, 225, 238));
    addAndMakeVisible(sidebarTitle);

    refreshBtn.setIcon(LucideIcons::IconType::Repeat, 13.0f);
    refreshBtn.setTooltip(LanguageManager::trUtf8("Refrescar unidades USB", "Refresh USB drives"));
    refreshBtn.setCornerRadius(3.0f);
    refreshBtn.setCustomColours(juce::Colour::fromRGB(24, 27, 36),
                                juce::Colour::fromRGB(160, 165, 180),
                                UiPalette::accentBright,
                                juce::Colour::fromRGB(36, 40, 52));
    refreshBtn.onClick = [this]() { refreshDrives(); };
    addAndMakeVisible(refreshBtn);

    addFolderBtn.setIcon(LucideIcons::IconType::FolderPlus, 13.0f);
    addFolderBtn.setTooltip(LanguageManager::trUtf8("Abrir unidad o carpeta...", "Open drive or folder..."));
    addFolderBtn.setCornerRadius(3.0f);
    addFolderBtn.setCustomColours(juce::Colour::fromRGB(24, 27, 36),
                                 juce::Colour::fromRGB(160, 165, 180),
                                 UiPalette::accentBright,
                                 juce::Colour::fromRGB(36, 40, 52));
    addFolderBtn.onClick = [this]() { openManualFolder(); };
    addAndMakeVisible(addFolderBtn);

    // P88: grip del borde derecho del sidebar (ancho persistente en settings.json)
    usbSidebarWidth = readUsbSidebarWidthSetting();
    sidebarGrip.onMouseDown = [this](const juce::MouseEvent& e) {
        gripDragStartWidth = usbSidebarWidth;
        gripDragStartX = e.getScreenX();
    };
    sidebarGrip.onMouseDrag = [this](const juce::MouseEvent& e) {
        const int newWidth = juce::jlimit(140, 420, gripDragStartWidth + (e.getScreenX() - gripDragStartX));
        if (newWidth != usbSidebarWidth)
        {
            usbSidebarWidth = newWidth;
            resized();
        }
    };
    sidebarGrip.onMouseUp = [this](const juce::MouseEvent&) { saveSidebarWidthSetting(); };
    addAndMakeVisible(sidebarGrip);

    // Sidebar Viewport
    sidebarViewport.setViewedComponent(&sidebarContent, false);
    sidebarViewport.setScrollBarsShown(true, false);
    addAndMakeVisible(sidebarViewport);

    // 2. Main Center Header
    headerTitle.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    headerTitle.setColour(juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible(headerTitle);

    searchBox.setTextToShowWhenEmpty(LanguageManager::trUtf8("Buscar en USB...", "Search USB tracks..."),
                                     juce::Colour::fromRGB(100, 108, 125));
    searchBox.setFont(juce::FontOptions(12.0f));
    searchBox.setColour(juce::TextEditor::backgroundColourId, juce::Colour::fromRGB(18, 20, 28));
    searchBox.setColour(juce::TextEditor::textColourId, juce::Colour::fromRGB(220, 225, 238));
    searchBox.setColour(juce::TextEditor::outlineColourId, juce::Colour::fromRGB(36, 40, 54));
    searchBox.onTextChange = [this]() { filterTracks(searchBox.getText()); };
    addAndMakeVisible(searchBox);

    trackCountLabel.setFont(juce::FontOptions(11.0f));
    trackCountLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(140, 146, 160));
    trackCountLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(trackCountLabel);

    // 3. Table List
    table.setModel(this);
    table.setColour(juce::ListBox::backgroundColourId, juce::Colour::fromRGB(12, 13, 18));
    table.setColour(juce::ListBox::outlineColourId, juce::Colour::fromRGB(24, 28, 38));
    // Mismos colores de header que la biblioteca local y YouTube. Sin esto manda
    // LookAndFeel_V4 (hereda de V3): fondo white.withAlpha(0.6f) y texto negro,
    // o sea una franja gris claro sobre el fondo oscuro.
    table.getHeader().setColour(juce::TableHeaderComponent::backgroundColourId, juce::Colour::fromRGB(16, 18, 24));
    table.getHeader().setColour(juce::TableHeaderComponent::textColourId, juce::Colour::fromRGB(142, 149, 165));
    table.setRowHeight(34);
    table.setMultipleSelectionEnabled(true);

    auto& hdr = table.getHeader();
    hdr.addColumn("#", 1, 34, 30, 40);
    hdr.addColumn(LanguageManager::trUtf8("Título", "Title"), 2, 260, 160, 450);
    hdr.addColumn(LanguageManager::trUtf8("Artista", "Artist"), 3, 200, 120, 350);
    hdr.addColumn("BPM", 4, 55, 45, 75);
    hdr.addColumn("Key", 5, 50, 40, 65);
    hdr.addColumn(LanguageManager::trUtf8("Duración", "Time"), 6, 65, 50, 80);
    hdr.addColumn(LanguageManager::trUtf8("Cargar", "Load"), 7, 85, 75, 95);
    addAndMakeVisible(table);

    // 4. Center Empty State Action Button
    manualExploreBtn.setText(LanguageManager::trUtf8("Explorar Unidad o Carpeta Manualmente", "Browse Drive or Folder Manually"));
    manualExploreBtn.setIcon(LucideIcons::IconType::Folder, 14.0f);
    manualExploreBtn.setFontSize(12.5f);
    manualExploreBtn.setCornerRadius(3.0f);
    manualExploreBtn.setCustomColours(UiPalette::accent.withAlpha(0.22f),
                                      UiPalette::accentBright,
                                      UiPalette::accentBright,
                                      UiPalette::accent.withAlpha(0.4f));
    manualExploreBtn.onClick = [this]() { openManualFolder(); };
    manualExploreBtn.setTooltip(LanguageManager::trUtf8("Elige una unidad o carpeta para explorar", "Choose a drive or folder to browse"));
    addChildComponent(manualExploreBtn);

    LanguageManager::getInstance().addListener(this);

    // Asynchronous scanner initialization
    asyncScanner = std::make_unique<AsyncFolderScanner>(formatManager);
    asyncScanner->onTracksDiscovered = [this](const std::vector<TrackItem>& batch, uint64_t /*scanId*/) {
        for (const auto& item : batch)
        {
            auto path = item.file.getFullPathName();
            if (knownUsbPaths.find(path) == knownUsbPaths.end())
            {
                knownUsbPaths.insert(path);
                allUsbTracks.push_back(item);
                if (discoveredFolderSet.insert(item.folder).second)
                {
                    availableFolders.push_back(item.folder);
                }
            }
        }
        filterTracks(searchBox.getText());
        updateSyncStatusLabel((int)filteredUsbTracks.size(), true);
    };

    asyncScanner->onProgress = [this](int totalFound, const juce::String& currentFolderName, uint64_t /*scanId*/) {
        updateSyncStatusLabel(totalFound, true, currentFolderName);
    };

    asyncScanner->onScanFinished = [this](int /*totalFound*/, uint64_t /*scanId*/) {
        isSyncing = false;
        filterTracks(searchBox.getText());
        updateSyncStatusLabel((int)filteredUsbTracks.size(), false);
        refreshDrives();
    };

    // Ultima unidad y carpeta abiertas en la sesion anterior.
    const auto savedDriveId = readUsbStringSetting (usbLastDriveProperty);
    const auto savedFolderName = readUsbStringSetting (usbLastFolderProperty);

    // Initial drive scan & periodic timer
    refreshDrives();
    startTimer(3000);

    if (savedDriveId.isNotEmpty())
    {
        for (int i = 0; i < (int) drives.size(); ++i)
        {
            if (drives[(size_t) i].id == savedDriveId)
            {
                selectDrive (i);
                if (savedFolderName.isNotEmpty())
                    selectFolder (savedFolderName);
                break;
            }
        }
    }
}

UsbLibraryView::~UsbLibraryView()
{
    stopTimer();
    if (asyncScanner)
        asyncScanner->cancelScan();
    LanguageManager::getInstance().removeListener(this);
}

void UsbLibraryView::languageChanged()
{
    refreshLanguage();
}

void UsbLibraryView::refreshLanguage()
{
    sidebarTitle.setText(LanguageManager::trUtf8("Biblioteca USB", "USB Library"), juce::dontSendNotification);
    refreshBtn.setTooltip(LanguageManager::trUtf8("Refrescar unidades USB", "Refresh USB drives"));
    addFolderBtn.setTooltip(LanguageManager::trUtf8("Abrir unidad o carpeta...", "Open drive or folder..."));
    searchBox.setTextToShowWhenEmpty(LanguageManager::trUtf8("Buscar en USB...", "Search USB tracks..."),
                                     juce::Colour::fromRGB(100, 108, 125));
    manualExploreBtn.setText(LanguageManager::trUtf8("Explorar Unidad o Carpeta Manualmente", "Browse Drive or Folder Manually"));

    auto& hdr = table.getHeader();
    hdr.setColumnName(2, LanguageManager::trUtf8("Título", "Title"));
    hdr.setColumnName(3, LanguageManager::trUtf8("Artista", "Artist"));
    hdr.setColumnName(6, LanguageManager::trUtf8("Duración", "Time"));
    hdr.setColumnName(7, LanguageManager::trUtf8("Cargar", "Load"));

    filterTracks(searchBox.getText());
    repaint();
}

void UsbLibraryView::timerCallback()
{
    auto currentDetected = UsbDriveScanner::getConnectedDrives();

    // Check if detected drives count or paths changed
    bool changed = (currentDetected.size() != drives.size());
    if (!changed)
    {
        for (size_t i = 0; i < currentDetected.size(); ++i)
        {
            if (currentDetected[i].id != drives[i].id)
            {
                changed = true;
                break;
            }
        }
    }

    if (changed)
    {
        refreshDrives();
    }
}

void UsbLibraryView::refreshDrives()
{
    auto detected = UsbDriveScanner::getConnectedDrives();

    // Preserve any custom manually opened drives
    for (const auto& d : drives)
    {
        if (d.isCustom && d.root.isDirectory())
        {
            bool exists = false;
            for (const auto& cur : detected)
            {
                if (cur.id == d.id) { exists = true; break; }
            }
            if (!exists)
                detected.push_back(d);
        }
    }

    // Carpetas abiertas a mano en sesiones anteriores.
    for (const auto& path : readUsbStringArraySetting (usbCustomFoldersProperty))
    {
        const juce::File folder (path);
        if (! folder.isDirectory())
            continue;
        bool exists = false;
        for (const auto& cur : detected)
            if (cur.id == path) { exists = true; break; }
        if (! exists)
        {
            UsbDrive d;
            d.id = path;
            d.root = folder;
            d.name = folder.getFileName();
            d.isRemovable = true;
            d.isCustom = true;
            detected.push_back (d);
        }
    }

    drives = std::move(detected);

    if (drives.empty())
    {
        selectedDriveIndex = -1;
        allUsbTracks.clear();
        filteredUsbTracks.clear();
        availableFolders.clear();
        table.updateContent();
    }
    else
    {
        if (selectedDriveIndex < 0 || selectedDriveIndex >= (int)drives.size())
        {
            selectDrive(0);
        }
    }

    // Rebuild sidebar controls
    sidebarContent.removeAllChildren();
    driveButtons.clear();
    allTracksButton.reset();
    folderButtons.clear();
    folderChevronButtons.clear();

    int y = 4;
    for (int i = 0; i < (int)drives.size(); ++i)
    {
        const auto& d = drives[static_cast<size_t>(i)];
        auto btn = std::make_unique<DjButton>();
        btn->setIcon(LucideIcons::IconType::Usb, 13.0f);
        btn->setText(d.name);
        btn->setFontSize(11.5f);
        btn->setCornerRadius(3.0f);
        btn->setAlignLeft(true);

        bool isSel = (i == selectedDriveIndex);
        btn->setCustomColours(isSel ? UiPalette::accent.withAlpha(0.2f) : juce::Colour::fromRGB(18, 20, 28),
                              isSel ? UiPalette::accentBright : juce::Colour::fromRGB(200, 205, 220),
                              isSel ? UiPalette::accentBright : juce::Colour::fromRGB(200, 205, 220),
                              isSel ? UiPalette::accent.withAlpha(0.35f) : juce::Colour::fromRGB(28, 32, 44));
        btn->onClick = [this, i]() { selectDrive(i); };
        btn->setTooltip(d.name); // P89: nombre completo aunque se trunque el texto

        btn->setBounds(4, y, 196, 28);
        sidebarContent.addAndMakeVisible(btn.get());
        driveButtons.push_back(std::move(btn));
        y += 32;

        // If selected drive, show subfolder hierarchy
        if (isSel)
        {
            // "Todas las pistas" option
            auto allBtn = std::make_unique<DjButton>();
            allBtn->setIcon(LucideIcons::IconType::Music, 12.0f);
            allBtn->setText(LanguageManager::trUtf8("Todas las pistas", "All Tracks"));
            allBtn->setFontSize(10.5f);
            allBtn->setCornerRadius(3.0f);
            allBtn->setAlignLeft(true);

            // P88: "Todas las pistas" se resalta cuando la controladora navega
            // la lista de carpetas (índice 0) además de cuando está seleccionada.
            bool isAllSel = (selectedFolderName == "Todas las pistas")
                            || (browsingFolders && folderNavIndex == 0);
            allBtn->setCustomColours(isAllSel ? UiPalette::accent.withAlpha(0.18f) : juce::Colour::fromRGB(14, 16, 22),
                                     isAllSel ? UiPalette::accentBright : juce::Colour::fromRGB(160, 165, 180),
                                     isAllSel ? UiPalette::accentBright : juce::Colour::fromRGB(160, 165, 180),
                                     isAllSel ? UiPalette::accent.withAlpha(0.3f) : juce::Colour::fromRGB(22, 25, 34));
            allBtn->onClick = [this]() { selectFolder("Todas las pistas"); };
            allBtn->setBounds(18, y, 182, 24);
            sidebarContent.addAndMakeVisible(allBtn.get());
            allTracksButton = std::move(allBtn);
            y += 28;

            // P90: árbol jerárquico de carpetas (estilo Finder lista).
            // Los nodos se derivan de las rutas relativas; el estado de
            // expansión vive en expandedPaths y sobrevive a los refreshes.
            rebuildFolderTree();

            for (int nIdx = 0; nIdx < (int)folderNodes.size(); ++nIdx)
            {
                const auto& node = folderNodes[(size_t)nIdx];
                const int indent = 18 + node.depth * 16;

                if (node.hasChildren)
                {
                    auto chev = std::make_unique<DjButton>();
                    chev->setIcon(node.expanded ? LucideIcons::IconType::ChevronDown
                                                : LucideIcons::IconType::ChevronRight, 10.0f);
                    chev->setCornerRadius(3.0f);
                    chev->setCustomColours(juce::Colours::transparentBlack,
                                           juce::Colour::fromRGB(140, 146, 160),
                                           UiPalette::accentBright,
                                           juce::Colours::transparentBlack);
                    const juce::String p = node.fullPath;
                    chev->onClick = [this, p]() { toggleFolderExpanded(p); };
                    chev->setBounds(indent, y + 4, 14, 16);
                    sidebarContent.addAndMakeVisible(chev.get());
                    folderChevronButtons.push_back(std::move(chev));
                }

                auto fBtn = std::make_unique<DjButton>();
                fBtn->setIcon(LucideIcons::IconType::Folder, 12.0f);
                fBtn->setText(node.label);
                fBtn->setFontSize(10.5f);
                fBtn->setCornerRadius(3.0f);
                fBtn->setAlignLeft(true);

                bool isFolderSel = (selectedFolderName == node.fullPath)
                                   || (browsingFolders && folderNavIndex == nIdx + 1);
                fBtn->setCustomColours(isFolderSel ? UiPalette::accent.withAlpha(0.18f) : juce::Colour::fromRGB(14, 16, 22),
                                       isFolderSel ? UiPalette::accentBright : juce::Colour::fromRGB(160, 165, 180),
                                       isFolderSel ? UiPalette::accentBright : juce::Colour::fromRGB(160, 165, 180),
                                       isFolderSel ? UiPalette::accent.withAlpha(0.3f) : juce::Colour::fromRGB(22, 25, 34));
                fBtn->onClick = [this, nIdx]() { selectFolder(folderNodes[(size_t)nIdx].fullPath); };
                fBtn->setTooltip(node.fullPath); // P89: ruta completa aunque se trunque
                fBtn->setBounds(indent + 14, y, 168, 24);
                sidebarContent.addAndMakeVisible(fBtn.get());
                folderButtons.push_back(std::move(fBtn));
                y += 28;
            }
            y += 4;
        }
    }

    // P89: reacomoda anchos según el sidebar (los fijos de la creación quedan
    // solo como fallback); resized() lo vuelve a llamar al arrastrar el grip.
    layoutSidebarButtons();
    sidebarContent.setSize(usbSidebarWidth - 6, juce::jmax(y + 10, sidebarViewport.getHeight()));

    bool hasDrives = !drives.empty();
    headerTitle.setVisible(hasDrives);
    searchBox.setVisible(hasDrives);
    trackCountLabel.setVisible(hasDrives);
    table.setVisible(hasDrives);
    manualExploreBtn.setVisible(!hasDrives);

    resized();
    repaint();
}

void UsbLibraryView::updateSyncStatusLabel(int count, bool isScanningNow, const juce::String& currentFolder)
{
    isSyncing = isScanningNow;
    if (isScanningNow)
    {
        trackCountLabel.setColour(juce::Label::textColourId, UiPalette::accentBright);
        juce::String text = LanguageManager::trUtf8("Sincronizando: ", "Syncing: ") + juce::String(count) + " " + LanguageManager::trUtf8("pistas...", "tracks...");
        if (currentFolder.isNotEmpty())
            text += " (" + currentFolder + ")";
        trackCountLabel.setText(text, juce::dontSendNotification);
    }
    else
    {
        trackCountLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(140, 146, 160));
        trackCountLabel.setText(juce::String(count) + " " + LanguageManager::trUtf8("pistas", "tracks"), juce::dontSendNotification);
    }
}

void UsbLibraryView::selectDrive(int index)
{
    if (index < 0 || index >= (int)drives.size())
        return;

    const auto& drive = drives[static_cast<size_t>(index)];

    // If already on this drive and tracks exist, avoid unnecessary rescans
    if (selectedDriveIndex == index && currentlyScannedDriveId == drive.id && !allUsbTracks.empty())
        return;

    selectedDriveIndex = index;
    selectedFolderName = "Todas las pistas";
    currentlyScannedDriveId = drive.id;
    saveUsbStringSetting (usbLastDriveProperty, drive.id);
    saveUsbStringSetting (usbLastFolderProperty, selectedFolderName);

    if (asyncScanner)
        asyncScanner->cancelScan();

    allUsbTracks.clear();
    filteredUsbTracks.clear();
    knownUsbPaths.clear();
    discoveredFolderSet.clear();
    availableFolders.clear();
    expandedPaths.clear();

    table.updateContent();
    table.repaint();

    updateSyncStatusLabel(0, true);

    if (asyncScanner)
        asyncScanner->startScan(drive.root);

    filterTracks(searchBox.getText());
    // P88: cambiar de unidad vuelve el scroll al inicio de la tabla.
    table.getViewport()->setViewPosition(0, 0);
    refreshDrives();
}

void UsbLibraryView::selectFolder(const juce::String& folderName)
{
    selectedFolderName = folderName;
    saveUsbStringSetting (usbLastFolderProperty, selectedFolderName);
    filterTracks(searchBox.getText());
    // P88: cambiar de carpeta vuelve el scroll al inicio de la tabla.
    table.getViewport()->setViewPosition(0, 0);
    refreshDrives();
}

void UsbLibraryView::saveSidebarWidthSetting()
{
    writeUsbSidebarWidthSetting(usbSidebarWidth);
}

// P90: construye folderNodes (filas VISIBLES en orden DFS) a partir de
// availableFolders. Los strings `folder` conservan el prefijo del disco como
// clave canónica; la etiqueta visible es solo el último componente del path.
void UsbLibraryView::rebuildFolderTree()
{
    folderNodes.clear();

    const juce::String drivePrefix = (selectedDriveIndex >= 0 && selectedDriveIndex < (int)drives.size())
                                         ? drives[(size_t)selectedDriveIndex].name
                                         : juce::String();

    struct TmpNode
    {
        juce::String fullPath;
        juce::String label;
        int depth { 0 };
        std::map<juce::String, int, std::less<>> children;
    };

    std::vector<TmpNode> pool;
    std::map<juce::String, int, std::less<>> nodeIndex;

    auto ensureNode = [&](const juce::String& canonical, const juce::String& label, int depth) -> int
    {
        auto it = nodeIndex.find(canonical);
        if (it != nodeIndex.end())
            return it->second;
        TmpNode n;
        n.fullPath = canonical;
        n.label = label;
        n.depth = depth;
        pool.push_back(std::move(n));
        const int idx = (int)pool.size() - 1;
        nodeIndex[canonical] = idx;
        return idx;
    };

    for (const auto& folder : availableFolders)
    {
        auto parts = splitFolderPathUsb(folder, drivePrefix);
        if (parts.isEmpty())
            continue; // pistas en la raíz: ya las cubre "Todas las pistas"

        juce::StringArray accumulated;
        int parentIdx = -1;
        for (int d = 0; d < parts.size(); ++d)
        {
            accumulated.add(parts[d]);
            const juce::String canonical = drivePrefix + " / " + accumulated.joinIntoString(" / ");
            const int idx = ensureNode(canonical, parts[d], d);
            if (parentIdx >= 0)
                pool[(size_t)parentIdx].children[canonical] = idx;
            parentIdx = idx;
        }
    }

    // DFS: raíces ordenadas alfabético; hijos por orden natural del mapa (path).
    std::vector<int> roots;
    for (int i = 0; i < (int)pool.size(); ++i)
        if (pool[(size_t)i].depth == 0)
            roots.push_back(i);
    std::sort(roots.begin(), roots.end(), [&pool](int a, int b) {
        return pool[(size_t)a].label.compareNatural(pool[(size_t)b].label) < 0;
    });

    std::function<void(int)> emit = [&](int idx)
    {
        const auto& n = pool[(size_t)idx];
        UsbFolderNode out;
        out.fullPath = n.fullPath;
        out.label = n.label;
        out.depth = n.depth;
        out.hasChildren = !n.children.empty();
        out.expanded = out.hasChildren
                           && (expandedPaths.find(n.fullPath) != expandedPaths.end());
        folderNodes.push_back(out);
        if (out.expanded)
            for (const auto& [childPath, childIdx] : n.children)
                emit(childIdx);
    };

    for (int r : roots)
        emit(r);
}

void UsbLibraryView::toggleFolderExpanded(const juce::String& fullPath)
{
    if (expandedPaths.find(fullPath) != expandedPaths.end())
        expandedPaths.erase(fullPath);
    else
        expandedPaths.insert(fullPath);
    refreshDrives();
}

// P89: posiciones/anchos de los botones del sidebar según el ancho actual.
// Se llama desde resized() para que el arrastre del grip reacomode en vivo.
// P90: las carpetas son filas del árbol — indent por profundidad, paralelas a
// folderNodes (los chevrons no dependen del ancho: quedan donde los creó
// refreshDrives).
void UsbLibraryView::layoutSidebarButtons()
{
    const int driveW = juce::jmax(120, usbSidebarWidth - 14);
    // Margen derecho para no quedar bajo el scrollbar vertical del viewport.
    const int rightMargin = 20;

    int y = 4;
    for (int i = 0; i < (int)drives.size() && i < (int)driveButtons.size(); ++i)
    {
        driveButtons[(size_t)i]->setBounds(4, y, driveW, 28);
        y += 32;

        if (i == selectedDriveIndex)
        {
            if (allTracksButton != nullptr)
            {
                allTracksButton->setBounds(18, y, juce::jmax(100, usbSidebarWidth - rightMargin - 18), 24);
                y += 28;
            }

            if (folderButtons.size() == folderNodes.size())
            {
                for (int n = 0; n < (int)folderNodes.size(); ++n)
                {
                    const int indent = 18 + folderNodes[(size_t)n].depth * 16;
                    const int btnW = juce::jmax(80, usbSidebarWidth - rightMargin - indent - 14);
                    folderButtons[(size_t)n]->setBounds(indent + 14, y, btnW, 24);
                    y += 28;
                }
            }
            y += 4;
        }
    }
}

void UsbLibraryView::openManualFolder()
{
    fileChooser = std::make_unique<juce::FileChooser>(
        LanguageManager::trUtf8("Seleccionar Memoria USB o Carpeta de Música", "Select USB Drive or Music Folder"),
        juce::File::getSpecialLocation(juce::File::userHomeDirectory),
        "");

    auto folderFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories;
    fileChooser->launchAsync(folderFlags, [this](const juce::FileChooser& fc) {
        auto result = fc.getResult();
        if (result.isDirectory())
        {
            UsbDrive d;
            d.id = result.getFullPathName();
            d.root = result;
            d.name = result.getFileName();
            auto freeBytes = result.getBytesFreeOnVolume();
            if (freeBytes > 0)
                d.sizeDesc = UsbDriveScanner::formatBytes(freeBytes) + " libre";
            d.isRemovable = true;
            d.isCustom = true;

            auto savedCustom = readUsbStringArraySetting (usbCustomFoldersProperty);
            if (! savedCustom.contains (d.id))
            {
                savedCustom.add (d.id);
                saveUsbStringArraySetting (usbCustomFoldersProperty, savedCustom);
            }
            drives.push_back(d);
            selectDrive((int)drives.size() - 1);
        }
    });
}

void UsbLibraryView::filterTracks(const juce::String& query)
{
    filteredUsbTracks.clear();
    auto q = query.toLowerCase().trim();

    for (const auto& t : allUsbTracks)
    {
        // P90: selección acumulativa — la carpeta incluye sus subcarpetas.
        if (selectedFolderName != "Todas las pistas"
            && t.folder != selectedFolderName
            && !t.folder.startsWith(selectedFolderName + " / "))
            continue;

        if (q.isNotEmpty())
        {
            if (!t.title.toLowerCase().contains(q) &&
                !t.artist.toLowerCase().contains(q) &&
                !t.folder.toLowerCase().contains(q))
            {
                continue;
            }
        }

        filteredUsbTracks.push_back(t);
    }

    applySorting();

    // Update header
    juce::String driveName = (selectedDriveIndex >= 0 && selectedDriveIndex < (int)drives.size())
                                ? drives[static_cast<size_t>(selectedDriveIndex)].name
                                : "USB";
    // P90: el header muestra la ruta relativa, sin repetir el nombre del disco.
    const juce::String relFolder = stripDrivePrefixUsb(selectedFolderName, driveName);
    headerTitle.setText(driveName + " > "
                            + (relFolder.isNotEmpty() ? relFolder
                                                      : LanguageManager::trUtf8("Todas las pistas", "All Tracks")),
                        juce::dontSendNotification);

    trackCountLabel.setText(juce::String((int)filteredUsbTracks.size()) + " " +
                            LanguageManager::trUtf8("pistas", "tracks"),
                            juce::dontSendNotification);

    table.updateContent();
    table.repaint();
}

int UsbLibraryView::getNumRows()
{
    return static_cast<int>(filteredUsbTracks.size());
}

// P88: ordenamiento por columnas (mismo criterio que la biblioteca local).
namespace
{
    int parseCamelotOrderUsb(const juce::String& key)
    {
        auto k = key.trim().toUpperCase();
        if (k.isEmpty() || k == "--")
            return 999;
        const bool isB = k.endsWith("B");
        return (k.getIntValue() * 2) + (isB ? 1 : 0);
    }
}

void UsbLibraryView::applySorting()
{
    if (currentSortColumnId <= 0 || filteredUsbTracks.empty())
        return;

    std::stable_sort(filteredUsbTracks.begin(), filteredUsbTracks.end(), [this](const TrackItem& a, const TrackItem& b) {
        int res = 0;
        switch (currentSortColumnId)
        {
            case 2: // Título
                res = a.title.compareNatural(b.title);
                break;
            case 3: // Artista
                res = a.artist.compareNatural(b.artist);
                break;
            case 4: // BPM
                if (a.bpm < b.bpm) res = -1;
                else if (a.bpm > b.bpm) res = 1;
                break;
            case 5: // Key (orden Camelot)
            {
                const int orderA = parseCamelotOrderUsb(a.key);
                const int orderB = parseCamelotOrderUsb(b.key);
                if (orderA < orderB) res = -1;
                else if (orderA > orderB) res = 1;
                else res = a.key.compareNatural(b.key);
                break;
            }
            case 6: // Duración
                if (a.duration < b.duration) res = -1;
                else if (a.duration > b.duration) res = 1;
                break;
            default:
                break;
        }
        return currentSortForwards ? (res < 0) : (res > 0);
    });
}

void UsbLibraryView::sortOrderChanged(int newSortColumnId, bool sortForwards)
{
    currentSortColumnId = newSortColumnId;
    currentSortForwards = sortForwards;
    applySorting();
    table.updateContent();
    table.repaint();
}

// P88: navegación por controladora. Perilla: mueve la selección según el foco
// activo (lista de carpetas del sidebar o tabla de pistas).
void UsbLibraryView::browseNavigate(int delta)
{
    if (drives.empty())
        return;

    if (browsingFolders)
    {
        // P90: navega por las filas VISIBLES del árbol (subcarpetas incluidas).
        const int count = 1 + (int)folderNodes.size(); // "Todas las pistas" + árbol
        if (count <= 0)
            return;
        folderNavIndex = (folderNavIndex < 0) ? 0 : juce::jlimit(0, count - 1, folderNavIndex + delta);
        refreshDrives(); // resalta la carpeta apuntada
    }
    else
    {
        const int numRows = getNumRows();
        if (numRows <= 0)
            return;
        int curRow = table.getSelectedRow();
        curRow = (curRow < 0) ? 0 : juce::jlimit(0, numRows - 1, curRow + delta);
        table.selectRow(curRow, false, true);
        table.scrollToEnsureRowIsOnscreen(curRow);
    }
    repaint();
}

// P88: push de la perilla: en tabla pasa al foco de carpetas; en carpetas
// confirma la carpeta apuntada y vuelve a la tabla.
void UsbLibraryView::browsePush()
{
    if (drives.empty())
        return;

    if (browsingFolders)
    {
        const int count = 1 + (int)folderNodes.size();
        if (folderNavIndex >= 0 && folderNavIndex < count)
        {
            const juce::String name = (folderNavIndex == 0)
                                          ? juce::String("Todas las pistas")
                                          : folderNodes[(size_t)(folderNavIndex - 1)].fullPath;
            selectFolder(name);
        }
        browsingFolders = false;
        folderNavIndex = -1;
        refreshDrives();
    }
    else
    {
        browsingFolders = true;
        folderNavIndex = 0; // "Todas las pistas" por defecto
        for (int i = 0; i < (int)folderNodes.size(); ++i)
        {
            if (folderNodes[(size_t)i].fullPath == selectedFolderName)
            {
                folderNavIndex = i + 1;
                break;
            }
        }
        refreshDrives();
    }
    repaint();
}

// P88: load d1/d2 de la controladora: carga la fila seleccionada de la tabla USB.
void UsbLibraryView::browseLoad(int deckIndex)
{
    int row = table.getSelectedRow();
    if (row < 0 && !filteredUsbTracks.empty())
    {
        row = 0;
        table.selectRow(0, false, true);
    }
    if (row >= 0 && row < (int)filteredUsbTracks.size() && onLoadTrack)
        onLoadTrack(deckIndex, filteredUsbTracks[(size_t)row].file);
}

void UsbLibraryView::paintRowBackground(juce::Graphics& g, int rowNumber, int /*width*/, int /*height*/, bool rowIsSelected)
{
    if (rowIsSelected)
        g.fillAll(juce::Colour::fromRGB(45, 50, 65));
    else if (rowNumber % 2 == 1)
        g.fillAll(juce::Colour::fromRGB(15, 17, 23));
    else
        g.fillAll(juce::Colour::fromRGB(12, 13, 18));
}

void UsbLibraryView::paintCell(juce::Graphics& g, int rowNumber, int columnId, int width, int height, bool /*rowIsSelected*/)
{
    if (rowNumber < 0 || rowNumber >= (int)filteredUsbTracks.size())
        return;

    const auto& track = filteredUsbTracks[static_cast<size_t>(rowNumber)];
    auto bounds = juce::Rectangle<int>(0, 0, width, height);

    switch (columnId)
    {
        case 1: // #
            g.setColour(juce::Colour::fromRGB(110, 118, 135));
            g.setFont(juce::FontOptions(11.0f));
            g.drawText(juce::String(rowNumber + 1), bounds, juce::Justification::centred, false);
            break;

        case 2: // TÍTULO
            g.setColour(juce::Colours::white);
            g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
            g.drawText(track.title, bounds.reduced(6, 0), juce::Justification::centredLeft, true);
            break;

        case 3: // ARTISTA
            g.setColour(juce::Colour::fromRGB(150, 158, 175));
            g.setFont(juce::FontOptions(11.5f));
            g.drawText(track.artist, bounds.reduced(6, 0), juce::Justification::centredLeft, true);
            break;

        case 4: // BPM
            g.setColour(juce::Colours::white);
            g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
            g.drawText(juce::String(track.bpm, 1), bounds, juce::Justification::centred, false);
            break;

        case 5: // KEY
        {
            auto pill = bounds.reduced(4, 7).toFloat();
            g.setColour(UiPalette::accent.withAlpha(0.15f));
            g.fillRoundedRectangle(pill, 3.0f);
            g.setColour(UiPalette::accent.withAlpha(0.35f));
            g.drawRoundedRectangle(pill, 3.0f, 1.0f);
            g.setColour(UiPalette::accentBright);
            g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
            g.drawText(track.key, pill, juce::Justification::centred, false);
            break;
        }

        case 6: // DURACIÓN
            g.setColour(juce::Colour::fromRGB(142, 149, 165));
            g.setFont(juce::FontOptions(11.0f));
            g.drawText(formatDuration(track.duration), bounds, juce::Justification::centred, false);
            break;

        default:
            break;
    }
}

juce::Component* UsbLibraryView::refreshComponentForCell(int rowNumber, int columnId, bool /*isRowSelected*/, juce::Component* existingComponentToUpdate)
{
    if (columnId == 7) // CARGAR 1 / 2
    {
        auto* comp = dynamic_cast<UsbLoadButtonsComponent*>(existingComponentToUpdate);
        if (comp == nullptr)
            comp = new UsbLoadButtonsComponent({});

        // P88: reasignar el callback con la fila ACTUAL en cada refresh;
        // TableListBox recicla la celda al hacer scroll/ordenar y el rowNumber
        // capturado al crear quedaba viejo (cargaba otra pista o nada).
        comp->setCallbacks([this, rowNumber](int deckIndex) {
            if (rowNumber >= 0 && rowNumber < (int)filteredUsbTracks.size() && onLoadTrack)
            {
                onLoadTrack(deckIndex, filteredUsbTracks[static_cast<size_t>(rowNumber)].file);
            }
        });
        return comp;
    }

    delete existingComponentToUpdate;
    return nullptr;
}

void UsbLibraryView::cellDoubleClicked(int rowNumber, int /*columnId*/, const juce::MouseEvent&)
{
    if (rowNumber >= 0 && rowNumber < (int)filteredUsbTracks.size() && onLoadTrack)
    {
        onLoadTrack(0, filteredUsbTracks[static_cast<size_t>(rowNumber)].file);
    }
}

juce::var UsbLibraryView::getDragSourceDescription(const juce::SparseSet<int>& currentlySelectedRows)
{
    juce::StringArray paths;
    for (int i = 0; i < currentlySelectedRows.size(); ++i)
    {
        int row = currentlySelectedRows[i];
        if (row >= 0 && row < (int)filteredUsbTracks.size())
            paths.add(filteredUsbTracks[static_cast<size_t>(row)].file.getFullPathName());
    }
    if (paths.isEmpty()) return {};
    return paths.joinIntoString("\n");
}

void UsbLibraryView::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour::fromRGB(12, 13, 18));

    // Left Sidebar divider line (P88: sigue al ancho arrastrable)
    int sidebarW = usbSidebarWidth;
    g.setColour(juce::Colour::fromRGB(28, 32, 44));
    g.drawLine((float)sidebarW, 0.0f, (float)sidebarW, (float)getHeight(), 1.0f);

    // Sidebar empty state if no drives
    if (drives.empty())
    {
        auto sbBounds = juce::Rectangle<float>(0.0f, 40.0f, (float)sidebarW, (float)getHeight() - 40.0f);
        auto iconRect = juce::Rectangle<float>(sbBounds.getCentreX() - 20.0f, sbBounds.getCentreY() - 44.0f, 40.0f, 40.0f);
        LucideIcons::draw(g, LucideIcons::IconType::Usb, iconRect, juce::Colour::fromRGB(70, 76, 92), 1.6f);

        g.setColour(juce::Colour::fromRGB(150, 158, 175));
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        g.drawText(LanguageManager::trUtf8("Conecta la unidad USB", "Connect USB Drive"),
                   0, (int)(iconRect.getBottom() + 10.0f), sidebarW, 18, juce::Justification::centred, false);

        g.setColour(juce::Colour::fromRGB(100, 108, 125));
        g.setFont(juce::FontOptions(9.5f));
        g.drawText(LanguageManager::trUtf8("Detección automática", "Auto-detection enabled"),
                   10, (int)(iconRect.getBottom() + 28.0f), sidebarW - 20, 16, juce::Justification::centred, false);
    }

    // Main Center Empty State (matching reference image)
    if (drives.empty())
    {
        auto centerArea = getLocalBounds().withTrimmedLeft(sidebarW);
        float cardW = juce::jmin(440.0f, (float)centerArea.getWidth() - 40.0f);
        float cardH = 210.0f;
        auto cardRect = juce::Rectangle<float>((float)centerArea.getX() + ((float)centerArea.getWidth() - cardW) * 0.5f,
                                               (float)centerArea.getY() + ((float)centerArea.getHeight() - cardH) * 0.5f - 10.0f,
                                               cardW, cardH);

        // Center card background
        g.setColour(juce::Colour::fromRGB(16, 18, 25));
        g.fillRoundedRectangle(cardRect, 3.0f);
        g.setColour(juce::Colour::fromRGB(32, 36, 48));
        g.drawRoundedRectangle(cardRect, 3.0f, 1.0f);

        // Large USB Icon inside pill
        float iconBoxW = 56.0f;
        float iconBoxH = 56.0f;
        auto iconBox = juce::Rectangle<float>(cardRect.getCentreX() - iconBoxW * 0.5f, cardRect.getY() + 20.0f, iconBoxW, iconBoxH);
        g.setColour(juce::Colour::fromRGB(24, 28, 38));
        g.fillRoundedRectangle(iconBox, 3.0f);

        LucideIcons::draw(g, LucideIcons::IconType::Usb, iconBox.reduced(10.0f), juce::Colours::white, 2.0f);

        // Title
        g.setColour(juce::Colours::white);
        g.setFont(juce::FontOptions(16.0f, juce::Font::bold));
        g.drawText(LanguageManager::trUtf8("Biblioteca USB", "USB Library"),
                   (int)cardRect.getX(), (int)(iconBox.getBottom() + 10.0f), (int)cardRect.getWidth(), 22,
                   juce::Justification::centred, false);

        // Description
        g.setColour(juce::Colour::fromRGB(140, 146, 162));
        g.setFont(juce::FontOptions(11.0f));
        g.drawText(LanguageManager::trUtf8("Conecta una memoria USB o disco externo para acceder y mezclar tus pistas.",
                                           "Connect a USB drive or external disk to access and mix your tracks."),
                   (int)cardRect.getX() + 16, (int)(iconBox.getBottom() + 32.0f), (int)cardRect.getWidth() - 32, 32,
                   juce::Justification::centred, true);
    }
}

void UsbLibraryView::resized()
{
    auto area = getLocalBounds();
    int sidebarW = usbSidebarWidth;

    // Sidebar layout
    auto sbArea = area.removeFromLeft(sidebarW);
    auto topSbRow = sbArea.removeFromTop(36).reduced(6, 4);

    addFolderBtn.setBounds(topSbRow.removeFromRight(26));
    topSbRow.removeFromRight(4);
    refreshBtn.setBounds(topSbRow.removeFromRight(26));
    topSbRow.removeFromRight(6);
    sidebarTitle.setBounds(topSbRow);

    sidebarViewport.setBounds(sbArea);
    sidebarContent.setSize(sidebarW - 6, sidebarContent.getHeight());
    layoutSidebarButtons(); // P88/P89: botones ocupando el ancho arrastrado
    // P88: grip del borde derecho del sidebar
    sidebarGrip.setBounds(sidebarW - 3, 0, 6, getHeight());

    // Main Area layout
    auto mainArea = area;
    if (drives.empty())
    {
        float cardW = juce::jmin(440.0f, (float)mainArea.getWidth() - 40.0f);
        float cardH = 210.0f;
        auto cardRect = juce::Rectangle<float>((float)mainArea.getX() + ((float)mainArea.getWidth() - cardW) * 0.5f,
                                               (float)mainArea.getY() + ((float)mainArea.getHeight() - cardH) * 0.5f - 10.0f,
                                               cardW, cardH);
        manualExploreBtn.setBounds((int)(cardRect.getCentreX() - 140.0f), (int)(cardRect.getBottom() - 44.0f), 280, 30);
    }
    else
    {
        auto topRow = mainArea.removeFromTop(38).reduced(8, 5);
        trackCountLabel.setBounds(topRow.removeFromRight(240));
        topRow.removeFromRight(8);
        searchBox.setBounds(topRow.removeFromRight(180));
        topRow.removeFromRight(12);
        headerTitle.setBounds(topRow);

        table.setBounds(mainArea);
    }
}
