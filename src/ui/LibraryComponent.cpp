#include "LibraryComponent.h"
#include "LibrarySearchQuery.h"
#include "../services/SeratoImport.h"
#include "../audio/AudioMetaAnalyzer.h"
#include "DjLookAndFeel.h"
#include "BpmFormat.h"
#include "DeckComponent.h"
#include "YouTubeLibraryView.h"
#include "UsbLibraryView.h"
#include "SoundCloudLibraryView.h"
#include "../services/YouTubeService.h"
#include "../services/YouTubeAudioDownloader.h"
#include "../services/AsyncFolderScanner.h"
#include "../services/LibraryCacheManager.h"
#include "../services/StemSeparationService.h"
#include "../services/PlaylistStore.h"
#include "../audio/AudioEngine.h"
#include "../audio/SampleTrackGenerator.h"
#include "../audio/BeatDetector.h"
#include "../audio/KeyDetector.h"
#include "../audio/SectionAnalyzer.h"
#include "CoverArtGenerator.h"
#include <cstdio>
#include <cmath>
#include "UiPalette.h"

namespace
{
    // Texto del badge de stems, compartido por la tabla y la cola de Automix.
    // Estado: cache en memoria (getStemsStatus) + snapshot atomico del servicio.
    struct StemsBadge
    {
        bool visible { false };
        bool ready { false };
        juce::String text;
    };

    StemsBadge stemsBadgeFor (const TrackItem& track)
    {
        StemsBadge b;
        const auto& svc = StemSeparationService::getInstance();
        const auto path = track.file.getFullPathName();
        const auto cachedStatus = LibraryCacheManager::getInstance().getStemsStatus (track.file);

        b.ready = cachedStatus == "ready";
        const bool working = cachedStatus == "processing" || svc.isProcessingPath (path);
        if (! b.ready && ! working)
            return b;

        b.visible = true;
        b.text = b.ready ? "STEMS" : "SEP";
        if (working && ! b.ready)
        {
            const float pr = svc.getProgressForPath (path);
            if (pr >= 0.0f)
                b.text = "SEP " + juce::String ((int) juce::jlimit (0.0f, 100.0f, pr * 100.0f)) + "%";
        }
        return b;
    }
    constexpr const char* folderTreeWidthProperty = "library.folderTreeWidth";

    // P83: ancho del árbol de carpetas persistido en settings.json (merge sobre
    // el fichero existente, mismo patrón que los helpers de AudioEngine).
    int readFolderTreeWidthSetting()
    {
        auto file = AudioEngine::getSettingsFile();
        if (!file.existsAsFile())
            return 216;

        auto json = juce::JSON::parse(file);
        if (!json.isObject() || !json.hasProperty(folderTreeWidthProperty))
            return 216;

        return juce::jlimit(160, 420, (int) (double) json[folderTreeWidthProperty]);
    }

    void writeFolderTreeWidthSetting(int width)
    {
        auto file = AudioEngine::getSettingsFile();
        juce::var json;
        if (file.existsAsFile())
            json = juce::JSON::parse(file);
        if (!json.isObject())
            json = juce::var(new juce::DynamicObject());

        if (auto* obj = json.getDynamicObject())
            obj->setProperty(folderTreeWidthProperty, (double) width);

        file.replaceWithText(juce::JSON::toString(json));
    }

    // Lista de carpetas importadas por el usuario (Mis Archivos). Antes no se
    // guardaba y habia que reimportarlas en cada arranque.
    constexpr const char* libraryFoldersProperty = "library.folders";

    juce::StringArray readLibraryFoldersSetting()
    {
        juce::StringArray out;
        const auto file = AudioEngine::getSettingsFile();
        if (! file.existsAsFile())
            return out;
        const auto json = juce::JSON::parse (file);
        if (! json.isObject())
            return out;
        const auto v = json.getProperty (libraryFoldersProperty, {});
        if (const auto* arr = v.getArray())
            for (const auto& item : *arr)
            {
                const auto path = item.toString();
                if (path.isNotEmpty() && ! out.contains (path))
                    out.add (path);
            }
        return out;
    }

    void saveLibraryFoldersSetting (const juce::StringArray& folders)
    {
        const auto file = AudioEngine::getSettingsFile();
        juce::var json;
        if (file.existsAsFile())
            json = juce::JSON::parse (file);
        if (! json.isObject())
            json = juce::var (new juce::DynamicObject());

        juce::Array<juce::var> arr;
        for (const auto& f : folders)
            arr.add (f);

        if (auto* obj = json.getDynamicObject())
            obj->setProperty (libraryFoldersProperty, arr);

        file.replaceWithText (juce::JSON::toString (json));
    }
    // P92: ancho y visibilidad del panel Automix persistidos en settings.json.
    constexpr const char* automixPanelWidthProperty = "library.automixPanelWidth";
    constexpr const char* automixPanelHiddenProperty = "library.automixPanelHidden";

    int readAutomixPanelWidthSetting()
    {
        auto file = AudioEngine::getSettingsFile();
        if (!file.existsAsFile())
            return 250;

        auto json = juce::JSON::parse(file);
        if (!json.isObject() || !json.hasProperty(automixPanelWidthProperty))
            return 250;

        return juce::jlimit(180, 420, (int) (double) json[automixPanelWidthProperty]);
    }

    bool readAutomixPanelHiddenSetting()
    {
        auto file = AudioEngine::getSettingsFile();
        if (!file.existsAsFile())
            return false;

        auto json = juce::JSON::parse(file);
        return json.isObject() && json.hasProperty(automixPanelHiddenProperty)
               && (int) json[automixPanelHiddenProperty] != 0;
    }

    void writeAutomixPanelSetting(int width, bool hidden)
    {
        auto file = AudioEngine::getSettingsFile();
        juce::var json;
        if (file.existsAsFile())
            json = juce::JSON::parse(file);
        if (!json.isObject())
            json = juce::var(new juce::DynamicObject());

        if (auto* obj = json.getDynamicObject())
        {
            obj->setProperty(automixPanelWidthProperty, (double) width);
            obj->setProperty(automixPanelHiddenProperty, hidden ? 1.0 : 0.0);
        }

        file.replaceWithText(juce::JSON::toString(json));
    }

    juce::String formatDuration(double seconds)
    {
        if (seconds <= 0.0)
            return "--:--";
        int totalSecs = static_cast<int>(std::round(seconds));
        int hours = totalSecs / 3600;
        int mins = (totalSecs % 3600) / 60;
        int secs = totalSecs % 60;
        if (hours > 0)
            return juce::String::formatted("%d:%02d:%02d", hours, mins, secs);
        return juce::String::formatted("%02d:%02d", mins, secs);
    }

    // Custom button strip for Column 9 ("CARGAR 1 / 2")
    class LoadButtonsComponent : public juce::Component
    {
    public:
        LoadButtonsComponent(std::function<void(int)> onClickCallback)
            : onDeckLoad(onClickCallback)
        {
            btn1.setButtonText("1");
            btn1.setColour(juce::TextButton::buttonColourId, UiPalette::accent.withAlpha(0.15f));
            btn1.setColour(juce::TextButton::textColourOffId, UiPalette::accentBright);
            btn1.onClick = [this]() { if (onDeckLoad) onDeckLoad(0); };
            addAndMakeVisible(btn1);

            btn2.setButtonText("2");
            btn2.setColour(juce::TextButton::buttonColourId, UiPalette::deckTwoLoadFill);
            btn2.setColour(juce::TextButton::textColourOffId, UiPalette::deckTwoLoadText);
            btn2.onClick = [this]() { if (onDeckLoad) onDeckLoad(1); };
            addAndMakeVisible(btn2);
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced(2, 2);
            btn1.setBounds(area.removeFromLeft(30).reduced(1, 1));
            area.removeFromLeft(2);
            btn2.setBounds(area.removeFromLeft(30).reduced(1, 1));
        }

        // P88: las celdas de TableListBox se reciclan al hacer scroll/ordenar;
        // el callback se reasigna en cada refresh con la fila ACTUAL.
        void setCallbacks(std::function<void(int)> cb) { onDeckLoad = std::move(cb); }

    private:
        juce::TextButton btn1;
        juce::TextButton btn2;
        std::function<void(int)> onDeckLoad;
    };
}

// Columna 9: valoración con 5 estrellas (0 = sin valorar, 1–5 = estrellas).
// No guarda el índice de fila: resuelve por ruta para sobrevivir a reordenamientos (D8).
class LibraryComponent::StarRatingComponent : public juce::Component
{
public:
    StarRatingComponent(juce::String newTrackPath, int currentRating,
                        std::function<void(const juce::String& path, int newRating)> onRateCallback)
        : trackPath(std::move(newTrackPath)), onRate(std::move(onRateCallback))
    {
        setRating(currentRating);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void setRating(int newRating)
    {
        const int clamped = juce::jlimit(0, 5, newRating);
        if (rating == clamped)
            return;
        rating = clamped;
        repaint();
    }

    // Reasigna la celda reciclada a otra fila sin reemplazar el componente:
    // JUCE no borra el componente viejo si refreshComponentForCell devuelve otro,
    // y las estrellas quedaban dibujadas encima tras ordenar/filtrar (CA6/CA1).
    void setTrack(juce::String newTrackPath, int newRating)
    {
        const int clamped = juce::jlimit(0, 5, newRating);
        if (trackPath == newTrackPath && rating == clamped)
            return;
        trackPath = std::move(newTrackPath);
        rating = clamped;
        preview = 0;
        repaint();
    }

    int getRating() const { return rating; }
    const juce::String& getTrackPath() const { return trackPath; }

    // Clic derecho: no toca el rating, abre el menú contextual de la fila.
    std::function<void(const juce::String& path)> onPopupMenu;

private:
    static constexpr float margin = 4.0f;
    static constexpr float starSize = 14.0f;
    static constexpr float step = 16.0f; // 14 px de estrella + 2 px de separación

    int starIndexAt(float x) const
    {
        const float local = x - margin;
        if (local < 0.0f)
            return 0;
        return juce::jlimit(1, 5, static_cast<int>(local / step) + 1);
    }

    static juce::Path makeStarPath(float cx, float cy, float outer, float inner)
    {
        juce::Path p;
        for (int i = 0; i < 10; ++i)
        {
            const float r = (i % 2 == 0) ? outer : inner;
            const float angle = -juce::MathConstants<float>::halfPi
                                + static_cast<float>(i) * juce::MathConstants<float>::pi / 5.0f;
            const float px = cx + r * std::cos(angle);
            const float py = cy + r * std::sin(angle);
            if (i == 0)
                p.startNewSubPath(px, py);
            else
                p.lineTo(px, py);
        }
        p.closeSubPath();
        return p;
    }

    void paint(juce::Graphics& g) override
    {
        const auto gold = juce::Colour::fromRGB(0xF5, 0xC5, 0x18);
        const auto outline = juce::Colour::fromRGB(0x3A, 0x40, 0x50);
        const float cy = static_cast<float>(getHeight()) * 0.5f;

        for (int i = 1; i <= 5; ++i)
        {
            const float cx = margin + static_cast<float>(i - 1) * step + starSize * 0.5f;
            const auto star = makeStarPath(cx, cy, starSize * 0.5f, starSize * 0.32f);

            if (i <= rating)
            {
                g.setColour(gold);
                g.fillPath(star);
            }
            else if (i <= preview)
            {
                g.setColour(gold.withAlpha(0.55f));
                g.fillPath(star);
            }
            else
            {
                g.setColour(outline);
                g.strokePath(star, juce::PathStrokeType(1.1f, juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));
            }
        }
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        const int hovered = starIndexAt(e.position.x);
        if (hovered != preview)
        {
            preview = hovered;
            repaint();
        }
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        if (preview != 0)
        {
            preview = 0;
            repaint();
        }
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            if (onPopupMenu)
                onPopupMenu(trackPath);
            return;
        }

        if (e.mods.isLeftButtonDown())
        {
            const int n = starIndexAt(e.position.x);
            if (n > 0 && onRate)
                onRate(trackPath, rating == n ? 0 : n); // toggle D5
        }
    }

    juce::String trackPath;
    int rating { 0 };
    int preview { 0 };
    std::function<void(const juce::String&, int)> onRate;
};

class LibraryComponent::AutomixQueueView : public juce::Component,
                                           public juce::DragAndDropTarget
{
public:
    class DeleteButton : public juce::Component
    {
    public:
        std::function<void()> onClick;

        DeleteButton()
        {
            setMouseCursor(juce::MouseCursor::PointingHandCursor);
        }

        void mouseEnter(const juce::MouseEvent&) override { isHover = true; repaint(); }
        void mouseExit(const juce::MouseEvent&) override  { isHover = false; repaint(); }
        void mouseUp(const juce::MouseEvent&) override    { if (onClick) onClick(); }

        void paint(juce::Graphics& g) override
        {
            auto b = getLocalBounds().toFloat().reduced(2.0f);
            if (isHover)
            {
                g.setColour(juce::Colour::fromRGB(244, 63, 94).withAlpha(0.25f));
                g.fillEllipse(b);
            }
            g.setColour(isHover ? juce::Colour::fromRGB(244, 63, 94) : juce::Colour::fromRGB(110, 118, 135));
            auto centre = b.getCentre();
            float r = 3.2f;
            g.drawLine(centre.x - r, centre.y - r, centre.x + r, centre.y + r, 1.4f);
            g.drawLine(centre.x - r, centre.y + r, centre.x + r, centre.y - r, 1.4f);
        }

    private:
        bool isHover { false };
    };

    class RowItem : public juce::Component
    {
    public:
        RowItem(LibraryComponent& parentLibrary, int index, const TrackItem& item, bool isPlaying, bool isNext)
            : owner(parentLibrary), rowIndex(index), track(item), playing(isPlaying), next(isNext)
        {
            deleteBtn.onClick = [this]() {
                owner.deleteTrackFromAutomixQueue(rowIndex);
            };
            addAndMakeVisible(deleteBtn);
        }

        void mouseEnter(const juce::MouseEvent&) override { isHover = true; repaint(); }
        void mouseExit(const juce::MouseEvent&) override  { isHover = false; repaint(); }

        void mouseDown(const juce::MouseEvent& e) override
        {
            mouseDownPos = e.position;
            hasStartedDrag = false;
        }

        void mouseDrag(const juce::MouseEvent& e) override
        {
            if (!hasStartedDrag && e.getDistanceFromDragStart() > 4)
            {
                hasStartedDrag = true;
                if (auto* ddc = juce::DragAndDropContainer::findParentDragContainerFor(this))
                {
                    ddc->startDragging("automix_reorder:" + juce::String(rowIndex), this);
                }
            }
        }

        void mouseUp(const juce::MouseEvent&) override
        {
            hasStartedDrag = false;
        }

        void paint(juce::Graphics& g) override
        {
            auto itemRect = getLocalBounds().reduced(2, 1);

            // Alternating row background
            juce::Colour bg = (rowIndex % 2 == 0) ? juce::Colour::fromRGB(18, 20, 28) : juce::Colour::fromRGB(14, 16, 22);
            if (isHover)
                bg = bg.brighter(0.08f);
            g.setColour(bg);
            g.fillRoundedRectangle(itemRect.toFloat(), 3.0f);

            // Highlight playing or next track
            if (playing)
            {
                g.setColour(UiPalette::accent.withAlpha(0.18f));
                g.fillRoundedRectangle(itemRect.toFloat(), 3.0f);
                g.setColour(UiPalette::accent.withAlpha(0.6f));
                g.drawRoundedRectangle(itemRect.toFloat().reduced(0.5f), 3.0f, 1.2f);
            }
            else if (next)
            {
                g.setColour(UiPalette::accent.withAlpha(0.08f));
                g.fillRoundedRectangle(itemRect.toFloat(), 3.0f);
                g.setColour(UiPalette::accent.withAlpha(0.35f));
                g.drawRoundedRectangle(itemRect.toFloat().reduced(0.5f), 3.0f, 1.0f);
            }

            // Track number
            g.setColour(playing ? UiPalette::accentBright : juce::Colour::fromRGB(100, 108, 125));
            g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
            auto numArea = itemRect;
            g.drawText(juce::String(rowIndex + 1), numArea.removeFromLeft(20).reduced(2, 0), juce::Justification::centred, false);

            // Delete button on the right (20px reserved)
            numArea.removeFromRight(20);

            // P22: badge de stems (verde = ready, ámbar = processing; oculto si no hay)
            // Estado en vivo del servicio + cache: la cache no se guarda a tiempo
            // y el badge no aparecia mientras separaba.
            const auto badge = stemsBadgeFor (track);
            if (badge.visible)
            {
                auto stemsArea = numArea.removeFromRight(34).reduced(1, 6);
                const bool ready = badge.ready;
                g.setColour((ready ? juce::Colour::fromRGB(34, 197, 94) : juce::Colour::fromRGB(245, 158, 11)).withAlpha(0.14f));
                g.fillRoundedRectangle(stemsArea.toFloat(), 3.0f);
                g.setColour(ready ? juce::Colour::fromRGB(74, 222, 128) : juce::Colour::fromRGB(251, 191, 36));
                g.setFont(juce::FontOptions(7.5f, juce::Font::bold));
                juce::String badgeText = badge.text;
                if (! ready && badgeText.startsWith ("SEP "))
                    badgeText = badgeText.replace (" ", "");
                g.drawText (badgeText, stemsArea, juce::Justification::centred, false);
            }

            // BPM badge or status tag
            auto badgeArea = numArea.removeFromRight(36).reduced(1, 6);
            if (playing)
            {
                g.setColour(UiPalette::accent.withAlpha(0.2f));
                g.fillRoundedRectangle(badgeArea.toFloat(), 3.0f);
                g.setColour(juce::Colour::fromRGB(147, 197, 253));
                g.setFont(juce::FontOptions(8.0f, juce::Font::bold));
                g.drawText("ON AIR", badgeArea, juce::Justification::centred, false);
            }
            else if (next)
            {
                g.setColour(UiPalette::accent.withAlpha(0.12f));
                g.fillRoundedRectangle(badgeArea.toFloat(), 3.0f);
                g.setColour(UiPalette::accentBright);
                g.setFont(juce::FontOptions(8.0f, juce::Font::bold));
                g.drawText("NEXT", badgeArea, juce::Justification::centred, false);
            }
            else
            {
                g.setColour(UiPalette::accent.withAlpha(0.1f));
                g.fillRoundedRectangle(badgeArea.toFloat(), 3.0f);
                g.setColour(UiPalette::accentBright);
                g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
                g.drawText(formatBpm(track.bpm), badgeArea, juce::Justification::centred, false);
            }

            // Title + Artist
            auto textArea = numArea.reduced(4, 1);
            g.setColour(playing ? juce::Colour::fromRGB(224, 242, 254) : juce::Colours::white);
            g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
            g.drawText(track.title, textArea.removeFromTop(14), juce::Justification::centredLeft, true);

            g.setColour(juce::Colour::fromRGB(142, 149, 165));
            g.setFont(juce::FontOptions(9.0f));
            g.drawText(track.artist, textArea, juce::Justification::centredLeft, true);
        }

        void resized() override
        {
            auto r = getLocalBounds();
            deleteBtn.setBounds(r.removeFromRight(20).reduced(2, 8));
        }

    private:
        LibraryComponent& owner;
        int rowIndex;
        TrackItem track;
        bool playing { false };
        bool next { false };
        bool isHover { false };
        bool hasStartedDrag { false };
        juce::Point<float> mouseDownPos;
        DeleteButton deleteBtn;
    };

    class ListContentComponent : public juce::Component
    {
    public:
        ListContentComponent(AutomixQueueView& parent) : view(parent) {}

        void updateRows(LibraryComponent& libOwner)
        {
            rows.clear();
            int idx = 0;
            for (const auto& item : libOwner.automixQueue)
            {
                bool isPlaying = (libOwner.automixRunning && idx == libOwner.automixPlayingIndex);
                bool isNext = (libOwner.automixRunning && (
                    (libOwner.automixPlayingIndex == -1 && idx == 0) ||
                    (libOwner.automixPlayingIndex >= 0 && idx == libOwner.automixPlayingIndex + 1)
                ));
                auto r = std::make_unique<RowItem>(libOwner, idx, item, isPlaying, isNext);
                addAndMakeVisible(*r);
                rows.push_back(std::move(r));
                ++idx;
            }
            resized();
            repaint();
        }

        int calculateTotalHeight() const
        {
            return (int)rows.size() * 34;
        }

        void setInsertLine(int index)
        {
            if (insertLineIndex != index)
            {
                insertLineIndex = index;
                repaint();
            }
        }

        void paintOverChildren(juce::Graphics& g) override
        {
            if (insertLineIndex >= 0 && insertLineIndex <= (int)rows.size())
            {
                float y = (float)(insertLineIndex * 34);
                g.setColour(UiPalette::accentBright);
                g.drawLine(4.0f, y, (float)getWidth() - 4.0f, y, 2.0f);
                g.fillEllipse(2.0f, y - 3.0f, 6.0f, 6.0f);
            }
        }

        void resized() override
        {
            int y = 0;
            int w = getWidth();
            for (auto& row : rows)
            {
                row->setBounds(0, y, w, 34);
                y += 34;
            }
        }

    private:
        [[maybe_unused]] AutomixQueueView& view;
        std::vector<std::unique_ptr<RowItem>> rows;
        int insertLineIndex { -1 };
    };

    AutomixQueueView(LibraryComponent& parent)
        : owner(parent), contentComp(*this)
    {
        viewport.setViewedComponent(&contentComp, false);
        viewport.setScrollBarsShown(true, false);
        viewport.setScrollBarThickness(6);
        addAndMakeVisible(viewport);
    }

    void updateContent()
    {
        bool hasItems = !owner.automixQueue.empty();
        viewport.setVisible(hasItems);
        if (hasItems)
        {
            contentComp.updateRows(owner);
            int totalH = contentComp.calculateTotalHeight();
            contentComp.setSize(std::max(10, viewport.getWidth() - 6), totalH);
        }
        repaint();
    }

    void resized() override
    {
        viewport.setBounds(getLocalBounds().reduced(2));
        if (!owner.automixQueue.empty())
        {
            int totalH = contentComp.calculateTotalHeight();
            contentComp.setSize(std::max(10, viewport.getWidth() - 6), totalH);
        }
    }

    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        bool isHover = owner.automixDropHover || externalDropHover;
        g.setColour(isHover ? juce::Colour::fromRGB(37, 99, 235).withAlpha(0.12f) : juce::Colour::fromRGB(16, 18, 25));
        g.fillRoundedRectangle(bounds, 3.0f);

        g.setColour(isHover ? UiPalette::accent.withAlpha(0.6f) : juce::Colour::fromRGB(36, 42, 56));
        g.drawRoundedRectangle(bounds, 3.0f, isHover ? 2.0f : 1.0f);

        if (owner.automixQueue.empty())
        {
            // Empty state placeholder
            float iconCentreX = bounds.getCentreX();
            float totalBlockHeight = 94.0f;
            float contentTop = juce::jmax(bounds.getY() + 14.0f,
                                          bounds.getY() + (bounds.getHeight() - totalBlockHeight) * 0.45f);
            float iconCentreY = contentTop + 16.0f;

            g.setColour(juce::Colour::fromRGB(24, 28, 38));
            g.fillEllipse(iconCentreX - 16.0f, iconCentreY - 16.0f, 32.0f, 32.0f);
            LucideIcons::draw(g, LucideIcons::IconType::Music,
                              juce::Rectangle<float>(iconCentreX - 8.0f, iconCentreY - 8.0f, 16.0f, 16.0f),
                              juce::Colour::fromRGB(142, 149, 165), 1.6f);

            g.setColour(juce::Colour::fromRGB(203, 213, 225));
            g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
            g.drawText(LanguageManager::trUtf8("Arrastra canciones aquí", "Drop tracks here"),
                       (int)bounds.getX(), (int)(iconCentreY + 22.0f), (int)bounds.getWidth(), 18,
                       juce::Justification::centred, false);

            g.setColour(juce::Colour::fromRGB(100, 108, 125));
            g.setFont(juce::FontOptions(9.5f));
            g.drawText(LanguageManager::trUtf8("Usa Shift o Cmd+A para seleccionar\ny arrastrar varias pistas.",
                                               "Use Shift or Cmd+A to select\nand drag multiple tracks."),
                       (int)bounds.getX() + 8, (int)(iconCentreY + 42.0f), (int)bounds.getWidth() - 16, 30,
                       juce::Justification::centred, true);
        }
    }

    bool isInterestedInDragSource(const SourceDetails& details) override
    {
        return details.description.toString().startsWith("automix_reorder:") ||
               details.description.toString().isNotEmpty();
    }

    void itemDragEnter(const SourceDetails& details) override
    {
        itemDragMove(details);
    }

    void itemDragMove(const SourceDetails& details) override
    {
        if (details.description.toString().startsWith("automix_reorder:"))
        {
            auto posInContent = contentComp.getLocalPoint(this, details.localPosition);
            int idx = juce::jlimit(0, (int)owner.automixQueue.size(), (int)((posInContent.y + 17) / 34));
            contentComp.setInsertLine(idx);
            externalDropHover = false;
        }
        else
        {
            contentComp.setInsertLine(-1);
            if (!externalDropHover)
            {
                externalDropHover = true;
                repaint();
            }
        }
    }

    void itemDragExit(const SourceDetails&) override
    {
        contentComp.setInsertLine(-1);
        if (externalDropHover)
        {
            externalDropHover = false;
            repaint();
        }
    }

    void itemDropped(const SourceDetails& details) override
    {
        contentComp.setInsertLine(-1);
        externalDropHover = false;
        repaint();

        if (details.description.toString().startsWith("automix_reorder:"))
        {
            int fromIdx = details.description.toString().substring(16).getIntValue();
            auto posInContent = contentComp.getLocalPoint(this, details.localPosition);
            int toIdx = juce::jlimit(0, (int)owner.automixQueue.size() - 1, (int)((posInContent.y + 17) / 34));
            owner.reorderAutomixQueue(fromIdx, toIdx);
        }
        else
        {
            owner.handleAutomixDropTracks(details.description.toString());
        }
    }

private:
    LibraryComponent& owner;
    juce::Viewport viewport;
    ListContentComponent contentComp;
    bool externalDropHover { false };
};

class LibraryComponent::DownloadsEmptyOverlay : public juce::Component
{
public:
    DownloadsEmptyOverlay()
    {
        titleLabel.setFont(juce::FontOptions(13.5f, juce::Font::bold));
        titleLabel.setColour(juce::Label::textColourId, juce::Colours::white);
        titleLabel.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(titleLabel);

        descLabel.setFont(juce::FontOptions(11.5f, juce::Font::plain));
        descLabel.setColour(juce::Label::textColourId, juce::Colour::fromRGB(148, 163, 184));
        descLabel.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(descLabel);

        actionBtn.setFontSize(11.0f);
        actionBtn.setCornerRadius(3.0f);
        addAndMakeVisible(actionBtn);
    }

    void updateState(bool saveEnabled)
    {
        isSaveEnabled = saveEnabled;
        if (!isSaveEnabled)
        {
            titleLabel.setText(LanguageManager::trUtf8("Carpeta de Descargas vacía", "Downloads folder is empty"), juce::dontSendNotification);
            descLabel.setText(LanguageManager::trUtf8("Habilita el guardado de las descargas de audio en la configuración General para ver tus canciones.",
                                                      "Enable saving audio downloads in General settings to see your tracks."), juce::dontSendNotification);
            actionBtn.setIcon(LucideIcons::IconType::Settings, 13.0f);
            actionBtn.setText(LanguageManager::trUtf8("Abrir Configuración General", "Open General Settings"));
            actionBtn.setCustomColours(juce::Colour::fromRGB(22, 26, 35),
                                       UiPalette::accentBright,
                                       UiPalette::accentBright,
                                       juce::Colour::fromRGB(38, 43, 56));
            actionBtn.onClick = [this]() {
                if (onOpenSettings) onOpenSettings();
            };
        }
        else
        {
            titleLabel.setText(LanguageManager::trUtf8("Aún no tienes canciones descargadas", "No downloaded tracks yet"), juce::dontSendNotification);
            descLabel.setText(LanguageManager::trUtf8("Busca temas en la pestaña YouTube y pulsa Descargar para guardarlos en esta carpeta.",
                                                      "Search for tracks on the YouTube tab and click Download to save them to this folder."), juce::dontSendNotification);
            actionBtn.setIcon(LucideIcons::IconType::YouTube, 13.0f);
            actionBtn.setText(LanguageManager::trUtf8("Ir a YouTube", "Go to YouTube"));
            actionBtn.setCustomColours(juce::Colour::fromRGB(26, 20, 24),
                                       juce::Colour::fromRGB(239, 68, 68),
                                       juce::Colour::fromRGB(239, 68, 68),
                                       juce::Colour::fromRGB(48, 30, 36));
            actionBtn.onClick = [this]() {
                if (onGoToYouTube) onGoToYouTube();
            };
        }
        resized();
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        g.fillAll(juce::Colour::fromRGB(12, 13, 18));

        // Circular badge for icon
        float centreX = bounds.getCentreX();
        float startY = juce::jmax(10.0f, bounds.getCentreY() - 80.0f);
        auto badgeRect = juce::Rectangle<float>(centreX - 24.0f, startY, 48.0f, 48.0f);

        if (!isSaveEnabled)
        {
            g.setColour(UiPalette::accent.withAlpha(0.12f));
            g.fillRoundedRectangle(badgeRect, 3.0f);
            g.setColour(UiPalette::accent.withAlpha(0.35f));
            g.drawRoundedRectangle(badgeRect, 3.0f, 1.2f);
            LucideIcons::draw(g, LucideIcons::IconType::Download, badgeRect.reduced(13.0f), UiPalette::accentBright, 1.8f);
        }
        else
        {
            g.setColour(juce::Colour::fromRGB(16, 185, 129).withAlpha(0.12f));
            g.fillRoundedRectangle(badgeRect, 3.0f);
            g.setColour(juce::Colour::fromRGB(16, 185, 129).withAlpha(0.35f));
            g.drawRoundedRectangle(badgeRect, 3.0f, 1.2f);
            LucideIcons::draw(g, LucideIcons::IconType::Download, badgeRect.reduced(13.0f), juce::Colour::fromRGB(52, 211, 153), 1.8f);
        }
    }

    void resized() override
    {
        auto bounds = getLocalBounds();
        int centreX = bounds.getCentreX();
        int startY = juce::jmax(10, bounds.getCentreY() - 80);

        int y = startY + 56;
        titleLabel.setBounds(centreX - 250, y, 500, 22);
        y += 24;
        descLabel.setBounds(centreX - 260, y, 520, 20);
        y += 28;
        actionBtn.setBounds(centreX - 110, y, 220, 30);
    }

    std::function<void()> onOpenSettings;
    std::function<void()> onGoToYouTube;

private:
    juce::Label titleLabel;
    juce::Label descLabel;
    DjButton actionBtn;
    bool isSaveEnabled { false };
};

class LibraryComponent::BackgroundBpmScanner : public juce::Thread
{
public:
    // F8: además de BPM/key/duración, el scanner publica la firma de estructura
    // (F0) y sus secciones para pintar el icono de la fila.
    using ReadyCallback = std::function<void(const juce::File&, double, const juce::String&, double,
                                             juce::String, std::vector<TrackSection>)>;

    BackgroundBpmScanner(juce::AudioFormatManager& fm, ReadyCallback onAnalysisReady)
        : juce::Thread("AudioBackgroundScanner"), formatManager(fm), callback(std::move(onAnalysisReady))
    {
    }

    ~BackgroundBpmScanner() override
    {
        signalThreadShouldExit();
        notify();
        stopThread(2000);
    }

    void queueTrack(const juce::File& file)
    {
        {
            const juce::ScopedLock sl(queueLock);
            if (std::find(pendingFiles.begin(), pendingFiles.end(), file) == pendingFiles.end())
                pendingFiles.push_back(file);
        }
        notify();
        if (!isThreadRunning())
            startThread(juce::Thread::Priority::low);
    }

    void clearQueue()
    {
        const juce::ScopedLock sl(queueLock);
        pendingFiles.clear();
    }

    void run() override
    {
        while (!threadShouldExit())
        {
            juce::File nextFile;
            {
                const juce::ScopedLock sl(queueLock);
                if (pendingFiles.empty())
                {
                    wait(500);
                    if (pendingFiles.empty() || threadShouldExit())
                        break;
                }
                if (threadShouldExit()) break;
                nextFile = pendingFiles.front();
                pendingFiles.erase(pendingFiles.begin());
            }

            if (nextFile.existsAsFile() && !threadShouldExit())
            {
                std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(nextFile));
                if (reader != nullptr && !threadShouldExit())
                {
                    // Fix duración (#22): el reader ya está abierto — medir la
                    // duración acá y persistirla junto al BPM/key. Antes la
                    // columna quedaba en «--:--» para siempre.
                    const double duration = (reader->lengthInSamples > 0 && reader->sampleRate > 0)
                                                ? (double) reader->lengthInSamples / reader->sampleRate
                                                : 0.0;

                    CachedTrackMetadata cachedMeta;
                    const bool haveCache = LibraryCacheManager::getInstance().getTrack(nextFile, cachedMeta);

                    auto beatRes = BeatDetector::analyze(reader.get(), &nextFile);
                    const double detectedBpm = (beatRes.bpm >= 40.0 && beatRes.bpm <= 250.0) ? beatRes.bpm : 0.0;

                    // F8: con el escaneo de estructura toda la biblioteca pasa
                    // por este hilo; no repetir la detección de tono si la
                    // caché ya tiene key válida.
                    juce::String detectedKey;
                    const bool keyMissing = ! haveCache || cachedMeta.key.isEmpty()
                                         || cachedMeta.key == "--";
                    if (keyMissing && !threadShouldExit())
                    {
                        auto keyRes = KeyDetector::analyze(reader.get(), 45.0);
                        detectedKey = (keyRes.formattedKey.isNotEmpty() && keyRes.formattedKey != "--")
                                      ? keyRes.formattedKey
                                      : keyRes.camelot;
                    }

                    // F8: si la pista aún no tiene secciones válidas en cache,
                    // correr SectionAnalyzer en este mismo worker de prioridad
                    // baja. La firma alimenta el orden «ESTRUCTURA».
                    juce::String structure;
                    std::vector<TrackSection> sections;
                    if (!threadShouldExit())
                    {
                        const bool cachedSections = haveCache
                            && cachedMeta.sectionsVersion == SectionAnalyzer::version
                            && validTrackSections(cachedMeta.sections, duration);
                        if (cachedSections)
                        {
                            sections = cachedMeta.sections;
                            structure = cachedMeta.structureSignature.isNotEmpty()
                                            ? cachedMeta.structureSignature
                                            : sectionStructureSignature(sections);
                        }
                        else if (detectedBpm > 0.0)
                        {
                            sections = SectionAnalyzer::analyze(reader.get(), detectedBpm, beatRes.offset,
                                                                [this] { return threadShouldExit(); });
                            if (!sections.empty() && !threadShouldExit())
                            {
                                LibraryCacheManager::getInstance().updateSections(
                                    nextFile, sections, detectedBpm, beatRes.offset);
                                structure = sectionStructureSignature(sections);
                            }
                            else
                            {
                                sections.clear();
                            }
                        }
                    }

                    // Silencio inicial/final + ReplayGain 2 en un solo recorrido del audio,
                    // solo si la cache no tiene esta version del analisis.
                    if (!threadShouldExit()
                        && (!haveCache || cachedMeta.audioMetaVersion != LibraryCacheManager::audioMetaAlgoVersion))
                    {
                        const auto am = AudioMeta::analyze(*reader);
                        if (nextFile.existsAsFile())
                            LibraryCacheManager::getInstance().updateSilenceAndGain(
                                nextFile, am.silenceStart, am.silenceEnd, am.gainDb, am.gainValid);
                    }

                    if (callback && !threadShouldExit())
                    {
                        LibraryCacheManager::getInstance().updateBpmAndKey(nextFile, detectedBpm, detectedKey, duration);

                        juce::MessageManager::callAsync([cb = callback, f = nextFile, bpm = detectedBpm,
                                                         key = detectedKey, dur = duration,
                                                         sig = structure, secs = std::move(sections)]() {
                            cb(f, bpm, key, dur, sig, secs);
                        });
                    }
                }
            }

            wait(40);
        }
    }

private:
    juce::AudioFormatManager& formatManager;
    ReadyCallback callback;
    juce::CriticalSection queueLock;
    std::vector<juce::File> pendingFiles;
};

LibraryComponent::LibraryComponent(juce::AudioFormatManager& fm)
    : formatManager(fm)
{
    bpmScanner = std::make_unique<BackgroundBpmScanner>(formatManager, [this](const juce::File& file, double bpm, const juce::String& key, double duration, juce::String signature, std::vector<TrackSection> sections) {
        updateTrackBpmAndKey(file, bpm, key, duration);
        if (signature.isNotEmpty() || ! sections.empty())
            updateTrackStructure(file, signature, sections);
    });

    folderScanner = std::make_unique<AsyncFolderScanner>(formatManager);
    folderScanner->onTracksDiscovered = [this](const std::vector<TrackItem>& batch, uint64_t /*scanId*/) {
        for (auto item : batch)
        {
            auto path = item.file.getFullPathName();
            if (knownTrackPaths.find(path) == knownTrackPaths.end())
            {
                knownTrackPaths.insert(path);
                item.id = juce::String(allTracks.size() + 1);
                allTracks.push_back(item);

                if ((item.bpm <= 0.0 || item.key == "--" || item.key.isEmpty() || item.sections.empty())
                    && !item.isDemo)
                {
                    if (bpmScanner != nullptr)
                        bpmScanner->queueTrack(item.file);
                }
            }
        }
        applySorting();
        filterTracks(searchBox.getText());
        folderTree.updateTree(allTracks);
        updateSyncStatus((int)filteredTracks.size(), true);
    };

    folderScanner->onProgress = [this](int totalFound, const juce::String& currentFolderName, uint64_t /*scanId*/) {
        updateSyncStatus(totalFound, true, currentFolderName);
    };

    folderScanner->onScanFinished = [this](int /*totalFound*/, uint64_t /*scanId*/) {
        isFolderSyncing = false;
        applySorting();
        filterTracks(searchBox.getText());
        folderTree.updateTree(allTracks);
        updateSyncStatus((int)filteredTracks.size(), false);
        startNextRestoreFolder();
    };

    // 1. Far-Left Vertical Icon Rail
    auto setupRailIcon = [this](DjButton& btn, LucideIcons::IconType iconType, juce::Colour col, bool active) {
        btn.setIcon(iconType, 16.0f);
        btn.setCornerRadius(3.0f);
        btn.setCustomColours(active ? UiPalette::accent.withAlpha(0.2f) : juce::Colour::fromRGB(18, 20, 26),
                             col,
                             col,
                             active ? UiPalette::accent.withAlpha(0.4f) : juce::Colour::fromRGB(30, 34, 44));
        addAndMakeVisible(btn);
    };
    setupRailIcon(railLocalBtn, LucideIcons::IconType::Music, UiPalette::accentBright, true); // Active music
    setupRailIcon(railUsbBtn, LucideIcons::IconType::Usb, juce::Colour::fromRGB(52, 211, 153), false); // USB Library
    setupRailIcon(railAiBtn, LucideIcons::IconType::Sparkles, juce::Colour::fromRGB(192, 132, 252), false); // AI Smart Match
    setupRailIcon(railYtBtn, LucideIcons::IconType::YouTube, juce::Colour::fromRGB(239, 68, 68), false); // YouTube
    setupRailIcon(railScBtn, LucideIcons::IconType::SoundCloud, juce::Colour::fromRGB(255, 85, 0), false); // SoundCloud

    railLocalBtn.onClick = [this]() { setLibraryMode(LibraryMode::Local); };
    railUsbBtn.onClick = [this]() { setLibraryMode(LibraryMode::USB); };
    railAiBtn.onClick = [this]() { setLibraryMode(LibraryMode::AIMatch); };
    railYtBtn.onClick = [this]() { setLibraryMode(LibraryMode::YouTube); };
    railScBtn.onClick = [this]() { setLibraryMode(LibraryMode::SoundCloud); };

    // USB View
    usbView = std::make_unique<UsbLibraryView>(formatManager);
    usbView->onLoadTrack = [this](int deckIndex, const juce::File& file) {
        if (onLoadTrack)
            onLoadTrack(deckIndex, file);
    };
    addChildComponent(*usbView);

    // YouTube View
    youtubeView = std::make_unique<YouTubeLibraryView>();
    youtubeView->onLoadTrack = [this](int deckIndex, const YouTubeSearchResult& video) {
        if (onLoadYouTubeTrack)
            onLoadYouTubeTrack(deckIndex, video);
    };
    youtubeView->onPrefetchResult = [this](const YouTubeSearchResult& video) {
        if (onPrefetchYouTubeTrack)
            onPrefetchYouTubeTrack(video);
    };
    youtubeView->onOpenSettings = [this]() {
        if (onOpenSettings) onOpenSettings(5);
    };
    addChildComponent(*youtubeView);

    // AI Match View
    aiMatchView = std::make_unique<AIMatchView>();
    aiMatchView->onLoadLocalTrack = [this](const juce::File& file, int targetDeck) {
        if (onLoadTrack)
            onLoadTrack(targetDeck, file);
    };
    aiMatchView->onSearchYouTube = [this](const juce::String& query, int /*targetDeck*/) {
        setLibraryMode(LibraryMode::YouTube);
        if (youtubeView)
            youtubeView->performSearch(query);
    };
    aiMatchView->onOpenSettings = [this]() {
        if (onOpenSettings) onOpenSettings(6);
    };
    addChildComponent(*aiMatchView);

    // SoundCloud View
    soundcloudView = std::make_unique<SoundCloudLibraryView>();
    soundcloudView->onLoadTrack = [this](int deckIndex, const juce::File& file, const juce::String&, const juce::String&) {
        if (onLoadTrack)
            onLoadTrack(deckIndex, file);
    };
    addChildComponent(*soundcloudView);

    // 2. "Mis Archivos" Hierarchical Folder Tree
    folderTree.onSelectFolder = [this](const juce::String& folderPath) {
        currentSelectedFolder = folderPath;
        filterTracks(searchBox.getText());
        updateDownloadsEmptyState();
    };
    folderTree.onAddFolder = [this]() {
        importFolder();
    };
    folderTree.onUnsyncFolder = [this](const juce::String& folderPath) {
        unsyncFolder(folderPath);
    };
    // P26: precálculo 4-stem de la carpeta (recursivo vía subtree lógico).
    // "Todas las Pistas" es la biblioteca entera.
    folderTree.onPrecalcFolder = [this](const juce::String& folderPath) {
        std::vector<juce::File> files;
        for (const auto& t : allTracks)
        {
            const bool inFolder = (folderPath == "Todas las Pistas")
                || t.folder == folderPath || t.folder.startsWith(folderPath + " / ")
                || t.rootFolderPath == folderPath;
            if (inFolder)
                files.push_back(t.file);
        }
        StemSeparationService::getInstance().enqueueBatchAsync(files,
            [](int enqueued) {
                juce::AlertWindow::showMessageBoxAsync(
                    juce::MessageBoxIconType::InfoIcon,
                    LanguageManager::trUtf8("Separación de stems", "Stem separation"),
                    enqueued > 0
                        ? juce::String(LanguageManager::trUtf8("Encoladas para separar 4 stems: ", "Queued for 4-stem separation: ")) + juce::String(enqueued)
                        : LanguageManager::trUtf8("No hay pistas pendientes en esta carpeta (ya separadas, en cola o superan el límite de 15 minutos).",
                                                  "No pending tracks in this folder (already separated, queued, or over the 15-minute limit)."));
            });
    };
    folderTree.onCreatePlaylist = [this]() {
        showPlaylistNameDialog(LanguageManager::trUtf8("Nueva playlist", "New playlist"), {},
            [this](const juce::String& name) {
                if (PlaylistStore::getInstance().createPlaylist(name))
                    refreshPlaylists();
            });
    };
    folderTree.onRenamePlaylist = [this](const juce::String& playlistId) {
        auto playlists = PlaylistStore::getInstance().getPlaylists();
        for (const auto& pl : playlists)
        {
            if (pl.id != playlistId)
                continue;
            showPlaylistNameDialog(LanguageManager::trUtf8("Renombrar playlist", "Rename playlist"), pl.name,
                [this, playlistId](const juce::String& name) {
                    if (PlaylistStore::getInstance().renamePlaylist(playlistId, name))
                        refreshPlaylists();
                });
            break;
        }
    };
    folderTree.onDeletePlaylist = [this](const juce::String& playlistId) {
        juce::String plName;
        auto playlists = PlaylistStore::getInstance().getPlaylists();
        for (const auto& pl : playlists)
        {
            if (pl.id == playlistId)
            {
                plName = pl.name;
                break;
            }
        }
        if (plName.isEmpty())
            return;

        auto message = LanguageManager::trUtf8("¿Eliminar la playlist '", "Delete playlist '")
                     + plName + LanguageManager::trUtf8("'? Las pistas no se borran del disco.", "'? Tracks are not deleted from disk.");
        auto* alert = new juce::AlertWindow(LanguageManager::trUtf8("Eliminar playlist", "Delete playlist"),
                                            message, juce::MessageBoxIconType::QuestionIcon, this);
        alert->addButton(LanguageManager::trUtf8("Eliminar", "Delete"), 1);
        alert->addButton(LanguageManager::trUtf8("Cancelar", "Cancel"), 0,
                         juce::KeyPress(juce::KeyPress::escapeKey));
        alert->enterModalState(true,
            juce::ModalCallbackFunction::create(
                [safe = juce::Component::SafePointer<LibraryComponent>(this), playlistId](int result) {
                    if (safe != nullptr && result == 1)
                    {
                        PlaylistStore::getInstance().deletePlaylist(playlistId);
                        safe->refreshPlaylists();
                        if (safe->isPlaylistView() && safe->currentPlaylistId() == playlistId)
                        {
                            safe->currentSelectedFolder = "Todas las Pistas";
                            safe->folderTree.setSelectedFolder("Todas las Pistas");
                            safe->filterTracks(safe->searchBox.getText());
                        }
                    }
                }),
            true);
    };
    addAndMakeVisible(folderTree);

    // P83: grip del borde derecho del árbol (ancho persistente en settings.json)
    folderTreeWidth = readFolderTreeWidthSetting();
    treeEdgeGrip.onMouseDown = [this](const juce::MouseEvent& e) {
        treeDragStartWidth = folderTreeWidth;
        treeDragStartX = e.getScreenX();
    };
    treeEdgeGrip.onMouseDrag = [this](const juce::MouseEvent& e) {
        const int newWidth = juce::jlimit(160, 420, treeDragStartWidth + (e.getScreenX() - treeDragStartX));
        if (newWidth != folderTreeWidth)
        {
            folderTreeWidth = newWidth;
            resized();
        }
    };
    treeEdgeGrip.onMouseUp = [this](const juce::MouseEvent&) {
        saveTreeWidthSetting();
    };
    addAndMakeVisible(treeEdgeGrip);

    refreshPlaylists();
    folderTree.onTracksDroppedIntoPlaylist = [this](const juce::String& playlistId, const juce::StringArray& paths) {
        auto& plStore = PlaylistStore::getInstance();
        for (const auto& p : paths)
            plStore.addTrack(playlistId, p.trim());
        refreshPlaylists();
        if (isPlaylistView() && currentPlaylistId() == playlistId)
            filterTracks(searchBox.getText());
    };

    // 3. Center Table Area Header
    tableHeaderTitle.setText(LanguageManager::trUtf8("Todas las Pistas", "All Tracks") + "  0 " + LanguageManager::trUtf8("Canciones", "Tracks"), juce::dontSendNotification);
    tableHeaderTitle.setFont(juce::FontOptions(12.5f, juce::Font::bold));
    tableHeaderTitle.setColour(juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible(tableHeaderTitle);

    searchBox.setTextToShowWhenEmpty("Explora Mis Archivos...", juce::Colour::fromRGB(100, 108, 125));
    searchBox.setColour(juce::TextEditor::backgroundColourId, juce::Colour::fromRGB(16, 18, 24));
    searchBox.setColour(juce::TextEditor::textColourId, juce::Colours::white);
    searchBox.setColour(juce::TextEditor::outlineColourId, juce::Colour::fromRGB(36, 40, 54));
    searchBox.onTextChange = [this]() {
        const auto q = searchBox.getText().trim();
        if (q.startsWithIgnoreCase ("!reanalizar"))
        {
            // Orden del buscador: reanalizar las pistas que cumplan el filtro que
            // sigue a la orden (si no hay filtro, las de la carpeta/vista actual).
            filterTracks (q.substring (11).trim());
            reanalyseFilteredTracks();
            return;
        }
        filterTracks(searchBox.getText());
    };
    addAndMakeVisible(searchBox);

    addBtn.setIcon(LucideIcons::IconType::FolderPlus, 13.0f);
    addBtn.setText(juce::String::fromUTF8("Añadir"));
    addBtn.setFontSize(11.0f);
    addBtn.setCornerRadius(3.0f);
    addBtn.setCustomColours(juce::Colour::fromRGB(22, 26, 35),
                            UiPalette::accentBright,
                            UiPalette::accentBright,
                            juce::Colour::fromRGB(38, 43, 56));
    addBtn.onClick = [this]() { importFiles(); };
    addBtn.setTooltip(LanguageManager::trUtf8("Importa archivos o carpetas a la biblioteca", "Import files or folders into the library"));
    addAndMakeVisible(addBtn);

    // Fase 10: selector de columnas visibles de la tabla.
    columnsBtn.setIcon(LucideIcons::IconType::Sliders, 13.0f);
    columnsBtn.setText(juce::String::fromUTF8("COLUMNAS"));
    columnsBtn.setFontSize(11.0f);
    columnsBtn.setCornerRadius(3.0f);
    columnsBtn.setCustomColours(juce::Colour::fromRGB(22, 26, 35),
                                UiPalette::accentBright,
                                UiPalette::accentBright,
                                juce::Colour::fromRGB(38, 43, 56));
    columnsBtn.onClick = [this]() { showColumnChooser(); };
    columnsBtn.setTooltip(LanguageManager::trUtf8("Elige qué columnas mostrar", "Choose which columns to show"));
    addAndMakeVisible(columnsBtn);

    // Setup Table Columns
    table.setModel(this);
    table.setColour(juce::TableListBox::backgroundColourId, juce::Colour::fromRGB(12, 13, 18));

    // Solo el header recibe el LF: aplicarlo a `table` cambiaría el dibujo de las
    // estrellas y de los botones 1/2 de CARGAR (CA7).
    headerLookAndFeel = std::make_unique<DjLookAndFeel>();
    table.getHeader().setLookAndFeel(headerLookAndFeel.get());

    // D9: ninguna columna incluye el flag `draggable` (no existe `notDraggable`
    // en la enum de JUCE 8; se omite el bit).
    const int fixedFlags = juce::TableHeaderComponent::visible
                         | juce::TableHeaderComponent::resizable
                         | juce::TableHeaderComponent::appearsOnColumnMenu;
    const int sortableFlags = juce::TableHeaderComponent::visible
                            | juce::TableHeaderComponent::resizable
                            | juce::TableHeaderComponent::sortable
                            | juce::TableHeaderComponent::appearsOnColumnMenu;

    table.getHeader().addColumn("#", 1, 38, 28, 55, fixedFlags);
    table.getHeader().addColumn("", 2, 34, 28, 45, fixedFlags);
    table.getHeader().addColumn(juce::String::fromUTF8("TÍTULO"), 3, 200, 100, 900, sortableFlags);
    table.getHeader().addColumn(juce::String::fromUTF8("ARTISTA"), 4, 140, 80, 600, sortableFlags);
    table.getHeader().addColumn(juce::String::fromUTF8("ÁLBUM"), 5, 130, 70, 500, sortableFlags);
    table.getHeader().addColumn(juce::String::fromUTF8("DURACIÓN"), 6, 68, 50, 130, sortableFlags);
    table.getHeader().addColumn("BPM", 7, 62, 48, 120, sortableFlags);
    table.getHeader().addColumn("KEY", 8, 76, 55, 130, sortableFlags);
    table.getHeader().addColumn(juce::String::fromUTF8("VALORACIÓN"), 9, 104, 84, 160, sortableFlags);
    // F8: columna ordenable que agrupa por firma de estructura (F0).
    table.getHeader().addColumn(juce::String::fromUTF8("ESTRUCTURA"), 11, 92, 70, 140, sortableFlags);
    table.getHeader().addColumn(juce::String::fromUTF8("CARGAR"), 10, 74, 68, 110, fixedFlags);
    table.getHeader().setColour(juce::TableHeaderComponent::backgroundColourId, juce::Colour::fromRGB(16, 18, 24));
    table.getHeader().setColour(juce::TableHeaderComponent::textColourId, juce::Colour::fromRGB(142, 149, 165));

    table.getHeader().addMouseListener(this, false);
    table.getHeader().addListener(this);
    suppressLayoutSave = true;
    restoreColumnLayout();
    suppressLayoutSave = false;
    table.setRowHeight(34);
    table.setMultipleSelectionEnabled(true);
    addAndMakeVisible(table);

    // Overlay para estado vacío de Descargas
    downloadsEmptyOverlay = std::make_unique<DownloadsEmptyOverlay>();
    downloadsEmptyOverlay->onOpenSettings = [this]() {
        if (onOpenSettings) onOpenSettings(0);
    };
    downloadsEmptyOverlay->onGoToYouTube = [this]() {
        setLibraryMode(LibraryMode::YouTube);
    };
    downloadsEmptyOverlay->setVisible(false);
    addChildComponent(*downloadsEmptyOverlay);

    // 4. Right Automix Panel
    automixHeader.setIcon(LucideIcons::IconType::Sparkles, 14.0f);
    automixHeader.setText("Automix");
    automixHeader.setTooltip(LanguageManager::trUtf8("Panel de Automix: mezcla automática de la cola", "Automix panel: automatic queue mixing"));
    automixHeader.setFontSize(12.5f);
    automixHeader.setInterceptsMouseClicks(false, false);
    automixHeader.setCustomColours(juce::Colours::transparentBlack,
                                   UiPalette::accentBright,
                                   UiPalette::accentBright,
                                   juce::Colours::transparentBlack);
    addAndMakeVisible(automixHeader);

    startAutomixBtn.setIcon(LucideIcons::IconType::Sparkles, 12.0f);
    startAutomixBtn.setText("Comenzar Automix");
    startAutomixBtn.setTooltip(LanguageManager::trUtf8("Inicia o detiene la mezcla automática de la cola", "Start or stop automatic queue mixing"));
    startAutomixBtn.setFontSize(11.0f);
    startAutomixBtn.setCornerRadius(3.0f);
    startAutomixBtn.setCustomColours(juce::Colour::fromRGB(22, 25, 34),
                                     juce::Colour::fromRGB(142, 149, 165),
                                     juce::Colour::fromRGB(142, 149, 165),
                                     juce::Colour::fromRGB(38, 43, 56));
    startAutomixBtn.onClick = [this]() {
        if (automixRunning)
        {
            if (onStopAutomix) onStopAutomix();
        }
        else if (!automixQueue.empty() && onStartAutomix)
        {
            onStartAutomix(automixQueue);
        }
    };
    addAndMakeVisible(startAutomixBtn);

    smartAutomixBtn.setIcon(LucideIcons::IconType::Zap, 12.0f);
    smartAutomixBtn.setFontSize(11.0f);
    smartAutomixBtn.setCornerRadius(3.0f);
    smartAutomixBtn.setCustomColours(juce::Colour::fromRGB(22, 25, 34),
                                     juce::Colour::fromRGB(142, 149, 165),
                                     juce::Colour::fromRGB(142, 149, 165),
                                     juce::Colour::fromRGB(38, 43, 56));
    smartAutomixBtn.onClick = [this]() {
        if (!smartBusy && onSmartAutomix)
            onSmartAutomix();
    };
    addAndMakeVisible(smartAutomixBtn);
    smartAutomixBtn.setTooltip(LanguageManager::trUtf8("Ordena la cola con IA y mezcla automáticamente", "AI-orders the queue and mixes automatically"));

    clearQueueBtn.setIcon(LucideIcons::IconType::Minus, 10.0f);
    clearQueueBtn.setTooltip(LanguageManager::trUtf8("Vacía la cola de reproducción", "Empty the playback queue"));
    clearQueueBtn.setCornerRadius(3.0f);
    clearQueueBtn.setCustomColours(juce::Colours::transparentBlack,
                                   juce::Colour::fromRGB(100, 108, 125),
                                   juce::Colour::fromRGB(244, 63, 94),
                                   juce::Colours::transparentBlack);
    clearQueueBtn.onClick = [this]() {
        if (!automixRunning)
            clearAutomixQueue();
    };
    addAndMakeVisible(clearQueueBtn);

    queueTitle.setText(juce::String::fromUTF8("COLA DE REPRODUCCIÓN"), juce::dontSendNotification);
    queueTitle.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    queueTitle.setColour(juce::Label::textColourId, juce::Colour::fromRGB(100, 108, 125));
    addAndMakeVisible(queueTitle);

    automixQueueView = std::make_unique<AutomixQueueView>(*this);
    addAndMakeVisible(*automixQueueView);

    // P92: grip + pestaña del panel Automix (ocultar/mostrar y ancho persistente)
    automixPanelWidth = readAutomixPanelWidthSetting();
    automixPanelHidden = readAutomixPanelHiddenSetting();
    automixEdgeGrip.onMouseDown = [this](const juce::MouseEvent& e) {
        automixDragStartWidth = automixPanelWidth;
        automixDragStartX = e.getScreenX();
    };
    automixEdgeGrip.onMouseDrag = [this](const juce::MouseEvent& e) {
        // El panel está a la derecha: arrastrar hacia la izquierda lo ensancha.
        const int desired = automixDragStartWidth - (e.getScreenX() - automixDragStartX);
        if (desired <= 150)
        {
            if (!automixPanelHidden)
            {
                automixPanelHidden = true;
                updateAutomixPanelWidgets();
                resized();
            }
            return;
        }
        if (automixPanelHidden)
        {
            automixPanelHidden = false;
            updateAutomixPanelWidgets();
        }
        const int newWidth = juce::jlimit(180, 420, desired);
        if (newWidth != automixPanelWidth)
        {
            automixPanelWidth = newWidth;
            resized();
        }
    };
    automixEdgeGrip.onMouseUp = [this](const juce::MouseEvent&) {
        saveAutomixPanelSetting();
    };
    addAndMakeVisible(automixEdgeGrip);

    automixToggleBtn.setCornerRadius(3.0f);
    automixToggleBtn.setCustomColours(juce::Colour::fromRGB(22, 25, 34),
                                      juce::Colour::fromRGB(142, 149, 165),
                                      juce::Colour::fromRGB(142, 149, 165),
                                      juce::Colour::fromRGB(38, 43, 56));
    automixToggleBtn.onClick = [this]() { toggleAutomixPanel(); };
    automixToggleBtn.setTooltip(LanguageManager::trUtf8("Oculta o muestra el panel Automix",
                                                        "Hide or show the Automix panel"));
    addAndMakeVisible(automixToggleBtn);

    setWantsKeyboardFocus(true);

    // Escaneo inicial de la carpeta de Descargas persistentes
    scanDownloadsFolder();

    // Carpetas importadas por el usuario: se vuelven a escanear al arrancar,
    // pero cuando el componente ya esta montado (arrancarlo dentro del
    // constructor tumbaba la app).
    restoreFolders = readLibraryFoldersSetting();
    if (! restoreFolders.isEmpty())
    {
        juce::Timer::callAfterDelay (300, [safe = juce::Component::SafePointer<LibraryComponent> (this)]()
        {
            if (safe != nullptr)
                safe->startNextRestoreFolder();
        });
    }

    // Listener para registrar inmediatamente nuevas canciones descargadas de YouTube
    YouTubeAudioDownloader::getInstance().onTrackSavedToDownloads = [this](const juce::File& file, const juce::String& /*id*/, const juce::String& /*title*/, const juce::String& /*artist*/) {
        auto dlFolder = YouTubeService::getDownloadsFolder();
        addTrack(file, "Descargas", dlFolder.getFullPathName(), false);
        folderTree.updateTree(allTracks);
        filterTracks(searchBox.getText());
    };

    filteredTracks = allTracks;
    folderTree.updateTree(allTracks);
    table.updateContent();

    LanguageManager::getInstance().addListener(this);
    refreshLanguage();

    setLibraryMode(LibraryMode::Local);

    // Polling permanente del estado de stems (badge SEP/STEMS) y de eventos
    // puntuales que marcan tableNeedsRepaint.
    startTimer(1000);
}

LibraryComponent::~LibraryComponent()
{
    stopTimer();
    table.getHeader().removeMouseListener(this);
    table.getHeader().removeListener(this);
    layoutSaveTimer.stopTimer();
    saveColumnLayout();

    if (folderScanner != nullptr)
        folderScanner->cancelScan();

    if (bpmScanner != nullptr)
    {
        bpmScanner->clearQueue();
        bpmScanner->signalThreadShouldExit();
        bpmScanner->notify();
        bpmScanner->stopThread(2000);
        bpmScanner.reset();
    }
    LanguageManager::getInstance().removeListener(this);
}

void LibraryComponent::saveColumnLayout()
{
    auto file = AudioEngine::getSettingsFile();
    const bool existed = file.existsAsFile();
    juce::var json;
    if (existed)
        json = juce::JSON::parse(file);

    if (existed && ! json.isObject())
    {
        juce::Logger::writeToLog("DiscNativePro: settings.json invalido; no se guardo libraryColumnLayout");
        return;
    }
    if (! json.isObject())
        json = juce::var(new juce::DynamicObject());

    json.getDynamicObject()->setProperty("libraryColumnLayout", table.getHeader().toString());
    file.replaceWithText(juce::JSON::toString(json));
}

void LibraryComponent::restoreColumnLayout()
{
    auto file = AudioEngine::getSettingsFile();
    if (! file.existsAsFile())
        return;

    const auto json = juce::JSON::parse(file);
    if (! json.isObject() || ! json.hasProperty("libraryColumnLayout"))
        return;

    const auto layout = json["libraryColumnLayout"].toString();
    if (layout.isEmpty())
        return;

    auto doc = juce::XmlDocument::parse(layout);
    if (doc == nullptr || doc->getTagName() != "TABLELAYOUT")
    {
        juce::Logger::writeToLog("DiscNativePro: libraryColumnLayout descartado (formato invalido)");
        return;
    }

    // Valores de la spec §2.4 + F8, por id (1..11). El id 11 (ESTRUCTURA)
    // se muestra antes de CARGAR (id 10), así que la validación es por
    // pertenencia de ids, no por orden.
    static constexpr int limits[11][2] = {
        { 28, 55 }, { 28, 45 }, { 100, 900 }, { 80, 600 }, { 70, 500 },
        { 50, 130 }, { 48, 120 }, { 55, 130 }, { 84, 160 }, { 68, 110 },
        { 70, 140 }
    };

    bool seen[12] = {};
    int columnCount = 0;
    int visibleCount = 0;
    for (auto* col : doc->getChildIterator())
    {
        const int id = col->getIntAttribute("id");
        const int width = col->getIntAttribute("width");
        if (col->getTagName() != "COLUMN" || id < 1 || id > 11 || seen[id]
            || width < limits[id - 1][0] || width > limits[id - 1][1])
            return;
        if (col->getBoolAttribute("visible", true))
            ++visibleCount;
        seen[id] = true;
        ++columnCount;
    }
    // Layouts antiguos (10 columnas, sin F8) y nuevos (11) son válidos.
    if (columnCount != 10 && columnCount != 11)
        return;
    for (int id = 1; id <= columnCount; ++id)
        if (! seen[id])
            return;
    // Fase 10: las columnas ocultas se aceptan, pero la tabla nunca queda vacía.
    if (visibleCount == 0)
        return;

    // restoreFromString borra columnas si el string es corrupto: solo se llama
    // después de validar, y con suppressLayoutSave activo (R2).
    table.getHeader().restoreFromString(layout);
    enforceAtLeastOneVisibleColumn();
}

void LibraryComponent::showColumnChooser()
{
    auto& header = table.getHeader();
    const int visibleCount = countVisibleColumns();

    juce::PopupMenu menu;
    for (int i = 0; i < header.getNumColumns(false); ++i)
    {
        const int id = header.getColumnIdOfIndex(i, false);
        const bool isVisible = header.isColumnVisible(id);

        juce::String title = header.getColumnName(id);
        if (title.isEmpty())
            title = LanguageManager::trUtf8("ICONO", "ICON");

        // La última columna visible no se puede desmarcar.
        const bool isEnabled = ! (isVisible && visibleCount <= 1);
        menu.addItem(id, title, isEnabled, isVisible);
    }

    menu.addSeparator();
    menu.addItem(1000, LanguageManager::trUtf8("Mostrar todas", "Show all"));

    menu.showMenuAsync(juce::PopupMenu::Options(),
                       [this](int result)
                       {
                           if (result == 0)
                               return;

                           if (result == 1000)
                           {
                               auto& headerRef = table.getHeader();
                               for (int i = 0; i < headerRef.getNumColumns(false); ++i)
                                   headerRef.setColumnVisible(headerRef.getColumnIdOfIndex(i, false), true);
                               return;
                           }

                           applyColumnVisibility(result, ! table.getHeader().isColumnVisible(result));
                       });
}

void LibraryComponent::applyColumnVisibility(int columnId, bool shouldBeVisible)
{
    auto& header = table.getHeader();
    if (! shouldBeVisible && header.isColumnVisible(columnId) && countVisibleColumns() <= 1)
        return;

    header.setColumnVisible(columnId, shouldBeVisible);
}

int LibraryComponent::countVisibleColumns() const
{
    const auto& header = table.getHeader();
    int count = 0;
    for (int i = 0; i < header.getNumColumns(false); ++i)
        if (header.isColumnVisible(header.getColumnIdOfIndex(i, false)))
            ++count;
    return count;
}

void LibraryComponent::enforceAtLeastOneVisibleColumn()
{
    if (enforcingColumnVisibility)
        return;

    auto& header = table.getHeader();
    int visibleCount = 0;
    int firstVisibleId = 0;
    for (int i = 0; i < header.getNumColumns(false); ++i)
    {
        const int id = header.getColumnIdOfIndex(i, false);
        if (header.isColumnVisible(id))
        {
            if (firstVisibleId == 0)
                firstVisibleId = id;
            ++visibleCount;
        }
    }

    if (visibleCount > 0)
    {
        lastVisibleColumnId = firstVisibleId;
        return;
    }

    // El menú nativo de JUCE no pasa por applyColumnVisibility: se revierte aquí.
    enforcingColumnVisibility = true;
    header.setColumnVisible(lastVisibleColumnId > 0 ? lastVisibleColumnId : 3, true);
    enforcingColumnVisibility = false;
}

void LibraryComponent::saveColumnLayoutSoon()
{
    if (! suppressLayoutSave)
        layoutSaveTimer.startTimer(300); // D6: una escritura al soltar, no por píxel.
}

void LibraryComponent::tableColumnsResized(juce::TableHeaderComponent*)
{
    saveColumnLayoutSoon();
}

void LibraryComponent::tableColumnsChanged(juce::TableHeaderComponent*)
{
    if (suppressLayoutSave)
        return;

    enforceAtLeastOneVisibleColumn();
    table.updateContent();
    table.repaint();
    saveColumnLayoutSoon();
}
void LibraryComponent::tableSortOrderChanged(juce::TableHeaderComponent*) {}

void LibraryComponent::tableColumnDraggingChanged(juce::TableHeaderComponent*, int)
{
    // D9: el reorder por arrastre está desactivado; no hay nada que persistir.
}

int LibraryComponent::boundaryColumnFromX(int x) const
{
    const auto& header = table.getHeader();
    if (x < 0 || x >= header.getWidth())
        return -1;

    int rightEdge = 0;
    for (int i = 0; i < header.getNumColumns(true); ++i)
    {
        const int id = header.getColumnIdOfIndex(i, true);
        rightEdge += header.getColumnWidth(id);
        if (std::abs(x - rightEdge) <= 3)
            return id;
    }
    return -1;
}

void LibraryComponent::mouseMove(const juce::MouseEvent& e)
{
    // Component ya es MouseListener: estos overrides también llegan desde el
    // LibraryComponent. Solo actuar cuando el evento viene del header.
    if (e.eventComponent != &table.getHeader())
        return;

    const int col = boundaryColumnFromX(e.x);
    if (col != hoveredBoundaryColumn)
    {
        hoveredBoundaryColumn = col;
        headerLookAndFeel->setHoveredBoundaryColumn(col);
        table.getHeader().repaint();
    }
}

void LibraryComponent::mouseExit(const juce::MouseEvent& e)
{
    if (e.eventComponent != &table.getHeader())
        return;

    if (hoveredBoundaryColumn != -1)
    {
        hoveredBoundaryColumn = -1;
        headerLookAndFeel->setHoveredBoundaryColumn(-1);
        table.getHeader().repaint();
    }
}

void LibraryComponent::mouseDown(const juce::MouseEvent& e)
{
    if (e.eventComponent != &table.getHeader())
        return;

    const int col = boundaryColumnFromX(e.x);
    if (col < 0)
        return; // Cuerpo de la columna: JUCE se encarga del ordenamiento por clic.

    const double now = juce::Time::getMillisecondCounterHiRes();
    if (now - lastBoundaryClickMs <= 400.0 && std::abs(e.x - lastBoundaryClickPos.x) <= 5)
    {
        // Anchos por defecto indexados por id (1..11); el id 11 es ESTRUCTURA.
        static constexpr int defaultWidths[12] = { 0, 38, 34, 200, 140, 130, 68, 62, 76, 104, 74, 92 };
        if (col >= 1 && col <= 11)
            table.getHeader().setColumnWidth(col, defaultWidths[col]);
        lastBoundaryClickMs = 0.0; // Evita que un tercer clic cuente como doble.
        return;
    }

    lastBoundaryClickMs = now;
    lastBoundaryClickPos = { e.x, e.y };
}

void LibraryComponent::timerCallback()
{
    // El badge SEP/STEMS se pinta leyendo el caché en cada paint(); la tabla
    // solo cambia si alguien la repinta. Mientras haya separaciones en curso
    // se repinta cada tic, más una pasada final al completarse la última.
    const bool stemsActive = LibraryCacheManager::getInstance().hasStemsJobInProgress();
    if (tableNeedsRepaint || stemsActive || stemsRepaintLatch)
    {
        tableNeedsRepaint = false;
        table.updateContent();
        table.repaint();
        if (automixQueueView != nullptr)
            automixQueueView->updateContent();
    }
    stemsRepaintLatch = stemsActive;
}

void LibraryComponent::updateSyncStatus(int count, bool isScanning, const juce::String& currentFolder)
{
    isFolderSyncing = isScanning;
    juce::String folderDisplay = currentSelectedFolder;
    if (currentSelectedFolder == "Todas las Pistas")
        folderDisplay = LanguageManager::trUtf8("Todas las Pistas", "All Tracks");
    else if (currentSelectedFolder == "Descargas")
        folderDisplay = LanguageManager::trUtf8("Descargas", "Downloads");

    if (isScanning)
    {
        tableHeaderTitle.setColour(juce::Label::textColourId, UiPalette::accentBright);
        juce::String status = folderDisplay + "  " + LanguageManager::trUtf8("Sincronizando: ", "Syncing: ") + juce::String(count) + " " + LanguageManager::trUtf8("Canciones...", "Tracks...");
        if (currentFolder.isNotEmpty())
            status += " (" + currentFolder + ")";
        tableHeaderTitle.setText(status, juce::dontSendNotification);
    }
    else
    {
        tableHeaderTitle.setColour(juce::Label::textColourId, juce::Colours::white);
        tableHeaderTitle.setText(folderDisplay + "  " + juce::String(count) + " " + LanguageManager::trUtf8("Canciones", "Tracks"), juce::dontSendNotification);
    }
}

void LibraryComponent::languageChanged()
{
    refreshLanguage();
}

void LibraryComponent::refreshLanguage()
{
    table.getHeader().setColumnName(3, LanguageManager::trUtf8("TÍTULO", "TITLE"));
    table.getHeader().setColumnName(4, LanguageManager::trUtf8("ARTISTA", "ARTIST"));
    table.getHeader().setColumnName(5, LanguageManager::trUtf8("ÁLBUM", "ALBUM"));
    table.getHeader().setColumnName(6, LanguageManager::trUtf8("DURACIÓN", "DURATION"));
    table.getHeader().setColumnName(9, LanguageManager::trUtf8("VALORACIÓN", "RATING"));
    table.getHeader().setColumnName(10, LanguageManager::trUtf8("CARGAR", "LOAD"));
    table.getHeader().setColumnName(11, LanguageManager::trUtf8("ESTRUCTURA", "STRUCTURE"));

    addBtn.setText(LanguageManager::trUtf8("Añadir", "Add"));
    columnsBtn.setText(LanguageManager::trUtf8("COLUMNAS", "COLUMNS"));
    searchBox.setTextToShowWhenEmpty(LanguageManager::trUtf8("Explora Mis Archivos...", "Browse My Files..."), juce::Colour::fromRGB(100, 108, 125));

    if (automixRunning)
        startAutomixBtn.setText(LanguageManager::trUtf8("Detener Automix", "Stop Automix"));
    else
        startAutomixBtn.setText(LanguageManager::trUtf8("Comenzar Automix", "Start Automix"));

    smartAutomixBtn.setText(smartBusy ? LanguageManager::trUtf8("Consultando IA…", "Asking AI…")
                                      : LanguageManager::trUtf8("AutoMix IA", "Smart AutoMix"));

    if (automixQueue.empty())
        queueTitle.setText(LanguageManager::trUtf8("COLA DE REPRODUCCIÓN", "PLAYBACK QUEUE"), juce::dontSendNotification);
    else
        queueTitle.setText(LanguageManager::trUtf8("COLA · ", "QUEUE · ") + juce::String((int)automixQueue.size()) + LanguageManager::trUtf8(" pistas", " tracks"), juce::dontSendNotification);

    railLocalBtn.setTooltip(LanguageManager::trUtf8("Biblioteca Local (Mis Archivos)", "Local Library (My Files)"));
    railUsbBtn.setTooltip(LanguageManager::trUtf8("Biblioteca USB", "USB Library"));
    railAiBtn.setTooltip(LanguageManager::trUtf8("Recomendaciones IA (AI Match)", "AI Match Recommendations"));
    railYtBtn.setTooltip(LanguageManager::trUtf8("YouTube DJ Streaming", "YouTube DJ Streaming"));
    railScBtn.setTooltip(LanguageManager::trUtf8("SoundCloud DJ Streaming", "SoundCloud DJ Streaming"));

    juce::String folderDisplay = currentSelectedFolder;
    if (currentSelectedFolder == "Todas las Pistas")
        folderDisplay = LanguageManager::trUtf8("Todas las Pistas", "All Tracks");
    else if (currentSelectedFolder == "Descargas")
        folderDisplay = LanguageManager::trUtf8("Descargas", "Downloads");
    tableHeaderTitle.setText(folderDisplay + "  " + juce::String((int)filteredTracks.size()) + " " + LanguageManager::trUtf8("Canciones", "Tracks"), juce::dontSendNotification);

    table.repaint();
    updateDownloadsEmptyState();
    repaint();
}

void LibraryComponent::importFiles()
{
    fileChooser = std::make_unique<juce::FileChooser>(
        LanguageManager::trUtf8("Seleccionar archivos de musica...", "Select music files..."),
        juce::File::getSpecialLocation(juce::File::userMusicDirectory),
        "*.wav;*.mp3;*.flac;*.aiff;*.aif;*.m4a;*.ogg;*.aac");

    auto folderFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems;
    fileChooser->launchAsync(folderFlags, [this](const juce::FileChooser& fc) {
        auto results = fc.getResults();
        for (const auto& file : results)
        {
            addTrack(file, "Mis Archivos", {}, false);
        }
        folderTree.updateTree(allTracks);
        filterTracks(searchBox.getText());
    });
}

void LibraryComponent::importFolder()
{
    fileChooser = std::make_unique<juce::FileChooser>(
        LanguageManager::trUtf8("Seleccionar carpeta con musica...", "Select music folder..."),
        juce::File::getSpecialLocation(juce::File::userMusicDirectory));

    auto folderFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories;
    fileChooser->launchAsync(folderFlags, [this](const juce::FileChooser& fc) {
        auto folder = fc.getResult();
        if (folder.isDirectory())
        {
            auto saved = readLibraryFoldersSetting();
            if (! saved.contains (folder.getFullPathName()))
            {
                saved.add (folder.getFullPathName());
                saveLibraryFoldersSetting (saved);
            }
            scanFolderRecursive(folder);
            folderTree.updateTree(allTracks);
            folderTree.expandFolder(folder.getFileName());
            currentSelectedFolder = folder.getFileName();
            folderTree.setSelectedFolder(currentSelectedFolder);
            filterTracks(searchBox.getText());
        }
    });
}

void LibraryComponent::scanFolderRecursive(const juce::File& folder)
{
    if (!folder.isDirectory())
        return;

    auto rootName = folder.getFileName();
    currentSelectedFolder = rootName;
    folderTree.expandFolder(rootName);
    folderTree.setSelectedFolder(currentSelectedFolder);

    if (folderScanner != nullptr)
    {
        isFolderSyncing = true;
        updateSyncStatus((int)filteredTracks.size(), true);
        folderScanner->startScan(folder, rootName);
    }
}

void LibraryComponent::startNextRestoreFolder()
{
    if (folderScanner == nullptr)
        return;

    while (! restoreFolders.isEmpty())
    {
        const auto path = restoreFolders[0];
        restoreFolders.remove (0);
        const juce::File folder (path);
        if (! folder.isDirectory())
            continue;

        isFolderSyncing = true;
        updateSyncStatus ((int) filteredTracks.size(), true, folder.getFileName());
        folderScanner->startScan (folder, folder.getFileName());
        return;
    }
}

void LibraryComponent::scanDownloadsFolder()
{
    auto dlFolder = YouTubeService::getDownloadsFolder();
    if (!dlFolder.exists())
        dlFolder.createDirectory();

    juce::Array<juce::File> files;
    dlFolder.findChildFiles(files, juce::File::findFiles, false, "*.wav;*.mp3;*.flac;*.aiff;*.aif;*.m4a;*.ogg;*.aac");

    for (const auto& f : files)
    {
        addTrack(f, "Descargas", dlFolder.getFullPathName(), false);
    }
}


namespace
{
    // Importa los tags de Serato de la pista una sola vez: hot cues y loops
    // ("Serato Markers2") y beatgrid ("Serato BeatGrid"). No pisa cues manuales
    // ni grid editado, y no se repite si el usuario borra sus cues despues.
    void importSeratoCuesIfMissing (const juce::File& file)
    {
        CachedTrackMetadata meta;
        const bool have = LibraryCacheManager::getInstance().getTrack (file, meta);
        if (have && meta.seratoImported)
            return;

        SeratoImport::MarkerData md;
        const bool haveMarkers = SeratoImport::readMarkers (file, md);

        bool haveCues = false;
        if (have)
            for (double c : meta.hotCues)
                if (c > 0.0) { haveCues = true; break; }

        bool importedCues = false;
        if (! haveCues && haveMarkers)
        {
            for (double c : md.cueSeconds)
                if (c > 0.0) { importedCues = true; break; }
            if (importedCues)
                LibraryCacheManager::getInstance().updateHotCues (file, md.cueSeconds);
        }

        std::vector<std::pair<double, double>> loops;
        for (const auto& lp : md.loops)
            loops.emplace_back (lp.startSecs, lp.endSecs);
        // Las etiquetas solo se asocian si los cues importados son los de Serato.
        const std::array<juce::String, 8> labels = importedCues ? md.cueLabels : std::array<juce::String, 8> {};
        LibraryCacheManager::getInstance().updateSeratoImport (file, labels, loops);

        if (! have || meta.gridBpm <= 0.0)
        {
            double bpm = 0.0, firstBeat = 0.0;
            if (SeratoImport::readBeatGrid (file, bpm, firstBeat))
            {
                LibraryCacheManager::getInstance().updateGrid (file, bpm, firstBeat);
                LibraryCacheManager::getInstance().updateBpmAndKey (file, bpm, {}, 0.0);
            }
        }
    }
}
TrackItem LibraryComponent::addTrack(const juce::File& file, const juce::String& folderTag, const juce::String& rootFolder, bool isDemo)
{
    // Fast O(1) duplicate check
    auto path = file.getFullPathName();
    if (knownTrackPaths.find(path) != knownTrackPaths.end())
    {
        for (const auto& existing : allTracks)
            if (existing.file == file)
                return existing;
        return {};
    }
    knownTrackPaths.insert(path);

    TrackItem item;
    item.file = file;
    item.folder = folderTag;
    item.rootFolderPath = rootFolder;
    item.isDemo = isDemo;
    item.id = juce::String(allTracks.size() + 1);

    // Check persistent cache first
    CachedTrackMetadata cachedMeta;
    if (!isDemo && LibraryCacheManager::getInstance().getTrack(file, cachedMeta))
    {
        item.title = cachedMeta.title;
        item.artist = cachedMeta.artist;
        item.album = cachedMeta.album;
        item.duration = cachedMeta.duration;
        item.bpm = cachedMeta.bpm;
        item.key = cachedMeta.key;
        item.rating = cachedMeta.rating;
        item.year = cachedMeta.year;
        item.genre = cachedMeta.genre;
        item.bitrateKbps = cachedMeta.bitrateKbps;
        item.structureSignature = cachedMeta.structureSignature;
        item.sections = cachedMeta.sections;
        allTracks.push_back(item);

        const bool sectionsMissing = cachedMeta.sectionsVersion != SectionAnalyzer::version
                                  || ! validTrackSections(cachedMeta.sections, cachedMeta.duration);
        if ((item.bpm <= 0.0 || item.key == "--" || item.key.isEmpty() || item.duration <= 0.0
             || sectionsMissing) && bpmScanner != nullptr)
            bpmScanner->queueTrack(file);
        if (!isDemo)
            importSeratoCuesIfMissing (file);
        return item;
    }

    // Try reading audio metadata and detect BPM
    bool bpmFound = false;
    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (reader != nullptr)
    {
        item.duration = (double)reader->lengthInSamples / reader->sampleRate;
        auto title = reader->metadataValues.getValue("title", "");
        auto artist = reader->metadataValues.getValue("artist", "");
        auto album = reader->metadataValues.getValue("album", "");

        item.title = title.isNotEmpty() ? title : file.getFileNameWithoutExtension().replaceCharacter('_', ' ');
        item.artist = artist.isNotEmpty() ? artist : "Artista Local";
        item.album = album.isNotEmpty() ? album : "Local Audio";

        item.title = DeckComponent::sanitizeTrackString(item.title);
        item.artist = DeckComponent::sanitizeTrackString(item.artist);
        item.album = DeckComponent::sanitizeTrackString(item.album);

        item.year = reader->metadataValues.getValue("year", "").getIntValue();
        item.genre = reader->metadataValues.getValue("genre", "");
        if (item.duration > 0.0 && file.getSize() > 0)
            item.bitrateKbps = (int) std::lround ((double) file.getSize() * 8.0 / item.duration / 1000.0);

        if (item.artist.isEmpty() || item.artist == "Artista Local" || item.artist == "Local Artist")
        {
            juce::String splitArtist, splitTitle;
            if (DeckComponent::splitArtistTitle(item.title, splitArtist, splitTitle))
            {
                item.artist = splitArtist;
                item.title = splitTitle;
            }
            else
            {
                item.title = DeckComponent::stripTrackNumberPrefix(item.title);
            }
        }

        // 1. Try reading BPM from metadata tags (ID3 TBPM, bpm, tempo)
        auto bpmStr = reader->metadataValues.getValue("bpm", "");
        if (bpmStr.isEmpty()) bpmStr = reader->metadataValues.getValue("TBPM", "");
        if (bpmStr.isEmpty()) bpmStr = reader->metadataValues.getValue("tempo", "");
        if (bpmStr.isNotEmpty())
        {
            double val = bpmStr.getDoubleValue();
            if (val >= 40.0 && val <= 250.0)
            {
                item.bpm = val;
                bpmFound = true;
            }
        }

        // 2. Try reading Key from metadata
        bool keyFound = false;
        auto keyStr = reader->metadataValues.getValue("initialkey", "");
        if (keyStr.isEmpty()) keyStr = reader->metadataValues.getValue("TKEY", "");
        if (keyStr.isEmpty()) keyStr = reader->metadataValues.getValue("key", "");
        if (keyStr.isNotEmpty())
        {
            auto formatted = KeyDetector::formatKeyString(keyStr);
            if (formatted.isNotEmpty() && formatted != "--")
            {
                item.key = formatted;
                keyFound = true;
            }
        }
        if (!keyFound)
            item.key = "--";

        // 3. If BPM or Key not in metadata, queue for asynchronous background analysis (zero UI freeze)
        if ((!bpmFound || !keyFound) && !isDemo)
        {
            if (bpmScanner != nullptr)
                bpmScanner->queueTrack(file);
        }
    }
    else
    {
        item.title = file.getFileNameWithoutExtension().replaceCharacter('_', ' ');
        juce::String splitArtist, splitTitle;
        if (DeckComponent::splitArtistTitle(item.title, splitArtist, splitTitle))
        {
            item.artist = splitArtist;
            item.title = splitTitle;
        }
        else
        {
            item.title = DeckComponent::stripTrackNumberPrefix(item.title);
            item.artist = "Artista Local";
        }
        item.album = "Local Audio";
        item.duration = 0.0;
        item.key = "--";
    }

    if (isDemo && !bpmFound)
    {
        if (item.title.containsIgnoreCase("Latin") || item.title.containsIgnoreCase("Groove"))
        {
            item.bpm = 124.0;
            item.key = "8A / Am";
            item.album = "Club Sessions Vol. 1";
        }
        else if (item.title.containsIgnoreCase("Sunset") || item.title.containsIgnoreCase("Beach"))
        {
            item.bpm = 126.0;
            item.key = "11A / F#m";
            item.album = "Ibiza Opening 2026";
        }
        else
        {
            item.bpm = 124.0;
            item.key = "8A / Am";
        }
    }
    else if (!bpmFound)
    {
        item.bpm = 0.0;
        if (item.key.isEmpty())
            item.key = "--";
    }

    // B8/CA10: rating independiente de la validez de metadata (D4).
    item.rating = LibraryCacheManager::getInstance().getRating(file);

    // F8: sin entrada en caché tampoco hay secciones; encolar el escaneo de
    // estructura (el scanner deduplica archivos ya pendientes).
    if (! isDemo && bpmScanner != nullptr)
        bpmScanner->queueTrack(file);

    if (!isDemo)
        importSeratoCuesIfMissing (file);

    allTracks.push_back(item);
    return item;
}

void LibraryComponent::setLibraryMode(LibraryMode mode)
{
    currentMode = mode;
    bool isLocal  = (currentMode == LibraryMode::Local);
    bool isUsb    = (currentMode == LibraryMode::USB);
    bool isYt     = (currentMode == LibraryMode::YouTube);
    bool isAi     = (currentMode == LibraryMode::AIMatch);
    bool isSc     = (currentMode == LibraryMode::SoundCloud);

    railLocalBtn.setCustomColours(isLocal ? UiPalette::accent.withAlpha(0.2f) : juce::Colour::fromRGB(18, 20, 26),
                               UiPalette::accentBright,
                               UiPalette::accentBright,
                               isLocal ? UiPalette::accent.withAlpha(0.4f) : juce::Colour::fromRGB(30, 34, 44));

    railUsbBtn.setCustomColours(isUsb ? juce::Colour::fromRGB(52, 211, 153).withAlpha(0.25f) : juce::Colour::fromRGB(18, 20, 26),
                               isUsb ? juce::Colour::fromRGB(110, 231, 183) : juce::Colour::fromRGB(148, 163, 184),
                               isUsb ? juce::Colour::fromRGB(110, 231, 183) : juce::Colour::fromRGB(148, 163, 184),
                               isUsb ? juce::Colour::fromRGB(52, 211, 153).withAlpha(0.4f) : juce::Colour::fromRGB(30, 34, 44));

    railAiBtn.setCustomColours(isAi ? juce::Colour::fromRGB(147, 51, 234).withAlpha(0.25f) : juce::Colour::fromRGB(18, 20, 26),
                               isAi ? juce::Colour::fromRGB(192, 132, 252) : juce::Colour::fromRGB(148, 163, 184),
                               isAi ? juce::Colour::fromRGB(192, 132, 252) : juce::Colour::fromRGB(148, 163, 184),
                               isAi ? juce::Colour::fromRGB(147, 51, 234).withAlpha(0.4f) : juce::Colour::fromRGB(30, 34, 44));

    railYtBtn.setCustomColours(isYt ? juce::Colour::fromRGB(220, 38, 38).withAlpha(0.2f) : juce::Colour::fromRGB(18, 20, 26),
                               isYt ? juce::Colour::fromRGB(239, 68, 68) : juce::Colour::fromRGB(148, 163, 184),
                               isYt ? juce::Colour::fromRGB(239, 68, 68) : juce::Colour::fromRGB(148, 163, 184),
                               isYt ? juce::Colour::fromRGB(220, 38, 38).withAlpha(0.4f) : juce::Colour::fromRGB(30, 34, 44));

    railScBtn.setCustomColours(isSc ? juce::Colour::fromRGB(255, 85, 0).withAlpha(0.25f) : juce::Colour::fromRGB(18, 20, 26),
                               isSc ? juce::Colour::fromRGB(255, 120, 40) : juce::Colour::fromRGB(148, 163, 184),
                               isSc ? juce::Colour::fromRGB(255, 120, 40) : juce::Colour::fromRGB(148, 163, 184),
                                isSc ? juce::Colour::fromRGB(255, 85, 0).withAlpha(0.4f) : juce::Colour::fromRGB(30, 34, 44));

    folderTree.setVisible(isLocal);
    tableHeaderTitle.setVisible(isLocal);
    searchBox.setVisible(isLocal);
    addBtn.setVisible(isLocal);
    table.setVisible(isLocal);
    // P91: el panel Automix está disponible en Local y USB (P92: visibilidad
    // centralizada, incluye el estado oculto y la pestaña).
    updateAutomixPanelWidgets();

    updateDownloadsEmptyState();

    if (usbView != nullptr)
    {
        usbView->setVisible(isUsb);
        if (isUsb)
            usbView->refreshDrives();
    }

    if (youtubeView != nullptr)
    {
        youtubeView->setVisible(isYt);
        if (isYt)
        {
            youtubeView->updateApiStatus();
            // P78: al entrar a YouTube, foco en el buscador para tipear sin mouse.
            youtubeView->focusSearchBox();
        }
    }

    if (aiMatchView != nullptr)
    {
        aiMatchView->setVisible(isAi);
        if (isAi)
        {
            std::vector<juce::File> files;
            for (const auto& t : allTracks)
                files.push_back(t.file);
            aiMatchView->setLocalLibraryFiles(files);
        }
    }

    if (soundcloudView != nullptr)
    {
        soundcloudView->setVisible(isSc);
    }

    resized();
    repaint();
}

void LibraryComponent::refocusYouTubeSearch()
{
    if (youtubeView != nullptr)
        youtubeView->focusSearchBox();
}

void LibraryComponent::updateActiveTrackContext(const CurrentTrackContext& ctx)
{
    if (aiMatchView != nullptr)
    {
        aiMatchView->updateActiveTrack(ctx);
    }
}

void LibraryComponent::reanalyseFilteredTracks()
{
    if (bpmScanner == nullptr)
        return;
    for (const auto& t : filteredTracks)
    {
        if (t.isDemo)
            continue;
        LibraryCacheManager::getInstance().invalidateAnalysis (t.file);
        bpmScanner->queueTrack (t.file);
    }
}

void LibraryComponent::filterTracks(const juce::String& query)
{
    filteredTracks.clear();
    auto q = query.trim().toLowerCase();

    const bool inPlaylistView = isPlaylistView();
    juce::StringArray plOrder;
    juce::StringArray plSet;
    if (inPlaylistView)
    {
        plOrder = PlaylistStore::getInstance().playlistPaths(currentPlaylistId());
        for (const auto& p : plOrder)
            plSet.add(p);
    }

    for (const auto& t : allTracks)
    {
        // 1. Check folder matching
        bool matchesFolder = false;
        if (currentSelectedFolder == "Todas las Pistas")
        {
            matchesFolder = true;
        }
        else if (currentSelectedFolder == "Descargas")
        {
            matchesFolder = (t.folder == "Descargas" || t.folder.startsWith("Descargas / "));
        }
        else if (inPlaylistView)
        {
            matchesFolder = plSet.contains(t.file.getFullPathName());
        }
        else
        {
            // Explicit user preference: "Mostrar únicamente los temas que estén directamente en la raíz de esa carpeta"
            matchesFolder = (t.folder == currentSelectedFolder);
        }

        if (!matchesFolder)
            continue;

        // 2. Check search query matching (campos: bpm:, artist:, key:, ...)
        if (q.isNotEmpty())
        {
            LibrarySearch::TrackFields f;
            f.title = t.title;
            f.artist = t.artist;
            f.album = t.album;
            f.key = t.key;
            f.folder = t.folder;
            f.filePath = t.file.getFullPathName();
            f.bpm = t.bpm;
            f.duration = t.duration;
            f.rating = t.rating;
            f.year = t.year;
            f.genre = t.genre;
            f.bitrateKbps = t.bitrateKbps;
            f.structure = t.structureSignature;
            if (! LibrarySearch::matches (f, query))
                continue;
        }

        filteredTracks.push_back(t);
    }

    // P17: en una playlist el orden es el manual del store, no el sorting de columnas
    if (inPlaylistView)
    {
        std::vector<TrackItem> ordered;
        ordered.reserve(filteredTracks.size());
        for (const auto& p : plOrder)
        {
            for (const auto& t : filteredTracks)
            {
                if (t.file.getFullPathName() == p)
                {
                    ordered.push_back(t);
                    break;
                }
            }
        }
        filteredTracks.swap(ordered);
    }
    else
    {
        applySorting();
    }

    // Update table header title
    juce::String folderDisplay = currentSelectedFolder;
    if (currentSelectedFolder == "Todas las Pistas")
        folderDisplay = LanguageManager::trUtf8("Todas las Pistas", "All Tracks");
    else if (currentSelectedFolder == "Descargas")
        folderDisplay = LanguageManager::trUtf8("Descargas", "Downloads");
    else if (inPlaylistView)
    {
        folderDisplay.clear();
        for (const auto& pl : PlaylistStore::getInstance().getPlaylists())
        {
            if (pl.id == currentPlaylistId())
            {
                folderDisplay = pl.name;
                break;
            }
        }
    }
    tableHeaderTitle.setText(folderDisplay + "  " + juce::String((int)filteredTracks.size()) + " " + LanguageManager::trUtf8("Canciones", "Tracks"), juce::dontSendNotification);

    table.updateContent();
    table.repaint();
    updateDownloadsEmptyState();
}

void LibraryComponent::updateDownloadsEmptyState()
{
    if (downloadsEmptyOverlay == nullptr)
        return;

    bool shouldShow = (currentMode == LibraryMode::Local &&
                       currentSelectedFolder == "Descargas" &&
                       filteredTracks.empty());

    if (shouldShow)
    {
        downloadsEmptyOverlay->updateState(YouTubeService::isSaveDownloadsEnabled());
        downloadsEmptyOverlay->setVisible(true);
        downloadsEmptyOverlay->toFront(false);
    }
    else
    {
        downloadsEmptyOverlay->setVisible(false);
    }
}

void LibraryComponent::unsyncFolder(const juce::String& folderPath)
{
    if (folderPath == "Descargas" || folderPath == "Todas las Pistas")
        return;

    allTracks.erase(std::remove_if(allTracks.begin(), allTracks.end(), [&](const TrackItem& t) {
        return t.folder == folderPath ||
               t.folder.startsWith(folderPath + " / ") ||
               t.rootFolderPath == folderPath;
    }), allTracks.end());

    if (currentSelectedFolder == folderPath || currentSelectedFolder.startsWith(folderPath + " / "))
    {
        currentSelectedFolder = "Todas las Pistas";
        folderTree.setSelectedFolder("Todas las Pistas");
    }

    folderTree.updateTree(allTracks);
    filterTracks(searchBox.getText());
}

void LibraryComponent::saveTreeWidthSetting()
{
    writeFolderTreeWidthSetting(folderTreeWidth);
}

int LibraryComponent::getNumRows()
{
    return static_cast<int>(filteredTracks.size());
}

void LibraryComponent::paintRowBackground(juce::Graphics& g, int rowNumber, int width, int /*height*/, bool rowIsSelected)
{
    if (rowIsSelected)
    {
        g.fillAll(juce::Colour::fromRGB(45, 50, 65));
    }
    else if (rowNumber == 0 || rowNumber == 1)
    {
        // Deck 1 / Deck 2 active rows have subtle highlight
        g.fillAll(juce::Colour::fromRGB(20, 24, 34).withAlpha(0.6f));
    }
    else if (rowNumber % 2 == 1)
    {
        g.fillAll(juce::Colour::fromRGB(15, 17, 23));
    }
    else
    {
        g.fillAll(juce::Colour::fromRGB(12, 13, 18));
    }

    // P17: línea de inserción durante el drag de reordenación en playlists
    if (isPlaylistView() && rowNumber == playlistDropRow)
    {
        g.setColour(UiPalette::accentBright);
        g.fillRect(0, 0, width, 2);
    }
}

void LibraryComponent::paintCell(juce::Graphics& g, int rowNumber, int columnId, int width, int height, bool /*rowIsSelected*/)
{
    if (rowNumber < 0 || rowNumber >= (int)filteredTracks.size())
        return;

    const auto& track = filteredTracks[static_cast<size_t>(rowNumber)];
    auto cellBounds = juce::Rectangle<int>(0, 0, width, height).reduced(4, 2);

    g.setFont(juce::FontOptions(11.5f));

    switch (columnId)
    {
        case 1: // # or Playing Speaker
        {
            if (rowNumber == 0 || rowNumber == 1)
            {
                auto iconCol = (rowNumber == 0) ? UiPalette::accentBright : UiPalette::accentBright;
                g.setColour(iconCol);

                float cx = cellBounds.toFloat().getCentreX();
                float cy = cellBounds.toFloat().getCentreY();

                juce::Path speaker;
                speaker.startNewSubPath(cx - 5.5f, cy - 2.5f);
                speaker.lineTo(cx - 2.5f, cy - 2.5f);
                speaker.lineTo(cx + 1.5f, cy - 5.5f);
                speaker.lineTo(cx + 1.5f, cy + 5.5f);
                speaker.lineTo(cx - 2.5f, cy + 2.5f);
                speaker.lineTo(cx - 5.5f, cy + 2.5f);
                speaker.closeSubPath();
                g.fillPath(speaker);

                juce::Path wave1;
                wave1.addCentredArc(cx + 1.0f, cy, 4.5f, 4.5f, 0.0f, -0.6f, 0.6f, true);
                g.strokePath(wave1, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

                juce::Path wave2;
                wave2.addCentredArc(cx + 1.0f, cy, 7.5f, 7.5f, 0.0f, -0.7f, 0.7f, true);
                g.strokePath(wave2, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            else
            {
                g.setColour(juce::Colour::fromRGB(142, 149, 165));
                g.setFont(juce::FontOptions(11.0f));
                g.drawText(juce::String(rowNumber + 1), cellBounds, juce::Justification::centred, false);
            }
            break;
        }

        case 2: // Album Cover Art Thumbnail
        {
            auto thumb = cellBounds.reduced(3, 4);
            auto cover = CoverArtGenerator::getCoverForTrack(track.title, 128);

            juce::Path p;
            p.addRoundedRectangle(thumb.toFloat(), 3.0f);
            juce::Graphics::ScopedSaveState state(g);
            g.reduceClipRegion(p);
            g.drawImage(cover, thumb.toFloat(), juce::RectanglePlacement::fillDestination);
            g.setColour(juce::Colour::fromRGB(45, 52, 68));
            g.drawRoundedRectangle(thumb.toFloat(), 3.0f, 1.0f);
            break;
        }

        case 3: // Título (+ badge SEP/STEMS reservado a la derecha)
        {
            auto titleArea = cellBounds;
            // Estado en vivo del servicio + cache: la cache no se guarda a tiempo
            // y el badge no aparecia mientras separaba.
            const auto badge = stemsBadgeFor (track);
            if (badge.visible)
            {
                const bool ready = badge.ready;
                auto pill = titleArea.removeFromRight(46).reduced(3, 8).toFloat();
                g.setColour((ready ? juce::Colour::fromRGB(34, 197, 94) : juce::Colour::fromRGB(245, 158, 11)).withAlpha(0.14f));
                g.fillRoundedRectangle(pill, 3.0f);
                g.setColour(ready ? juce::Colour::fromRGB(74, 222, 128) : juce::Colour::fromRGB(251, 191, 36));
                g.setFont(juce::FontOptions(7.5f, juce::Font::bold));
                g.drawText(badge.text, pill, juce::Justification::centred, false);
            }
            g.setColour(juce::Colours::white);
            g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
            g.drawText(track.title, titleArea, juce::Justification::centredLeft, true);
            break;
        }

        case 4: // Artista
            g.setColour(juce::Colour::fromRGB(142, 149, 165));
            g.drawText(track.artist, cellBounds, juce::Justification::centredLeft, true);
            break;

        case 5: // Álbum
            g.setColour(juce::Colour::fromRGB(142, 149, 165));
            g.drawText(track.album, cellBounds, juce::Justification::centredLeft, true);
            break;

        case 6: // Duración
            g.setColour(juce::Colour::fromRGB(142, 149, 165));
            g.setFont(juce::FontOptions(11.5f));
            g.drawText(formatDuration(track.duration), cellBounds, juce::Justification::centred, false);
            break;

        case 7: // BPM
            g.setColour(juce::Colours::white);
            g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
            g.drawText(formatBpm(track.bpm), cellBounds, juce::Justification::centred, false);
            break;

        case 8: // Key
        {
            auto pill = cellBounds.reduced(3, 6).toFloat();
            auto keyCol = KeyDetector::getCamelotColour(track.key);
            g.setColour(keyCol.withAlpha(0.16f));
            g.fillRoundedRectangle(pill, 3.0f);
            g.setColour(keyCol.withAlpha(0.40f));
            g.drawRoundedRectangle(pill, 3.0f, 1.0f);

            g.setColour(keyCol.brighter(0.25f));
            g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
            juce::String dispKey = KeyDetector::formatKeyString(track.key);
            g.drawText(dispKey, pill, juce::Justification::centred, false);
            break;
        }

        case 11: // F8: icono de estructura (un guion por sección, color por tipo)
        {
            if (track.sections.empty())
            {
                g.setColour(juce::Colour::fromRGB(80, 86, 100));
                g.setFont(juce::FontOptions(11.0f));
                g.drawText("--", cellBounds, juce::Justification::centred, false);
                break;
            }
            const double total = track.sections.back().endSec - track.sections.front().startSec;
            if (total <= 0.0)
                break;
            auto strip = cellBounds.toFloat().reduced(2.0f, 0.0f);
            strip = strip.withSizeKeepingCentre(strip.getWidth(), 9.0f);
            float x = strip.getX();
            for (size_t i = 0; i < track.sections.size(); ++i)
            {
                const auto& section = track.sections[i];
                const float fraction = (float) ((section.endSec - section.startSec) / total);
                const float w = (i + 1 == track.sections.size())
                                    ? std::max(1.5f, strip.getRight() - x)
                                    : std::max(1.5f, strip.getWidth() * fraction - 1.0f);
                g.setColour(sectionColour(section.type).withAlpha(0.85f));
                g.fillRoundedRectangle(x, strip.getY(), w, strip.getHeight(), 1.5f);
                x += w + 1.0f;
                if (x >= strip.getRight())
                    break;
            }
            break;
        }

        default:
            break;
    }
}

juce::Component* LibraryComponent::refreshComponentForCell(int rowNumber, int columnId, bool /*isRowSelected*/, juce::Component* existingComponentToUpdate)
{
    if (columnId == 9) // Column 9: VALORACIÓN (5 estrellas)
    {
        if (rowNumber < 0 || rowNumber >= (int)filteredTracks.size())
            return nullptr;

        const auto& track = filteredTracks[static_cast<size_t>(rowNumber)];
        auto* comp = static_cast<StarRatingComponent*>(existingComponentToUpdate);
        if (comp == nullptr)
        {
            comp = new StarRatingComponent(track.file.getFullPathName(), track.rating,
                [this](const juce::String& path, int newRating)
                {
                    // Resolución por ruta, nunca por índice (D8).
                    for (auto& t : allTracks)
                        if (t.file.getFullPathName() == path)
                            t.rating = newRating;
                    for (auto& t : filteredTracks)
                        if (t.file.getFullPathName() == path)
                            t.rating = newRating;

                    LibraryCacheManager::getInstance().updateRating(juce::File(path), newRating);

                    table.updateContent();
                    table.repaint();
                });

            comp->onPopupMenu = [this](const juce::String& path)
            {
                for (int i = 0; i < (int)filteredTracks.size(); ++i)
                {
                    if (filteredTracks[static_cast<size_t>(i)].file.getFullPathName() == path)
                    {
                        showTrackContextMenu(i);
                        return;
                    }
                }
            };
        }
        else
        {
            // La celda se recicla al ordenar/filtrar: actualizar ruta y rating juntos (D8/CA6).
            comp->setTrack(track.file.getFullPathName(), track.rating);
        }
        return comp;
    }

    if (columnId == 10) // Column 10: CARGAR
    {
        auto* comp = static_cast<LoadButtonsComponent*>(existingComponentToUpdate);
        if (comp == nullptr)
            comp = new LoadButtonsComponent({});

        // P88: reasignar el callback con la fila ACTUAL (celdas recicladas).
        comp->setCallbacks([this, rowNumber](int deckIndex) {
            if (rowNumber >= 0 && rowNumber < (int)filteredTracks.size() && onLoadTrack)
            {
                onLoadTrack(deckIndex, filteredTracks[static_cast<size_t>(rowNumber)].file);
            }
        });
        return comp;
    }

    return nullptr;
}

void LibraryComponent::cellDoubleClicked(int rowNumber, int /*columnId*/, const juce::MouseEvent&)
{
    if (rowNumber >= 0 && rowNumber < (int)filteredTracks.size() && onLoadTrack)
    {
        onLoadTrack(0, filteredTracks[static_cast<size_t>(rowNumber)].file);
    }
}

void LibraryComponent::cellClicked(int rowNumber, int /*columnId*/, const juce::MouseEvent& e)
{
    if (!e.mods.isPopupMenu())
        return;
    if (rowNumber < 0 || rowNumber >= (int)filteredTracks.size())
        return;
    showTrackContextMenu(rowNumber);
}

void LibraryComponent::refreshPlaylists()
{
    std::vector<PlaylistRowInfo> infos;
    for (const auto& pl : PlaylistStore::getInstance().getPlaylists())
    {
        PlaylistRowInfo info;
        info.id = pl.id;
        info.name = pl.name;
        info.trackCount = (int) pl.paths.size();
        infos.push_back(std::move(info));
    }
    folderTree.setPlaylists(infos);
}

void LibraryComponent::showPlaylistNameDialog(const juce::String& title, const juce::String& initialName,
                                              const std::function<void(const juce::String&)>& onAccepted)
{
    auto* alert = new juce::AlertWindow(title, {}, juce::MessageBoxIconType::NoIcon, this);
    alert->addTextEditor("plname", initialName, LanguageManager::trUtf8("Nombre", "Name"));
    alert->addButton(LanguageManager::trUtf8("Guardar", "Save"), 1,
                     juce::KeyPress(juce::KeyPress::returnKey));
    alert->addButton(LanguageManager::trUtf8("Cancelar", "Cancel"), 0,
                     juce::KeyPress(juce::KeyPress::escapeKey));
    if (auto* editor = alert->getTextEditor("plname"))
        editor->grabKeyboardFocus();

    alert->enterModalState(true,
        juce::ModalCallbackFunction::create(
            [safe = juce::Component::SafePointer<LibraryComponent>(this), alert, onAccepted](int result) {
                if (safe == nullptr || result != 1)
                    return;
                auto name = alert->getTextEditorContents("plname").trim();
                if (name.isNotEmpty() && onAccepted)
                    onAccepted(name);
            }),
        true);
}

void LibraryComponent::showTrackContextMenu(int rowNumber)
{
    // El menú aplica a la selección; si la fila clicada no está en ella,
    // la selección pasa a ser esa fila.
    if (!table.isRowSelected(rowNumber))
    {
        table.deselectAllRows();
        table.selectRow(rowNumber);
    }

    std::vector<TrackItem> tracks;
    auto sel = table.getSelectedRows();
    for (int i = 0; i < sel.size(); ++i)
    {
        int r = sel[i];
        if (r >= 0 && r < (int)filteredTracks.size())
            tracks.push_back(filteredTracks[static_cast<size_t>(r)]);
    }
    if (tracks.empty())
        return;

    const bool inPlaylistView = isPlaylistView();
    const auto& store = PlaylistStore::getInstance();
    auto playlists = store.getPlaylists();

    enum { idEditGrid = 3, idRemove = 1, idNew = 2, idDeleteFile = 4, idReanalyze = 5, idReanalyzeFolder = 6, idFirstPlaylist = 100 };

    juce::PopupMenu m;
    // P45 (Notion #21): edición de BPM/beat grid estilo Virtual DJ — aplica
    // sobre la fila clicada (editor mono-pista), sin cargar la bandeja.
    m.addItem(idEditGrid,
              LanguageManager::trUtf8("Editar BPM / beat grid", "Edit BPM / beat grid"),
              true, false);
    m.addItem(idReanalyze,
              LanguageManager::trUtf8("Reanalizar pista (BPM, grid, secciones)", "Re-analyze track (BPM, grid, sections)"),
              true, false);
    m.addItem(idReanalyzeFolder,
              LanguageManager::trUtf8("Reanalizar carpeta entera", "Re-analyze whole folder"),
              true, false);
    if (inPlaylistView)
        m.addItem(idRemove,
                  LanguageManager::trUtf8("Quitar de esta playlist", "Remove from this playlist"),
                  true, false);

    // P80: borrar los archivos reales de la biblioteca/descargas del disco.
    // filteredTracks no incluye la caché temporal de YouTube.
    m.addSeparator();
    m.addItem(idDeleteFile,
              LanguageManager::trUtf8("Eliminar archivo del disco", "Delete file from disk"),
              true, false);

    juce::PopupMenu plMenu;
    std::map<int, juce::String> itemToPlaylist;
    int nextId = idFirstPlaylist;
    for (const auto& pl : playlists)
    {
        if (inPlaylistView && pl.id == currentPlaylistId())
            continue;
        plMenu.addItem(nextId, pl.name, true, false);
        itemToPlaylist[nextId] = pl.id;
        ++nextId;
    }
    plMenu.addSeparator();
    plMenu.addItem(idNew, LanguageManager::trUtf8("Nueva playlist…", "New playlist…"), true, false);
    m.addSubMenu(LanguageManager::trUtf8("Añadir a playlist", "Add to playlist"), plMenu);

    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(),
        [this, inPlaylistView, itemToPlaylist, tracks, clickedFile = filteredTracks[static_cast<size_t>(rowNumber)].file,
         clickedFolder = filteredTracks[static_cast<size_t>(rowNumber)].folder](int result) {
            // Invalida el analisis automatico y lo vuelve a encolar (no toca cues ni
            // grid manual). Carpeta = pistas con el mismo origen de biblioteca.
            if (result == idReanalyze && bpmScanner != nullptr)
            {
                for (const auto& t : tracks)
                {
                    if (t.isDemo) continue;
                    LibraryCacheManager::getInstance().invalidateAnalysis(t.file);
                    bpmScanner->queueTrack(t.file);
                }
                return;
            }
            if (result == idReanalyzeFolder && bpmScanner != nullptr)
            {
                for (const auto& t : allTracks)
                {
                    if (t.isDemo || t.folder != clickedFolder) continue;
                    LibraryCacheManager::getInstance().invalidateAnalysis(t.file);
                    bpmScanner->queueTrack(t.file);
                }
                return;
            }

            // P45 (Notion #21): editar BPM/beat grid de la fila clicada.
            if (result == idEditGrid && onEditTrackGrid)
            {
                onEditTrackGrid(clickedFile);
                return;
            }

            if (result == idDeleteFile)
            {
                // Sin confirmación: el usuario lo eligió explícitamente en el menú.
                for (const auto& t : tracks)
                {
                    const auto path = t.file.getFullPathName();
                    t.file.deleteFile();
                    knownTrackPaths.erase(path);
                    allTracks.erase(std::remove_if(allTracks.begin(), allTracks.end(),
                        [&path](const TrackItem& a) { return a.file.getFullPathName() == path; }),
                        allTracks.end());
                }
                // La misma pista puede estar en varias playlists: quitarla de todas.
                auto& plStoreDel = PlaylistStore::getInstance();
                for (const auto& pl : plStoreDel.getPlaylists())
                    for (const auto& t : tracks)
                        plStoreDel.removeTrack(pl.id, t.file.getFullPathName());
                table.deselectAllRows();
                folderTree.updateTree(allTracks);
                refreshPlaylists();
                filterTracks(searchBox.getText());
                repaint();
                return;
            }

            auto& plStore = PlaylistStore::getInstance();

            if (result == idRemove && inPlaylistView)
            {
                auto plId = currentPlaylistId();
                for (const auto& t : tracks)
                    plStore.removeTrack(plId, t.file.getFullPathName());
                refreshPlaylists();
                filterTracks(searchBox.getText());
                return;
            }

            if (result == idNew)
            {
                showPlaylistNameDialog(LanguageManager::trUtf8("Nueva playlist", "New playlist"), {},
                    [this, tracks](const juce::String& name) {
                        auto& plStore2 = PlaylistStore::getInstance();
                        if (!plStore2.createPlaylist(name))
                            return;
                        auto plList = plStore2.getPlaylists();
                        juce::String newId;
                        for (const auto& pl : plList)
                        {
                            if (pl.name.equalsIgnoreCase(name))
                            {
                                newId = pl.id;
                                break;
                            }
                        }
                        if (newId.isNotEmpty())
                        {
                            for (const auto& t : tracks)
                                PlaylistStore::getInstance().addTrack(newId, t.file.getFullPathName());
                        }
                        refreshPlaylists();
                    });
                return;
            }

            auto itPl = itemToPlaylist.find(result);
            if (itPl != itemToPlaylist.end())
            {
                for (const auto& t : tracks)
                    plStore.addTrack(itPl->second, t.file.getFullPathName());
                refreshPlaylists();
                if (isPlaylistView() && currentPlaylistId() == itPl->second)
                    filterTracks(searchBox.getText());
            }
        });
}

juce::var LibraryComponent::getDragSourceDescription(const juce::SparseSet<int>& currentlySelectedRows)
{
    juce::StringArray paths;
    for (int i = 0; i < currentlySelectedRows.size(); ++i)
    {
        int row = currentlySelectedRows[i];
        if (row >= 0 && row < (int)filteredTracks.size())
            paths.add(filteredTracks[static_cast<size_t>(row)].file.getFullPathName());
    }
    if (paths.isEmpty()) return {};
    return paths.joinIntoString("\n");
}

void LibraryComponent::sortOrderChanged(int newSortColumnId, bool isForwards)
{
    currentSortColumnId = newSortColumnId;
    currentSortForwards = isForwards;
    applySorting();
    table.updateContent();
    table.repaint();
}

static int parseCamelotOrder(const juce::String& key)
{
    auto k = key.trim().toUpperCase();
    if (k.isEmpty() || k == "--") return 999;
    int num = k.getIntValue();
    bool isB = k.endsWith("B");
    return (num * 2) + (isB ? 1 : 0);
}

void LibraryComponent::applySorting()
{
    if (currentSortColumnId <= 0 || filteredTracks.empty())
        return;

    std::stable_sort(filteredTracks.begin(), filteredTracks.end(), [this](const TrackItem& a, const TrackItem& b) {
        int res = 0;
        switch (currentSortColumnId)
        {
            case 3: // TÍTULO
                res = a.title.compareNatural(b.title);
                break;
            case 4: // ARTISTA
                res = a.artist.compareNatural(b.artist);
                break;
            case 5: // ÁLBUM
                res = a.album.compareNatural(b.album);
                break;
            case 6: // DURACIÓN
                if (a.duration < b.duration) res = -1;
                else if (a.duration > b.duration) res = 1;
                break;
            case 7: // BPM
                if (a.bpm < b.bpm) res = -1;
                else if (a.bpm > b.bpm) res = 1;
                break;
            case 8: // KEY
            {
                int orderA = parseCamelotOrder(a.key);
                int orderB = parseCamelotOrder(b.key);
                if (orderA < orderB) res = -1;
                else if (orderA > orderB) res = 1;
                else res = a.key.compareNatural(b.key);
                break;
            }
            case 9: // VALORACIÓN
                if (a.rating < b.rating) res = -1;
                else if (a.rating > b.rating) res = 1;
                break;
            case 11: // F8: ESTRUCTURA (firma normalizada; sin secciones al final)
                if (a.structureSignature != b.structureSignature)
                {
                    if (a.structureSignature.isEmpty()) res = 1;
                    else if (b.structureSignature.isEmpty()) res = -1;
                    else res = a.structureSignature.compareNatural(b.structureSignature);
                }
                else
                {
                    res = a.title.compareNatural(b.title);
                }
                break;
            default:
                break;
        }
        return currentSortForwards ? (res < 0) : (res > 0);
    });
}

void LibraryComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    // Dark Library base background #0c0d12
    g.fillAll(juce::Colour::fromRGB(12, 13, 18));

    // Top border separating Decks/Mixer from Library
    g.setColour(juce::Colour::fromRGB(28, 32, 42));
    g.drawHorizontalLine(0, 0.0f, bounds.getWidth());

    // Panel vertical dividers
    g.drawVerticalLine(42, 0.0f, bounds.getHeight());  // after icon rail

    if (currentMode != LibraryMode::Local)
    {
        return;
    }

    g.drawVerticalLine(42 + folderTreeWidth, 0.0f, bounds.getHeight()); // after "Mis Archivos" sidebar (P83: sigue al ancho arrastrable)
    // P92: divisoria del panel Automix sigue su ancho real (no se dibuja oculto).
    if (!automixPanelHidden)
        g.drawVerticalLine(getWidth() - automixPanelWidth, 0.0f, bounds.getHeight()); // before Automix panel
}

// P91: layout compartido del panel Automix (usado por Local y USB).
void LibraryComponent::layoutAutomixPanel(juce::Rectangle<int> panelArea)
{
    auto automixArea = panelArea.reduced(8, 8);
    automixHeader.setBounds(automixArea.removeFromTop(22));
    automixArea.removeFromTop(4);
    startAutomixBtn.setBounds(automixArea.removeFromTop(26).reduced(2, 0));
    automixArea.removeFromTop(6);
    smartAutomixBtn.setBounds(automixArea.removeFromTop(26).reduced(2, 0));
    automixArea.removeFromTop(8);
    auto queueRow = automixArea.removeFromTop(18);
    if (clearQueueBtn.isVisible())
    {
        queueTitle.setBounds(queueRow.removeFromLeft(queueRow.getWidth() - 22));
        clearQueueBtn.setBounds(queueRow.reduced(2, 0));
    }
    else
    {
        queueTitle.setBounds(queueRow);
    }
    automixArea.removeFromTop(6);
    automixDropArea = automixArea.toFloat();
    if (automixQueueView != nullptr)
        automixQueueView->setBounds(automixArea);
}

// P92: visibilidad centralizada de los widgets del panel Automix (incluye el
// estado oculto y el icono de la pestaña).
void LibraryComponent::updateAutomixPanelWidgets()
{
    const bool show = automixPanelVisible() && !automixPanelHidden;
    automixHeader.setVisible(show);
    startAutomixBtn.setVisible(show);
    smartAutomixBtn.setVisible(show);
    queueTitle.setVisible(show);
    clearQueueBtn.setVisible(show && !automixQueue.empty() && !automixRunning);
    if (automixQueueView != nullptr)
        automixQueueView->setVisible(show);

    automixToggleBtn.setVisible(automixPanelVisible());
    automixToggleBtn.setIcon(automixPanelHidden ? LucideIcons::IconType::ChevronLeft
                                                : LucideIcons::IconType::ChevronRight, 12.0f);
    automixEdgeGrip.setVisible(automixPanelVisible());
    repaint();
}

// P92: oculta o muestra el panel Automix con la pestaña.
void LibraryComponent::toggleAutomixPanel()
{
    automixPanelHidden = !automixPanelHidden;
    updateAutomixPanelWidgets();
    resized();
    saveAutomixPanelSetting();
}

void LibraryComponent::saveAutomixPanelSetting()
{
    writeAutomixPanelSetting(automixPanelWidth, automixPanelHidden);
}

// P92: grip y pestaña en el borde izquierdo del panel Automix. `contentArea` es
// el área restante tras quitar el panel: su borde derecho es el borde del panel
// (con el panel oculto, el borde derecho del componente).
void LibraryComponent::placeAutomixEdge(const juce::Rectangle<int>& contentArea)
{
    if (!automixPanelVisible())
        return;

    const int edgeX = contentArea.getRight();
    automixEdgeGrip.setBounds(edgeX - 2, contentArea.getY(), 5, contentArea.getHeight());
    automixToggleBtn.setBounds(edgeX - 8, contentArea.getCentreY() - 24, 16, 48);
}

void LibraryComponent::resized()
{
    auto area = getLocalBounds();

    // 1. Far-Left Vertical Icon Rail (42px)
    auto railArea = area.removeFromLeft(42).reduced(4, 6);
    railLocalBtn.setBounds(railArea.removeFromTop(32).reduced(1, 1));
    railArea.removeFromTop(4);
    railUsbBtn.setBounds(railArea.removeFromTop(32).reduced(1, 1));
    railArea.removeFromTop(4);
    railAiBtn.setBounds(railArea.removeFromTop(32).reduced(1, 1));
    railArea.removeFromTop(4);
    railYtBtn.setBounds(railArea.removeFromTop(32).reduced(1, 1));
    railArea.removeFromTop(4);
    railScBtn.setBounds(railArea.removeFromTop(32).reduced(1, 1));

    treeEdgeGrip.setVisible(false);

    if (currentMode == LibraryMode::USB)
    {
        // P91/P92: panel Automix a la derecha, con ancho arrastrable y ocultable.
        const int automixW = automixPanelHidden ? 0 : automixPanelWidth;
        auto automixPanel = area.removeFromRight(automixW);
        if (usbView != nullptr)
            usbView->setBounds(area);
        layoutAutomixPanel(automixPanel);
        placeAutomixEdge(area);
        return;
    }

    if (currentMode == LibraryMode::YouTube)
    {
        if (youtubeView != nullptr)
            youtubeView->setBounds(area);
        return;
    }

    if (currentMode == LibraryMode::AIMatch)
    {
        if (aiMatchView != nullptr)
            aiMatchView->setBounds(area);
        return;
    }

    if (currentMode == LibraryMode::SoundCloud)
    {
        if (soundcloudView != nullptr)
            soundcloudView->setBounds(area);
        return;
    }

    // 2. "Mis Archivos" Folder Tree Sidebar (216px por defecto; P83: ancho arrastrable)
    auto sidebarArea = area.removeFromLeft(folderTreeWidth);
    folderTree.setBounds(sidebarArea);
    treeEdgeGrip.setVisible(true);
    treeEdgeGrip.setBounds(sidebarArea.getRight() - 2, sidebarArea.getY(), 5, sidebarArea.getHeight());

    // 3. Right Automix Panel (250px por defecto; P92: ancho arrastrable y ocultable)
    {
        const int automixW = automixPanelHidden ? 0 : automixPanelWidth;
        auto automixPanel = area.removeFromRight(automixW);
        layoutAutomixPanel(automixPanel);
        placeAutomixEdge(area);
    }

    // 4. Center Track Table Area (remaining width)
    auto centerArea = area.reduced(8, 6);
    auto searchBarRow = centerArea.removeFromTop(28);

    tableHeaderTitle.setBounds(searchBarRow.removeFromLeft(180));
    addBtn.setBounds(searchBarRow.removeFromRight(76));
    searchBarRow.removeFromRight(6);
    columnsBtn.setBounds(searchBarRow.removeFromRight(104));
    searchBarRow.removeFromRight(6);
    searchBox.setBounds(searchBarRow.reduced(2, 0));

    centerArea.removeFromTop(6);
    table.setBounds(centerArea);

    if (downloadsEmptyOverlay != nullptr)
    {
        auto emptyArea = centerArea;
        int headerH = table.getHeader().getHeight();
        if (headerH > 0)
            emptyArea.removeFromTop(headerH);
        downloadsEmptyOverlay->setBounds(emptyArea);
    }
}

bool LibraryComponent::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress('a', juce::ModifierKeys::commandModifier, 0))
    {
        int numRows = getNumRows();
        if (numRows > 0)
        {
            table.selectRangeOfRows(0, numRows - 1);
        }
        return true;
    }
    return false;
}

bool LibraryComponent::isInterestedInDragSource(const SourceDetails& dragSourceDetails)
{
    // In JUCE, localPosition is (0,0) during this initial inquiry,
    // so we accept any non-empty drag description here.
    return dragSourceDetails.description.toString().isNotEmpty();
}

void LibraryComponent::itemDragEnter(const SourceDetails& dragSourceDetails)
{
    itemDragMove(dragSourceDetails);
}

void LibraryComponent::itemDragMove(const SourceDetails& dragSourceDetails)
{
    bool hover = automixDropArea.contains(dragSourceDetails.localPosition.toFloat());
    if (hover != automixDropHover)
    {
        automixDropHover = hover;
        repaint();
    }

    // P17: previsualización del punto de inserción en la vista de playlist
    int newDropRow = -1;
    if (isPlaylistView())
    {
        auto pt = table.getLocalPoint(this, dragSourceDetails.localPosition);
        int row = table.getRowContainingPosition(pt.x, pt.y);
        if (row >= 0)
        {
            auto rowPos = table.getRowPosition(row, true);
            int offsetInRow = pt.y - rowPos.getY();
            newDropRow = row + ((offsetInRow >= table.getRowHeight() / 2) ? 1 : 0);
            newDropRow = juce::jlimit(0, (int) filteredTracks.size(), newDropRow);
        }
    }
    if (newDropRow != playlistDropRow)
    {
        playlistDropRow = newDropRow;
        table.repaint();
    }
}

void LibraryComponent::itemDragExit(const SourceDetails&)
{
    if (automixDropHover)
    {
        automixDropHover = false;
        repaint();
    }
    if (playlistDropRow != -1)
    {
        playlistDropRow = -1;
        table.repaint();
    }
}

void LibraryComponent::itemDropped(const SourceDetails& dragSourceDetails)
{
    automixDropHover = false;

    // Check if the drop happened over the Automix drop zone or panel
    // (P92: solo si el panel está visible; su borde sigue el ancho real)
    if ((automixPanelVisible() && !automixPanelHidden
         && (automixDropArea.contains(dragSourceDetails.localPosition.toFloat())
             || dragSourceDetails.localPosition.x >= getWidth() - automixPanelWidth)))
    {
        handleAutomixDropTracks(dragSourceDetails.description.toString());
    }
    else if (isPlaylistView() && table.getBounds().contains(dragSourceDetails.localPosition))
    {
        // P17: reordenar la playlist según el punto de inserción
        auto pt = table.getLocalPoint(this, dragSourceDetails.localPosition);
        int row = table.getRowContainingPosition(pt.x, pt.y);
        if (row >= 0)
        {
            auto rowPos = table.getRowPosition(row, true);
            int insertIdx = row + ((pt.y - rowPos.getY()) >= table.getRowHeight() / 2 ? 1 : 0);

            juce::String beforePath;
            if (insertIdx < (int) filteredTracks.size())
                beforePath = filteredTracks[static_cast<size_t>(insertIdx)].file.getFullPathName();

            juce::StringArray lines;
            lines.addTokens(dragSourceDetails.description.toString(), "\n", "");
            juce::String dragPath = lines[0].trim();
            if (dragPath.isNotEmpty())
            {
                PlaylistStore::getInstance().reorderTrack(currentPlaylistId(), dragPath, beforePath);
                refreshPlaylists();
                filterTracks(searchBox.getText());
            }
        }
    }

    if (playlistDropRow != -1)
    {
        playlistDropRow = -1;
        table.repaint();
    }
    repaint();
}

void LibraryComponent::handleAutomixDropTracks(const juce::String& description)
{
    juce::StringArray paths;
    paths.addTokens(description, "\n", "");

    std::vector<TrackItem> tracksToAdd;
    for (const auto& path : paths)
    {
        auto trimmed = path.trim();
        if (trimmed.isEmpty()) continue;

        bool found = false;
        // 1. Search in allTracks
        for (const auto& track : allTracks)
        {
            if (track.file.getFullPathName() == trimmed || track.file == juce::File(trimmed))
            {
                // Excluir audios de menos de 60s (samples / jingles)
                if (track.duration <= 0.0 || track.duration >= 60.0)
                    tracksToAdd.push_back(track);
                found = true;
                break;
            }
        }
        // 2. Search in filteredTracks
        if (!found)
        {
            for (const auto& track : filteredTracks)
            {
                if (track.file.getFullPathName() == trimmed || track.file == juce::File(trimmed))
                {
                    if (track.duration <= 0.0 || track.duration >= 60.0)
                        tracksToAdd.push_back(track);
                    found = true;
                    break;
                }
            }
        }
        // 2.5 P91: pistas USB escaneadas — conserva BPM/Key/duración ya analizados
        if (!found && usbView != nullptr)
        {
            for (const auto& track : usbView->getAllTracks())
            {
                if (track.file.getFullPathName() == trimmed || track.file == juce::File(trimmed))
                {
                    if (track.duration <= 0.0 || track.duration >= 60.0)
                        tracksToAdd.push_back(track);
                    found = true;
                    break;
                }
            }
        }
        // 3. Fallback: if it's a valid local file dropped
        if (!found)
        {
            juce::File f(trimmed);
            if (f.existsAsFile())
            {
                TrackItem ti;
                ti.id = juce::String(juce::Random::getSystemRandom().nextInt());
                ti.file = f;
                ti.title = f.getFileNameWithoutExtension().replaceCharacter('_', ' ');
                ti.artist = "Artista Local";
                ti.album = "Local Audio";
                ti.bpm = 124.0;
                ti.key = "8A / Am";
                ti.duration = 180.0;

                std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(f));
                if (reader != nullptr)
                {
                    ti.duration = (double)reader->lengthInSamples / reader->sampleRate;
                    auto metaTitle = reader->metadataValues.getValue("title", "");
                    auto metaArtist = reader->metadataValues.getValue("artist", "");
                    auto metaAlbum = reader->metadataValues.getValue("album", "");
                    if (metaTitle.isNotEmpty()) ti.title = metaTitle;
                    if (metaArtist.isNotEmpty()) ti.artist = metaArtist;
                    if (metaAlbum.isNotEmpty()) ti.album = metaAlbum;

                    auto bpmStr = reader->metadataValues.getValue("bpm", "");
                    if (bpmStr.isEmpty()) bpmStr = reader->metadataValues.getValue("TBPM", "");
                    if (bpmStr.isEmpty()) bpmStr = reader->metadataValues.getValue("tempo", "");
                    if (bpmStr.isNotEmpty())
                    {
                        double val = bpmStr.getDoubleValue();
                        if (val >= 40.0 && val <= 250.0)
                            ti.bpm = val;
                    }
                    else
                    {
                        auto beatRes = BeatDetector::analyze(reader.get(), &f);
                        if (beatRes.bpm > 0.0)
                            ti.bpm = beatRes.bpm;
                    }

                    auto keyStr = reader->metadataValues.getValue("initialkey", "");
                    if (keyStr.isEmpty()) keyStr = reader->metadataValues.getValue("TKEY", "");
                    if (keyStr.isEmpty()) keyStr = reader->metadataValues.getValue("key", "");
                    if (keyStr.isNotEmpty()) ti.key = KeyDetector::formatKeyString(keyStr);
                }

                if (ti.duration <= 0.0 || ti.duration >= 60.0)
                    tracksToAdd.push_back(ti);
            }
        }
    }

    if (!tracksToAdd.empty())
        addToAutomixQueue(tracksToAdd);
}

void LibraryComponent::addToAutomixQueue(const std::vector<TrackItem>& tracks)
{
    for (const auto& t : tracks)
        automixQueue.push_back(t);

    updateAutomixPanelWidgets();

    if (!automixRunning)
    {
        startAutomixBtn.setCustomColours(juce::Colour::fromRGB(37, 99, 235).withAlpha(0.25f),
                                         juce::Colour::fromRGB(147, 197, 253),
                                         juce::Colour::fromRGB(147, 197, 253),
                                         juce::Colour::fromRGB(59, 130, 246).withAlpha(0.4f));
    }

    queueTitle.setText(LanguageManager::trUtf8("COLA · ", "QUEUE · ") + juce::String((int)automixQueue.size()) + LanguageManager::trUtf8(" pistas", " tracks"),
                       juce::dontSendNotification);

    if (automixQueueView != nullptr)
        automixQueueView->updateContent();

    repaint();
}

void LibraryComponent::clearAutomixQueue()
{
    automixQueue.clear();
    automixPlayingIndex = -1;
    updateAutomixPanelWidgets();

    startAutomixBtn.setCustomColours(juce::Colour::fromRGB(22, 25, 34),
                                     juce::Colour::fromRGB(142, 149, 165),
                                     juce::Colour::fromRGB(142, 149, 165),
                                     juce::Colour::fromRGB(38, 43, 56));

    queueTitle.setText(LanguageManager::trUtf8("COLA DE REPRODUCCIÓN", "PLAYBACK QUEUE"), juce::dontSendNotification);
    queueTitle.setTooltip("");

    if (automixQueueView != nullptr)
        automixQueueView->updateContent();

    repaint();
}

void LibraryComponent::setAutomixQueue(const std::vector<TrackItem>& tracks)
{
    // Reemplazo total (compone clear + add para reutilizar sus estados UI)
    automixQueue.clear();
    updateAutomixPanelWidgets();
    addToAutomixQueue(tracks);
}

void LibraryComponent::setAutomixPlayingIndex(int index)
{
    automixPlayingIndex = index;
    if (automixQueueView != nullptr)
        automixQueueView->updateContent();
    repaint();
}

void LibraryComponent::deleteTrackFromAutomixQueue(int index)
{
    if (index < 0 || index >= (int)automixQueue.size())
        return;

    automixQueue.erase(automixQueue.begin() + index);

    if (onAutomixQueueChanged)
        onAutomixQueueChanged(automixQueue);

    updateAutomixPanelWidgets();
    if (automixQueue.empty())
    {
        queueTitle.setText(LanguageManager::trUtf8("COLA DE REPRODUCCIÓN", "PLAYBACK QUEUE"), juce::dontSendNotification);
        setAutomixRunning(false);
        if (onStopAutomix)
            onStopAutomix();
    }
    else
    {
        queueTitle.setText(LanguageManager::trUtf8("COLA · ", "QUEUE · ") + juce::String((int)automixQueue.size()) + LanguageManager::trUtf8(" pistas", " tracks"),
                           juce::dontSendNotification);
    }

    if (automixQueueView != nullptr)
        automixQueueView->updateContent();

    repaint();
}

void LibraryComponent::reorderAutomixQueue(int fromIndex, int toIndex)
{
    if (fromIndex < 0 || fromIndex >= (int)automixQueue.size() ||
        toIndex < 0 || toIndex >= (int)automixQueue.size() || fromIndex == toIndex)
        return;

    auto item = automixQueue[(size_t)fromIndex];
    automixQueue.erase(automixQueue.begin() + fromIndex);
    automixQueue.insert(automixQueue.begin() + toIndex, item);

    if (onAutomixQueueChanged)
        onAutomixQueueChanged(automixQueue);

    if (automixQueueView != nullptr)
        automixQueueView->updateContent();

    repaint();
}

void LibraryComponent::setQueueMessage(const juce::String& message)
{
    queueTitle.setText(message, juce::dontSendNotification);
    queueTitle.setTooltip(message);
    repaint();
}

void LibraryComponent::setSmartBusy(bool busy)
{
    smartBusy = busy;
    startAutomixBtn.setEnabled(!busy);
    smartAutomixBtn.setEnabled(!busy);
    refreshLanguage();
    repaint();
}

std::vector<TrackItem> LibraryComponent::allLocalTrackItems() const
{
    std::vector<TrackItem> items = allTracks;
    if (usbView != nullptr)
    {
        const auto& usbTracks = usbView->getAllTracks();
        items.insert(items.end(), usbTracks.begin(), usbTracks.end());
    }
    return items;
}

void LibraryComponent::setAutomixRunning(bool running)
{
    automixRunning = running;
    if (running)
    {
        startAutomixBtn.setText(LanguageManager::trUtf8("Detener Automix", "Stop Automix"));
        startAutomixBtn.setIcon(LucideIcons::IconType::Pause, 12.0f);
        startAutomixBtn.setCustomColours(juce::Colour::fromRGB(220, 38, 38).withAlpha(0.2f),
                                         juce::Colour::fromRGB(252, 165, 165),
                                         juce::Colour::fromRGB(252, 165, 165),
                                         juce::Colour::fromRGB(220, 38, 38).withAlpha(0.4f));
        updateAutomixPanelWidgets();
    }
    else
    {
        startAutomixBtn.setText(LanguageManager::trUtf8("Comenzar Automix", "Start Automix"));
        startAutomixBtn.setIcon(LucideIcons::IconType::Sparkles, 12.0f);
        updateAutomixPanelWidgets();

        if (automixQueue.empty())
        {
            startAutomixBtn.setCustomColours(juce::Colour::fromRGB(22, 25, 34),
                                             juce::Colour::fromRGB(142, 149, 165),
                                             juce::Colour::fromRGB(142, 149, 165),
                                             juce::Colour::fromRGB(38, 43, 56));
            queueTitle.setText(LanguageManager::trUtf8("COLA DE REPRODUCCIÓN", "PLAYBACK QUEUE"), juce::dontSendNotification);
        }
        else
        {
            startAutomixBtn.setCustomColours(juce::Colour::fromRGB(37, 99, 235).withAlpha(0.25f),
                                             juce::Colour::fromRGB(147, 197, 253),
                                             juce::Colour::fromRGB(147, 197, 253),
                                             juce::Colour::fromRGB(59, 130, 246).withAlpha(0.4f));
        }
    }

    if (automixQueueView != nullptr)
        automixQueueView->updateContent();

    repaint();
}

void LibraryComponent::navigateBrowser(int delta)
{
    // P78: en modo YouTube la rueda navega los resultados de la vista YT.
    if (currentMode == LibraryMode::YouTube && youtubeView != nullptr)
    {
        youtubeView->navigateResults(delta);
        return;
    }

    // P88: en modo USB la rueda navega carpetas o pistas de la vista USB.
    if (currentMode == LibraryMode::USB && usbView != nullptr)
    {
        usbView->browseNavigate(delta);
        return;
    }

    if (isBrowsingFolders)
    {
        folderTree.navigateFolders(delta);
    }
    else
    {
        int numRows = getNumRows();
        if (numRows <= 0)
            return;

        int curRow = table.getSelectedRow();
        if (curRow < 0)
            curRow = 0;
        else
            curRow = juce::jlimit(0, numRows - 1, curRow + delta);

        table.selectRow(curRow, false, true);
        table.scrollToEnsureRowIsOnscreen(curRow);
    }
    repaint();
}

void LibraryComponent::handleBrowseClick()
{
    // P78: enter (browser_push) en YouTube dispara la búsqueda del texto actual.
    if (currentMode == LibraryMode::YouTube && youtubeView != nullptr)
    {
        youtubeView->runSearchFromBox();
        return;
    }

    // P88: push en USB alterna el foco carpeta↔tabla de la vista USB.
    if (currentMode == LibraryMode::USB && usbView != nullptr)
    {
        usbView->browsePush();
        return;
    }

    if (isBrowsingFolders)
    {
        // If current folder has subfolders: expand/collapse it
        bool expandedOrCollapsed = folderTree.toggleExpandCurrentFolder();
        if (!expandedOrCollapsed)
        {
            // Leaf folder: switch focus directly to track table
            isBrowsingFolders = false;
            if (table.getSelectedRow() < 0 && getNumRows() > 0)
            {
                table.selectRow(0, false, true);
                table.scrollToEnsureRowIsOnscreen(0);
            }
        }
    }
    else
    {
        // In song list: toggle back to browsing folder tree
        isBrowsingFolders = true;
    }
    repaint();
}

juce::File LibraryComponent::getSelectedTrackFile() const
{
    int row = table.getSelectedRow();
    if (row >= 0 && row < static_cast<int>(filteredTracks.size()))
    {
        return filteredTracks[static_cast<size_t>(row)].file;
    }
    if (!filteredTracks.empty())
    {
        return filteredTracks[0].file;
    }
    return {};
}

void LibraryComponent::loadSelectedTrack(int deckIndex)
{
    // P78: load d1/d2 en YouTube carga el resultado resaltado en el deck.
    if (currentMode == LibraryMode::YouTube && youtubeView != nullptr)
    {
        youtubeView->loadSelectedToDeck(deckIndex);
        return;
    }

    // P88: load d1/d2 en USB carga la pista seleccionada de la vista USB.
    if (currentMode == LibraryMode::USB && usbView != nullptr)
    {
        usbView->browseLoad(deckIndex);
        return;
    }

    int row = table.getSelectedRow();
    if (row < 0 && !filteredTracks.empty())
    {
        row = 0;
        table.selectRow(0, false, true);
    }

    if (row >= 0 && row < static_cast<int>(filteredTracks.size()) && onLoadTrack)
    {
        onLoadTrack(deckIndex, filteredTracks[static_cast<size_t>(row)].file);
    }
}

void LibraryComponent::updateTrackBpmAndKey(const juce::File& file, double bpm, const juce::String& key, double duration)
{
    if (bpm <= 0.0 && (key.isEmpty() || key == "--") && duration <= 0.0)
        return;

    LibraryCacheManager::getInstance().updateBpmAndKey(file, bpm, key, duration);

    bool updated = false;
    for (auto& t : allTracks)
    {
        if (t.file == file)
        {
            if (bpm > 0.0) t.bpm = bpm;
            if (key.isNotEmpty() && key != "--") t.key = key;
            if (duration > 0.0) t.duration = duration;
            updated = true;
            break;
        }
    }

    for (auto& t : filteredTracks)
    {
        if (t.file == file)
        {
            if (bpm > 0.0) t.bpm = bpm;
            if (key.isNotEmpty() && key != "--") t.key = key;
            if (duration > 0.0) t.duration = duration;
            updated = true;
            break;
        }
    }

    for (auto& t : automixQueue)
    {
        if (t.file == file)
        {
            if (bpm > 0.0) t.bpm = bpm;
            if (key.isNotEmpty() && key != "--") t.key = key;
            if (duration > 0.0) t.duration = duration;
            updated = true;
            break;
        }
    }

    if (updated)
    {
        tableNeedsRepaint = true;
        if (!isTimerRunning())
            startTimer(500);
    }
}

void LibraryComponent::updateTrackStructure(const juce::File& file, const juce::String& signature,
                                            const std::vector<TrackSection>& sections)
{
    bool updated = false;
    for (auto* list : { &allTracks, &filteredTracks, &automixQueue })
    {
        for (auto& t : *list)
        {
            if (t.file == file)
            {
                t.structureSignature = signature;
                t.sections = sections;
                updated = true;
                break;
            }
        }
    }

    if (updated)
    {
        // Si el orden activo es ESTRUCTURA las filas pueden cambiar de sitio.
        applySorting();
        tableNeedsRepaint = true;
        if (!isTimerRunning())
            startTimer(500);
    }
}

void LibraryComponent::updateTrackBpm(const juce::File& file, double bpm)
{
    if (bpm <= 0.0)
        return;
    updateTrackBpmAndKey(file, bpm, {});
}

void LibraryComponent::updateTrackKey(const juce::File& file, const juce::String& key)
{
    if (key.isEmpty() || key == "--")
        return;
    updateTrackBpmAndKey(file, 0.0, key);
}


