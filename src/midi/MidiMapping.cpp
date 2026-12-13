#include "MidiMapping.h"

namespace
{
struct ProfileBinding
{
    const char* actionId;
    MidiMessageType type;
    int channel;
    int number;
};

// Tabla de la familia Denon MC (MC2000 / MC3000 / DN-SC2000).
// Fuente: preset oficial de Mixxx "res/controllers/Denon MC3000.midi.xml".
// Deck A = canal MIDI 1, Deck B = canal MIDI 3 (el DN-SC2000 usa el 2 para la
// Deck B; ese alias se resuelve en MidiManager antes de buscar el binding).
const std::vector<ProfileBinding>& getDenonTable()
{
    static const std::vector<ProfileBinding> table = {
        // Transporte
        { "deck1_play",     MidiMessageType::NoteOn,    DenonMidi::kDeckAChannel, DenonMidi::kPlay },
        { "deck1_cue",      MidiMessageType::NoteOn,    DenonMidi::kDeckAChannel, DenonMidi::kCue },
        { "deck1_range",    MidiMessageType::NoteOn,    DenonMidi::kDeckAChannel, DenonMidi::kKeylock },
        { "deck1_tempo",    MidiMessageType::PitchBend, DenonMidi::kDeckAChannel, 0 },
        { "deck1_jog_ring", MidiMessageType::CC,        DenonMidi::kDeckAChannel, DenonMidi::kJog },
        { "deck2_play",     MidiMessageType::NoteOn,    DenonMidi::kDeckBChannel, DenonMidi::kPlay },
        { "deck2_cue",      MidiMessageType::NoteOn,    DenonMidi::kDeckBChannel, DenonMidi::kCue },
        { "deck2_range",    MidiMessageType::NoteOn,    DenonMidi::kDeckBChannel, DenonMidi::kKeylock },
        { "deck2_tempo",    MidiMessageType::PitchBend, DenonMidi::kDeckBChannel, 0 },
        { "deck2_jog_ring", MidiMessageType::CC,        DenonMidi::kDeckBChannel, DenonMidi::kJog },
        // Mezclador
        { "mixer_fader_d1",   MidiMessageType::CC,   DenonMidi::kDeckAChannel, DenonMidi::kVolumeA },
        { "mixer_fader_d2",   MidiMessageType::CC,   DenonMidi::kDeckBChannel, DenonMidi::kVolumeB },
        { "mixer_crossfader", MidiMessageType::CC,   DenonMidi::kDeckAChannel, DenonMidi::kCrossfader },
        { "mixer_master_vol", MidiMessageType::CC,   DenonMidi::kMasterChannel, DenonMidi::kMasterVolume },
        { "mixer_phones_vol", MidiMessageType::CC,   DenonMidi::kMasterChannel, DenonMidi::kHeadphonesVolume },
        { "mixer_cue_d1",     MidiMessageType::NoteOn, DenonMidi::kDeckAChannel, DenonMidi::kPflA },
        { "mixer_cue_d2",     MidiMessageType::NoteOn, DenonMidi::kDeckBChannel, DenonMidi::kPflB },
        // EQ / trim
        { "eq_gain_d1", MidiMessageType::CC, DenonMidi::kDeckAChannel, DenonMidi::kTrimA },
        { "eq_high_d1", MidiMessageType::CC, DenonMidi::kDeckAChannel, DenonMidi::kHighA },
        { "eq_mid_d1",  MidiMessageType::CC, DenonMidi::kDeckAChannel, DenonMidi::kMidA },
        { "eq_low_d1",  MidiMessageType::CC, DenonMidi::kDeckAChannel, DenonMidi::kLowA },
        { "eq_gain_d2", MidiMessageType::CC, DenonMidi::kDeckBChannel, DenonMidi::kTrimB },
        { "eq_high_d2", MidiMessageType::CC, DenonMidi::kDeckBChannel, DenonMidi::kHighB },
        { "eq_mid_d2",  MidiMessageType::CC, DenonMidi::kDeckBChannel, DenonMidi::kMidB },
        { "eq_low_d2",  MidiMessageType::CC, DenonMidi::kDeckBChannel, DenonMidi::kLowB },
        // Hot cues
        { "pad_hotcue1_d1", MidiMessageType::NoteOn, DenonMidi::kDeckAChannel, DenonMidi::kHotCue1 },
        { "pad_hotcue2_d1", MidiMessageType::NoteOn, DenonMidi::kDeckAChannel, DenonMidi::kHotCue2 },
        { "pad_hotcue3_d1", MidiMessageType::NoteOn, DenonMidi::kDeckAChannel, DenonMidi::kHotCue3 },
        { "pad_hotcue4_d1", MidiMessageType::NoteOn, DenonMidi::kDeckAChannel, DenonMidi::kHotCue4 },
        { "pad_hotcue1_d2", MidiMessageType::NoteOn, DenonMidi::kDeckBChannel, DenonMidi::kHotCue1 },
        { "pad_hotcue2_d2", MidiMessageType::NoteOn, DenonMidi::kDeckBChannel, DenonMidi::kHotCue2 },
        { "pad_hotcue3_d2", MidiMessageType::NoteOn, DenonMidi::kDeckBChannel, DenonMidi::kHotCue3 },
        { "pad_hotcue4_d2", MidiMessageType::NoteOn, DenonMidi::kDeckBChannel, DenonMidi::kHotCue4 },
        // Navegación: el load vive en el canal 1 (notas 98 / 99). La perilla de
        // browse (CC 84) la resuelve el bloque de hardware Denon porque su
        // encoder envía 0/127 en vez de valores relativos centrados en 64.
        { "browser_load_d1", MidiMessageType::NoteOn, DenonMidi::kDeckAChannel, DenonMidi::kLoadDeck1 },
        { "browser_load_d2", MidiMessageType::NoteOn, DenonMidi::kDeckAChannel, DenonMidi::kLoadDeck2 }
    };
    return table;
}

// Acciones que la familia Denon no tiene: se dejan sin asignación para que no
// capturen mensajes de la controladora (el Denon no tiene key shift, sync por
// nota, filtro LPF/HPF, platter con scratch ni pads de performance).
const std::vector<const char*>& getDenonClearedActions()
{
    static const std::vector<const char*> ids = {
        "deck1_sync", "deck2_sync",
        "deck1_keyshift_up", "deck1_keyshift_down", "deck1_keyshift_reset",
        "deck2_keyshift_up", "deck2_keyshift_down", "deck2_keyshift_reset",
        "deck1_jog_platter", "deck2_jog_platter",
        "eq_filter_d1", "eq_filter_d2",
        "browser_push",
        "pad_jumpback_d1", "pad_jumpfwd_d1", "pad_roll_d1", "pad_slip_d1",
        "pad_jumpback_d2", "pad_jumpfwd_d2", "pad_roll_d2", "pad_slip_d2",
        "pad_stems_active_d1", "pad_stem_vocals_d1", "pad_stem_drums_d1", "pad_stem_bass_d1", "pad_stem_other_d1",
        "pad_stems_active_d2", "pad_stem_vocals_d2", "pad_stem_drums_d2", "pad_stem_bass_d2", "pad_stem_other_d2"
    };
    return ids;
}
}

MidiMappingManager::MidiMappingManager()
{
    initialiseDefaultDefinitions();
    loadFromUserFile();
}

void MidiMappingManager::initialiseDefaultDefinitions()
{
    actions.clear();

    // P48 fix CA4: los literales se reciben como char* y se decodifican como
    // UTF-8. juce::String(const char*) trata los bytes >127 como Latin-1, lo
    // que dejaba "Atrás" como "AtrÃ¡s" y rompía la búsqueda sin acentos.
    auto add = [this](const juce::String& id,
                      const char* es,
                      const char* en,
                      MidiActionCategory cat,
                      int deck,
                      MidiMessageType defType,
                      int defCh,
                      int defNum)
    {
        MidiActionDefinition def;
        def.id = id;
        def.nameEs = juce::String::fromUTF8(es);
        def.nameEn = juce::String::fromUTF8(en);
        def.category = cat;
        def.deckIndex = deck;
        def.defaultBinding = { defType, defCh, defNum };
        def.factoryBinding = def.defaultBinding;
        def.binding = def.defaultBinding;
        actions.push_back(def);
    };

    // -------------------------------------------------------------------------
    // 1. TRANSPORTE - DECK 1
    // -------------------------------------------------------------------------
    add("deck1_play", "Play / Pause", "Play / Pause", MidiActionCategory::Transport, 0, MidiMessageType::NoteOn, 1, 11);
    add("deck1_cue", "Cue", "Cue", MidiActionCategory::Transport, 0, MidiMessageType::NoteOn, 1, 12);
    add("deck1_sync", "Sync Tempo", "Sync Tempo", MidiActionCategory::Transport, 0, MidiMessageType::NoteOn, 1, 88);
    add("deck1_range", "KeyLock / Rango Pitch", "KeyLock / Pitch Range", MidiActionCategory::Transport, 0, MidiMessageType::NoteOn, 1, 96);
    add("deck1_keyshift_up", "Key Shift +1 (Deck 1)", "Key Shift +1 (Deck 1)", MidiActionCategory::Transport, 0, MidiMessageType::NoteOn, 1, 97);
    add("deck1_keyshift_down", "Key Shift -1 (Deck 1)", "Key Shift -1 (Deck 1)", MidiActionCategory::Transport, 0, MidiMessageType::NoteOn, 1, 98);
    add("deck1_keyshift_reset", "Key Shift Reset (Deck 1)", "Key Shift Reset (Deck 1)", MidiActionCategory::Transport, 0, MidiMessageType::NoteOn, 1, 99);
    add("deck1_tempo", "Fader de Pitch (Tempo)", "Pitch (Tempo) Fader", MidiActionCategory::Transport, 0, MidiMessageType::PitchBend, 1, 0);
    add("deck1_jog_ring", "Jog Wheel Anillo (Pitch Bend)", "Jog Wheel Outer Ring (Nudge)", MidiActionCategory::Transport, 0, MidiMessageType::CC, 1, 33);
    add("deck1_jog_platter", "Jog Wheel Platter (Scratch)", "Jog Wheel Platter (Scratch)", MidiActionCategory::Transport, 0, MidiMessageType::CC, 1, 34);

    // -------------------------------------------------------------------------
    // 2. TRANSPORTE - DECK 2
    // -------------------------------------------------------------------------
    add("deck2_play", "Play / Pause", "Play / Pause", MidiActionCategory::Transport, 1, MidiMessageType::NoteOn, 2, 11);
    add("deck2_cue", "Cue", "Cue", MidiActionCategory::Transport, 1, MidiMessageType::NoteOn, 2, 12);
    add("deck2_sync", "Sync Tempo", "Sync Tempo", MidiActionCategory::Transport, 1, MidiMessageType::NoteOn, 2, 88);
    add("deck2_range", "KeyLock / Rango Pitch", "KeyLock / Pitch Range", MidiActionCategory::Transport, 1, MidiMessageType::NoteOn, 2, 96);
    add("deck2_keyshift_up", "Key Shift +1 (Deck 2)", "Key Shift +1 (Deck 2)", MidiActionCategory::Transport, 1, MidiMessageType::NoteOn, 2, 97);
    add("deck2_keyshift_down", "Key Shift -1 (Deck 2)", "Key Shift -1 (Deck 2)", MidiActionCategory::Transport, 1, MidiMessageType::NoteOn, 2, 98);
    add("deck2_keyshift_reset", "Key Shift Reset (Deck 2)", "Key Shift Reset (Deck 2)", MidiActionCategory::Transport, 1, MidiMessageType::NoteOn, 2, 99);
    add("deck2_tempo", "Fader de Pitch (Tempo)", "Pitch (Tempo) Fader", MidiActionCategory::Transport, 1, MidiMessageType::PitchBend, 2, 0);
    add("deck2_jog_ring", "Jog Wheel Anillo (Pitch Bend)", "Jog Wheel Outer Ring (Nudge)", MidiActionCategory::Transport, 1, MidiMessageType::CC, 2, 33);
    add("deck2_jog_platter", "Jog Wheel Platter (Scratch)", "Jog Wheel Platter (Scratch)", MidiActionCategory::Transport, 1, MidiMessageType::CC, 2, 34);

    // F5: frase (sección detectada). Sin control físico de fábrica: el usuario
    // los asigna con Learn o los importa de un mapping externo.
    add("deck1_phrase_loop", "Loop de Sección (Deck 1)", "Section Loop (Deck 1)", MidiActionCategory::Transport, 0, MidiMessageType::None, 0, -1);
    add("deck1_phrase_fwd", "Salir a Sección +1 (Deck 1)", "Jump to Next Section (Deck 1)", MidiActionCategory::Transport, 0, MidiMessageType::None, 0, -1);
    add("deck1_phrase_back", "Salir a Sección -1 (Deck 1)", "Jump to Previous Section (Deck 1)", MidiActionCategory::Transport, 0, MidiMessageType::None, 0, -1);
    add("deck2_phrase_loop", "Loop de Sección (Deck 2)", "Section Loop (Deck 2)", MidiActionCategory::Transport, 1, MidiMessageType::None, 0, -1);
    add("deck2_phrase_fwd", "Salir a Sección +1 (Deck 2)", "Jump to Next Section (Deck 2)", MidiActionCategory::Transport, 1, MidiMessageType::None, 0, -1);
    add("deck2_phrase_back", "Salir a Sección -1 (Deck 2)", "Jump to Previous Section (Deck 2)", MidiActionCategory::Transport, 1, MidiMessageType::None, 0, -1);

    // F7: pre-triggering en la capa Shift (sin control de fábrica; Learn).
    add("deck1_queue_jump_drop", "Pre-cargar Salto al Drop (Deck 1)", "Queue Jump to Drop (Deck 1)", MidiActionCategory::Transport, 0, MidiMessageType::None, 0, -1);
    actions.back().requiresShift = true;
    add("deck1_queue_loop_section", "Pre-cargar Loop de Sección (Deck 1)", "Queue Section Loop (Deck 1)", MidiActionCategory::Transport, 0, MidiMessageType::None, 0, -1);
    actions.back().requiresShift = true;
    add("deck1_stop_at_boundary", "Detener al Borde de Sección (Deck 1)", "Stop at Section Boundary (Deck 1)", MidiActionCategory::Transport, 0, MidiMessageType::None, 0, -1);
    actions.back().requiresShift = true;
    add("deck2_queue_jump_drop", "Pre-cargar Salto al Drop (Deck 2)", "Queue Jump to Drop (Deck 2)", MidiActionCategory::Transport, 1, MidiMessageType::None, 0, -1);
    actions.back().requiresShift = true;
    add("deck2_queue_loop_section", "Pre-cargar Loop de Sección (Deck 2)", "Queue Section Loop (Deck 2)", MidiActionCategory::Transport, 1, MidiMessageType::None, 0, -1);
    actions.back().requiresShift = true;
    add("deck2_stop_at_boundary", "Detener al Borde de Sección (Deck 2)", "Stop at Section Boundary (Deck 2)", MidiActionCategory::Transport, 1, MidiMessageType::None, 0, -1);
    actions.back().requiresShift = true;
    add("deck1_start_at_boundary", "Arrancar al Borde del Otro Deck (Deck 1)", "Start at Other Deck Boundary (Deck 1)", MidiActionCategory::Transport, 0, MidiMessageType::None, 0, -1);
    actions.back().requiresShift = true;
    add("deck2_start_at_boundary", "Arrancar al Borde del Otro Deck (Deck 2)", "Start at Other Deck Boundary (Deck 2)", MidiActionCategory::Transport, 1, MidiMessageType::None, 0, -1);
    actions.back().requiresShift = true;

    // -------------------------------------------------------------------------
    // 3. MEZCLADOR
    // -------------------------------------------------------------------------
    add("mixer_fader_d1", "Fader Volumen Canal 1", "Channel 1 Volume Fader", MidiActionCategory::Mixer, 0, MidiMessageType::CC, 1, 19);
    add("mixer_fader_d2", "Fader Volumen Canal 2", "Channel 2 Volume Fader", MidiActionCategory::Mixer, 1, MidiMessageType::CC, 2, 19);
    add("mixer_crossfader", "Crossfader", "Crossfader", MidiActionCategory::Mixer, -1, MidiMessageType::CC, 7, 31);
    add("mixer_master_vol", "Volumen Master", "Master Volume", MidiActionCategory::Mixer, -1, MidiMessageType::CC, 0, 14);
    add("mixer_phones_vol", "Volumen Auriculares", "Headphones Volume", MidiActionCategory::Mixer, -1, MidiMessageType::CC, 7, 5);
    add("mixer_phones_mix", "Mezcla Cue/Master Auriculares", "Headphones Cue/Master Mix", MidiActionCategory::Mixer, -1, MidiMessageType::CC, 7, 37);
    add("mixer_cue_d1", "Preescucha Auriculares (PFL 1)", "Headphone Cue (PFL 1)", MidiActionCategory::Mixer, 0, MidiMessageType::NoteOn, 1, 84);
    add("mixer_cue_d2", "Preescucha Auriculares (PFL 2)", "Headphone Cue (PFL 2)", MidiActionCategory::Mixer, 1, MidiMessageType::NoteOn, 2, 84);

    // -------------------------------------------------------------------------
    // 4. ECUALIZADOR Y FILTROS
    // -------------------------------------------------------------------------
    add("eq_gain_d1", "Gain / Trim Canal 1", "Channel 1 Gain / Trim", MidiActionCategory::EQ, 0, MidiMessageType::CC, 1, 4);
    add("eq_high_d1", "Ecualizador Agudos (High) Canal 1", "Channel 1 High EQ", MidiActionCategory::EQ, 0, MidiMessageType::CC, 1, 7);
    add("eq_mid_d1", "Ecualizador Medios (Mid) Canal 1", "Channel 1 Mid EQ", MidiActionCategory::EQ, 0, MidiMessageType::CC, 1, 11);
    add("eq_low_d1", "Ecualizador Graves (Low) Canal 1", "Channel 1 Low EQ", MidiActionCategory::EQ, 0, MidiMessageType::CC, 1, 15);
    add("eq_filter_d1", "Filtro LPF/HPF Canal 1", "Channel 1 Filter", MidiActionCategory::EQ, 0, MidiMessageType::CC, 7, 23);

    add("eq_gain_d2", "Gain / Trim Canal 2", "Channel 2 Gain / Trim", MidiActionCategory::EQ, 1, MidiMessageType::CC, 2, 4);
    add("eq_high_d2", "Ecualizador Agudos (High) Canal 2", "Channel 2 High EQ", MidiActionCategory::EQ, 1, MidiMessageType::CC, 2, 7);
    add("eq_mid_d2", "Ecualizador Medios (Mid) Canal 2", "Channel 2 Mid EQ", MidiActionCategory::EQ, 1, MidiMessageType::CC, 2, 11);
    add("eq_low_d2", "Ecualizador Graves (Low) Canal 2", "Channel 2 Low EQ", MidiActionCategory::EQ, 1, MidiMessageType::CC, 2, 15);
    add("eq_filter_d2", "Filtro LPF/HPF Canal 2", "Channel 2 Filter", MidiActionCategory::EQ, 1, MidiMessageType::CC, 7, 24);

    // -------------------------------------------------------------------------
    // 5. PADS Y HOT CUES
    // -------------------------------------------------------------------------
    add("pad_hotcue1_d1", "Hot Cue 1 (Deck 1)", "Hot Cue 1 (Deck 1)", MidiActionCategory::Pads, 0, MidiMessageType::NoteOn, 8, 0);
    add("pad_hotcue2_d1", "Hot Cue 2 (Deck 1)", "Hot Cue 2 (Deck 1)", MidiActionCategory::Pads, 0, MidiMessageType::NoteOn, 8, 1);
    add("pad_hotcue3_d1", "Hot Cue 3 (Deck 1)", "Hot Cue 3 (Deck 1)", MidiActionCategory::Pads, 0, MidiMessageType::NoteOn, 8, 2);
    add("pad_hotcue4_d1", "Hot Cue 4 (Deck 1)", "Hot Cue 4 (Deck 1)", MidiActionCategory::Pads, 0, MidiMessageType::NoteOn, 8, 3);

    add("pad_hotcue1_d2", "Hot Cue 1 (Deck 2)", "Hot Cue 1 (Deck 2)", MidiActionCategory::Pads, 1, MidiMessageType::NoteOn, 9, 0);
    add("pad_hotcue2_d2", "Hot Cue 2 (Deck 2)", "Hot Cue 2 (Deck 2)", MidiActionCategory::Pads, 1, MidiMessageType::NoteOn, 9, 1);
    add("pad_hotcue3_d2", "Hot Cue 3 (Deck 2)", "Hot Cue 3 (Deck 2)", MidiActionCategory::Pads, 1, MidiMessageType::NoteOn, 9, 2);
    add("pad_hotcue4_d2", "Hot Cue 4 (Deck 2)", "Hot Cue 4 (Deck 2)", MidiActionCategory::Pads, 1, MidiMessageType::NoteOn, 9, 3);

    // F4: cues 5-8 viven en la capa Shift — SHIFT + pads 1-4 (misma fila de
    // pads). En el DDJ-SB2 el botón SHIFT no cambia la nota del pad: la
    // software layer decide según el estado de SHIFT.
    for (int i = 5; i <= 8; ++i)
    {
        add("pad_hotcue" + juce::String(i) + "_d1",
            (juce::String("Hot Cue ") + juce::String(i) + " (Deck 1)").toRawUTF8(),
            (juce::String("Hot Cue ") + juce::String(i) + " (Deck 1)").toRawUTF8(),
            MidiActionCategory::Pads, 0, MidiMessageType::NoteOn, 8, i - 5);
        actions.back().requiresShift = true;

        add("pad_hotcue" + juce::String(i) + "_d2",
            (juce::String("Hot Cue ") + juce::String(i) + " (Deck 2)").toRawUTF8(),
            (juce::String("Hot Cue ") + juce::String(i) + " (Deck 2)").toRawUTF8(),
            MidiActionCategory::Pads, 1, MidiMessageType::NoteOn, 9, i - 5);
        actions.back().requiresShift = true;
    }

    // P15: performance (beat jump usa el size selector de la UI; roll es hold)
    add("pad_jumpback_d1", "Beat Jump Atrás (Deck 1)", "Beat Jump Back (Deck 1)", MidiActionCategory::Pads, 0, MidiMessageType::NoteOn, 8, 4);
    add("pad_jumpfwd_d1", "Beat Jump Adelante (Deck 1)", "Beat Jump Forward (Deck 1)", MidiActionCategory::Pads, 0, MidiMessageType::NoteOn, 8, 5);
    add("pad_roll_d1", "Loop Roll (mantener, Deck 1)", "Loop Roll (hold, Deck 1)", MidiActionCategory::Pads, 0, MidiMessageType::NoteOn, 8, 6);
    add("pad_slip_d1", "Slip Mode (Deck 1)", "Slip Mode (Deck 1)", MidiActionCategory::Pads, 0, MidiMessageType::NoteOn, 8, 7);

    add("pad_jumpback_d2", "Beat Jump Atrás (Deck 2)", "Beat Jump Back (Deck 2)", MidiActionCategory::Pads, 1, MidiMessageType::NoteOn, 9, 4);
    add("pad_jumpfwd_d2", "Beat Jump Adelante (Deck 2)", "Beat Jump Forward (Deck 2)", MidiActionCategory::Pads, 1, MidiMessageType::NoteOn, 9, 5);
    add("pad_roll_d2", "Loop Roll (mantener, Deck 2)", "Loop Roll (hold, Deck 2)", MidiActionCategory::Pads, 1, MidiMessageType::NoteOn, 9, 6);
    add("pad_slip_d2", "Slip Mode (Deck 2)", "Slip Mode (Deck 2)", MidiActionCategory::Pads, 1, MidiMessageType::NoteOn, 9, 7);

    // P22 / P82b: stems (toggle binario de ganancia + master on/off).
    // Categoría propia "Stems" para que no se mezclen con los pads en Ajustes.
    add("pad_stems_active_d1", "Stems ON/OFF (Deck 1)", "Stems ON/OFF (Deck 1)", MidiActionCategory::Stems, 0, MidiMessageType::NoteOn, 8, 100);
    add("pad_stem_vocals_d1", "Stem Vocals (Deck 1)", "Stem Vocals (Deck 1)", MidiActionCategory::Stems, 0, MidiMessageType::NoteOn, 8, 101);
    add("pad_stem_drums_d1", "Stem Drums (Deck 1)", "Stem Drums (Deck 1)", MidiActionCategory::Stems, 0, MidiMessageType::NoteOn, 8, 102);
    add("pad_stem_bass_d1", "Stem Bass (Deck 1)", "Stem Bass (Deck 1)", MidiActionCategory::Stems, 0, MidiMessageType::NoteOn, 8, 103);
    add("pad_stem_other_d1", "Stem Other (Deck 1)", "Stem Other (Deck 1)", MidiActionCategory::Stems, 0, MidiMessageType::NoteOn, 8, 104);

    add("pad_stems_active_d2", "Stems ON/OFF (Deck 2)", "Stems ON/OFF (Deck 2)", MidiActionCategory::Stems, 1, MidiMessageType::NoteOn, 9, 100);
    add("pad_stem_vocals_d2", "Stem Vocals (Deck 2)", "Stem Vocals (Deck 2)", MidiActionCategory::Stems, 1, MidiMessageType::NoteOn, 9, 101);
    add("pad_stem_drums_d2", "Stem Drums (Deck 2)", "Stem Drums (Deck 2)", MidiActionCategory::Stems, 1, MidiMessageType::NoteOn, 9, 102);
    add("pad_stem_bass_d2", "Stem Bass (Deck 2)", "Stem Bass (Deck 2)", MidiActionCategory::Stems, 1, MidiMessageType::NoteOn, 9, 103);
    add("pad_stem_other_d2", "Stem Other (Deck 2)", "Stem Other (Deck 2)", MidiActionCategory::Stems, 1, MidiMessageType::NoteOn, 9, 104);

    // -------------------------------------------------------------------------
    // 6. BIBLIOTECA Y NAVEGACIÓN
    // -------------------------------------------------------------------------
    add("browser_rotate", "Girar Perilla Navegación (Scroll)", "Browse Knob (Scroll Tracks)", MidiActionCategory::Browser, -1, MidiMessageType::CC, 7, 64);
    add("browser_push", "Pulsar Perilla Navegación", "Browse Knob Push (Enter/Toggle)", MidiActionCategory::Browser, -1, MidiMessageType::NoteOn, 7, 65);
    add("browser_load_d1", "Cargar en Deck 1", "Load to Deck 1", MidiActionCategory::Browser, 0, MidiMessageType::NoteOn, 7, 70);
    add("browser_load_d2", "Cargar en Deck 2", "Load to Deck 2", MidiActionCategory::Browser, 1, MidiMessageType::NoteOn, 7, 71);

    // P78: Sampler por controladora (defaults para mapeo genérico).
    add("toggle_sampler", "Alternar panel Sampler", "Toggle Sampler Panel", MidiActionCategory::Browser, -1, MidiMessageType::NoteOn, 1, 34);
    for (int i = 0; i < 4; ++i)
        add("sampler_pad" + juce::String(i + 1),
            (juce::String("Preen sampler ") + juce::String(i + 1)).toRawUTF8(),
            (juce::String("Sampler pad ") + juce::String(i + 1)).toRawUTF8(),
            MidiActionCategory::Pads, 0, MidiMessageType::NoteOn, 8, 48 + i);
    for (int i = 0; i < 4; ++i)
        add("sampler_pad" + juce::String(i + 5),
            (juce::String("Segundo sampler ") + juce::String(i + 5)).toRawUTF8(),
            (juce::String("Sampler pad ") + juce::String(i + 5)).toRawUTF8(),
            MidiActionCategory::Pads, 1, MidiMessageType::NoteOn, 9, 48 + i);
}

const MidiActionDefinition* MidiMappingManager::findAction(const juce::String& id) const
{
    for (const auto& a : actions)
    {
        if (a.id == id)
            return &a;
    }
    return nullptr;
}

MidiActionDefinition* MidiMappingManager::findAction(const juce::String& id)
{
    for (auto& a : actions)
    {
        if (a.id == id)
            return &a;
    }
    return nullptr;
}

const MidiActionDefinition* MidiMappingManager::matchMessage(const juce::MidiMessage& msg, bool shiftHeld) const
{
    for (const auto& a : actions)
    {
        if (a.requiresShift != shiftHeld)
            continue;
        if (a.binding.matches(msg))
            return &a;
    }
    return nullptr;
}

void MidiMappingManager::startLearning(const juce::String& actionId)
{
    if (findAction(actionId) != nullptr)
    {
        learningActive = true;
        learningActionId = actionId;

        if (onLearningStarted)
            onLearningStarted(actionId);
    }
}

void MidiMappingManager::cancelLearning()
{
    if (learningActive)
    {
        learningActive = false;
        juce::String prevId = learningActionId;
        learningActionId = {};

        if (onLearningFinished)
            onLearningFinished(prevId, {});
    }
}

bool MidiMappingManager::processLearningMessage(const juce::MidiMessage& msg, bool shiftHeld)
{
    if (!learningActive || learningActionId.isEmpty())
        return false;

    MidiBinding newBinding;
    if (msg.isNoteOn())
    {
        newBinding.type = MidiMessageType::NoteOn;
        newBinding.channel = msg.getChannel();
        newBinding.number = msg.getNoteNumber();
    }
    else if (msg.isController())
    {
        newBinding.type = MidiMessageType::CC;
        newBinding.channel = msg.getChannel();
        newBinding.number = msg.getControllerNumber();
    }
    else if (msg.isPitchWheel())
    {
        newBinding.type = MidiMessageType::PitchBend;
        newBinding.channel = msg.getChannel();
        newBinding.number = 0;
    }
    else
    {
        return false;
    }

    juce::String targetId = learningActionId;
    learningActive = false;
    learningActionId = {};

    // A1: findAction() puede devolver nullptr (preset importado a mitad de un
    // Learn, o acción borrada entretanto). Antes se desreferenciaba sin comprobar
    // y además se buscaba dos veces. Si no existe el objetivo no hay nada que
    // aprender: se termina el Learn sin tocar el preset.
    auto* action = findAction(targetId);
    if (action == nullptr)
        return false;

    action->requiresShift = shiftHeld;
    setBinding(targetId, newBinding);

    if (onLearningFinished)
        onLearningFinished(targetId, action->binding);

    saveToUserFile();
    return true;
}

void MidiMappingManager::setBinding(const juce::String& actionId, const MidiBinding& binding)
{
    if (auto* a = findAction(actionId))
    {
        a->binding = binding;
        if (profile == MidiControllerFamily::PioneerDDJ && actionId == "mixer_phones_mix"
            && binding == MidiBinding { MidiMessageType::CC, 7, 37 })
            a->binding.number = 5;
        if (onMappingChanged)
            onMappingChanged();
    }
}

void MidiMappingManager::setShiftBinding(const MidiBinding& binding)
{
    shiftBinding = binding;
    shiftBindingCustom = binding.isValid();
    saveToUserFile();
    if (onMappingChanged)
        onMappingChanged();
}

void MidiMappingManager::clearBinding(const juce::String& actionId)
{
    if (auto* a = findAction(actionId))
    {
        a->binding.clear();
        saveToUserFile();
        if (onMappingChanged)
            onMappingChanged();
    }
}

void MidiMappingManager::resetToDefaults()
{
    for (auto& a : actions)
    {
        a.binding = a.defaultBinding;
    }
    saveToUserFile();
    if (onMappingChanged)
        onMappingChanged();
}

// P34: default de una acción según la familia de controladora activa.
MidiBinding MidiMappingManager::resolveDefaultBinding(MidiControllerFamily family, const juce::String& actionId) const
{
    if (family == MidiControllerFamily::PioneerDDJ)
    {
        // MIX sends CC5/CC37 as one 14-bit control; LEVEL is hardware-only.
        if (actionId == "mixer_phones_vol")
            return {};
        if (actionId == "mixer_phones_mix")
            return { MidiMessageType::CC, 7, 5 };
    }

    if (family == MidiControllerFamily::DenonMC)
    {
        for (const auto& e : getDenonTable())
            if (actionId == e.actionId)
                return MidiBinding { e.type, e.channel, e.number };

        for (const auto* clearedId : getDenonClearedActions())
            if (actionId == clearedId)
                return MidiBinding {};
    }

    if (const auto* a = findAction(actionId))
        return a->factoryBinding;

    return {};
}

// F4: botón SHIFT de los DDJ. Fuente: preset Mixxx "Pioneer DDJ-SB2.midi.xml"
// (nota 0x3F en el canal del deck; canal 0 = cualquiera de los dos decks).
// En la familia Denon no hay nota SHIFT fiable: queda sin asignar para que el
// usuario la capture con Learn si su firmware la expone.
MidiBinding MidiMappingManager::resolveDefaultShiftBinding(MidiControllerFamily family) const
{
    if (family == MidiControllerFamily::PioneerDDJ)
        return { MidiMessageType::NoteOn, 0, 63 };

    return {};
}

void MidiMappingManager::applyProfileDefaultsInternal(MidiControllerFamily family)
{
    for (auto& a : actions)
    {
        // "Sin tocar" = el binding actual sigue siendo el default vigente.
        const bool untouched = (a.binding == a.defaultBinding);
        a.defaultBinding = resolveDefaultBinding(family, a.id);
        if (untouched)
            a.binding = a.defaultBinding;
    }

    // F4: SHIFT por defecto según la familia, salvo que el usuario lo haya
    // reasignado con Learn (en ese caso se respeta su elección).
    if (!shiftBindingCustom)
        shiftBinding = resolveDefaultShiftBinding(family);

    profile = family;
}

void MidiMappingManager::applyProfileDefaults(MidiControllerFamily family)
{
    applyProfileDefaultsInternal(family);
    saveToUserFile();
    if (onMappingChanged)
        onMappingChanged();
}

void MidiMappingManager::setProfileOverride(bool enabled, MidiControllerFamily family)
{
    profileOverrideEnabled = enabled;
    profileOverride = family;

    if (enabled)
    {
        applyProfileDefaults(family);
    }
    else
    {
        saveToUserFile();
        if (onMappingChanged)
            onMappingChanged();
    }
}

// Dos acciones chocan cuando escuchan el mismo mensaje: mismo tipo, mismo
// número y canales compatibles (iguales, o alguno en modo "cualquier canal").
bool MidiMappingManager::bindingsConflict(const MidiBinding& a, const MidiBinding& b)
{
    if (!a.isValid() || !b.isValid())
        return false;
    if (a.type != b.type || a.number != b.number)
        return false;
    if (a.channel == 0 || b.channel == 0)
        return true;
    return a.channel == b.channel;
}

std::vector<MidiMappingConflict> MidiMappingManager::findConflicts() const
{
    std::vector<MidiMappingConflict> result;

    for (size_t i = 0; i < actions.size(); ++i)
    {
        if (!actions[i].binding.isValid())
            continue;

        for (size_t j = i + 1; j < actions.size(); ++j)
        {
            if (!actions[j].binding.isValid())
                continue;

            // F4: capas distintas (normal/shift) nunca chocan entre sí.
            if (actions[i].requiresShift != actions[j].requiresShift)
                continue;

            if (bindingsConflict(actions[i].binding, actions[j].binding))
                result.push_back({ actions[i].id, actions[j].id });
        }
    }

    return result;
}

std::vector<MidiMappingConflict> MidiMappingManager::findConflictsFor(const juce::String& actionId) const
{
    std::vector<MidiMappingConflict> result;

    const auto* target = findAction(actionId);
    if (target == nullptr || !target->binding.isValid())
        return result;

    for (const auto& other : actions)
    {
        if (other.id == actionId)
            continue;

        if (other.requiresShift != target->requiresShift)
            continue;

        if (bindingsConflict(target->binding, other.binding))
            result.push_back({ actionId, other.id });
    }

    return result;
}

int MidiMappingManager::applyImportedBindings(const std::vector<std::pair<juce::String, MidiBinding>>& bindings)
{
    int applied = 0;
    for (const auto& [actionId, binding] : bindings)
    {
        if (!binding.isValid())
            continue;
        if (auto* a = findAction(actionId))
        {
            a->binding = binding;
            ++applied;
        }
    }

    if (applied > 0)
    {
        saveToUserFile();
        if (onMappingChanged)
            onMappingChanged();
    }
    return applied;
}

int MidiMappingManager::applyImportedOutputBindings(const std::vector<std::pair<juce::String, MidiBinding>>& bindings)
{
    int applied = 0;
    for (const auto& [actionId, binding] : bindings)
    {
        if (!binding.isValid())
            continue;
        outputBindings[actionId] = binding;
        ++applied;
    }

    if (applied > 0)
        saveToUserFile();
    return applied;
}

const MidiBinding* MidiMappingManager::findOutputBinding(const juce::String& actionId) const
{
    auto it = outputBindings.find(actionId);
    return (it != outputBindings.end()) ? &it->second : nullptr;
}

juce::File MidiMappingManager::getUserMappingFile() const
{
    auto appDir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                     .getChildFile("DiscNativePro");
    if (!appDir.exists())
        appDir.createDirectory();

    return appDir.getChildFile("midi_mapping.json");
}

juce::var MidiMappingManager::toVar() const
{
    auto* rootObj = new juce::DynamicObject();
    rootObj->setProperty("version", 1);
    rootObj->setProperty("name", "DiscNativePro Custom Mapping");
    rootObj->setProperty("profile", MidiControllerProfile::toString(profile));
    rootObj->setProperty("profileOverride", profileOverrideEnabled ? MidiControllerProfile::toString(profileOverride)
                                                                   : juce::String("auto"));

    juce::Array<juce::var> arr;
    for (const auto& a : actions)
    {
        auto* actObj = new juce::DynamicObject();
        actObj->setProperty("id", a.id);

        juce::String typeStr = "none";
        if (a.binding.type == MidiMessageType::NoteOn) typeStr = "note";
        else if (a.binding.type == MidiMessageType::CC) typeStr = "cc";
        else if (a.binding.type == MidiMessageType::PitchBend) typeStr = "pitchbend";

        actObj->setProperty("type", typeStr);
        actObj->setProperty("channel", a.binding.channel);
        actObj->setProperty("number", a.binding.number);
        actObj->setProperty("requiresShift", a.requiresShift);

        arr.add(juce::var(actObj));
    }

    rootObj->setProperty("mappings", arr);

    // F4: binding del botón SHIFT (capa shifted) y si es personalizado.
    juce::String shiftTypeStr = "none";
    if (shiftBinding.type == MidiMessageType::NoteOn) shiftTypeStr = "note";
    else if (shiftBinding.type == MidiMessageType::CC) shiftTypeStr = "cc";
    else if (shiftBinding.type == MidiMessageType::PitchBend) shiftTypeStr = "pitchbend";

    auto* shiftObj = new juce::DynamicObject();
    shiftObj->setProperty("type", shiftTypeStr);
    shiftObj->setProperty("channel", shiftBinding.channel);
    shiftObj->setProperty("number", shiftBinding.number);
    rootObj->setProperty("shiftBinding", juce::var(shiftObj));
    rootObj->setProperty("shiftBindingCustom", shiftBindingCustom);

    // P27: salidas (LEDs) — misma codificación que los mappings.
    juce::Array<juce::var> outArr;
    for (const auto& [actionId, b] : outputBindings)
    {
        auto* outObj = new juce::DynamicObject();
        outObj->setProperty("id", actionId);

        juce::String typeStr = "none";
        if (b.type == MidiMessageType::NoteOn) typeStr = "note";
        else if (b.type == MidiMessageType::CC) typeStr = "cc";
        else if (b.type == MidiMessageType::PitchBend) typeStr = "pitchbend";

        outObj->setProperty("type", typeStr);
        outObj->setProperty("channel", b.channel);
        outObj->setProperty("number", b.number);
        outArr.add(juce::var(outObj));
    }
    rootObj->setProperty("outputs", outArr);

    return juce::var(rootObj);
}

bool MidiMappingManager::fromVar(const juce::var& v)
{
    if (!v.isObject())
        return false;

    auto* obj = v.getDynamicObject();
    if (obj == nullptr)
        return false;

    auto mappingsVar = obj->getProperty("mappings");
    if (!mappingsVar.isArray())
        return false;

    if (auto profileVar = obj->getProperty("profile"); profileVar.isString())
        applyProfileDefaultsInternal(MidiControllerProfile::fromString(profileVar.toString()));

    auto* arr = mappingsVar.getArray();
    for (const auto& item : *arr)
    {
        if (item.isObject())
        {
            auto* itemObj = item.getDynamicObject();
            juce::String id = itemObj->getProperty("id").toString();
            juce::String typeStr = itemObj->getProperty("type").toString();
            int ch = (int)itemObj->getProperty("channel");
            int num = (int)itemObj->getProperty("number");

            MidiBinding b;
            if (typeStr == "note") b.type = MidiMessageType::NoteOn;
            else if (typeStr == "cc") b.type = MidiMessageType::CC;
            else if (typeStr == "pitchbend") b.type = MidiMessageType::PitchBend;
            else b.type = MidiMessageType::None;

            b.channel = ch;
            b.number = num;

            if (auto* a = findAction(id))
            {
                a->binding = b;
                if (itemObj->hasProperty("requiresShift"))
                    a->requiresShift = (bool) itemObj->getProperty("requiresShift");
            }
        }
    }

    if (auto outputsVar = obj->getProperty("outputs"); outputsVar.isArray())
    {
        outputBindings.clear();
        for (const auto& item : *outputsVar.getArray())
        {
            if (!item.isObject())
                continue;
            auto* itemObj = item.getDynamicObject();
            juce::String id = itemObj->getProperty("id").toString();
            juce::String typeStr = itemObj->getProperty("type").toString();

            MidiBinding b;
            if (typeStr == "note") b.type = MidiMessageType::NoteOn;
            else if (typeStr == "cc") b.type = MidiMessageType::CC;
            else if (typeStr == "pitchbend") b.type = MidiMessageType::PitchBend;

            if (b.isValid() && id.isNotEmpty())
            {
                b.channel = (int)itemObj->getProperty("channel");
                b.number = (int)itemObj->getProperty("number");
                outputBindings[id] = b;
            }
        }
    }

    // F4: binding de SHIFT guardado (o el default del perfil si no hay JSON).
    if (auto shiftVar = obj->getProperty("shiftBinding"); shiftVar.isObject())
    {
        auto* shiftObj = shiftVar.getDynamicObject();
        const juce::String typeStr = shiftObj->getProperty("type").toString();

        MidiBinding b;
        if (typeStr == "note") b.type = MidiMessageType::NoteOn;
        else if (typeStr == "cc") b.type = MidiMessageType::CC;
        else if (typeStr == "pitchbend") b.type = MidiMessageType::PitchBend;

        if (b.isValid())
        {
            b.channel = (int)shiftObj->getProperty("channel");
            b.number = (int)shiftObj->getProperty("number");
            shiftBinding = b;
        }

        shiftBindingCustom = (bool)obj->getProperty("shiftBindingCustom");
    }

    // P34: perfil de controladora. El override manual ("auto" = detección)
    // se restaura; el perfil guardado solo alinea los defaults.
    if (auto overrideVar = obj->getProperty("profileOverride"); overrideVar.isString())
    {
        const juce::String overrideText = overrideVar.toString();
        if (overrideText.isNotEmpty() && overrideText != "auto")
        {
            profileOverrideEnabled = true;
            profileOverride = MidiControllerProfile::fromString(overrideText);
        }
    }

    if (profile == MidiControllerFamily::PioneerDDJ)
    {
        auto& mixBinding = findAction("mixer_phones_mix")->binding;
        auto& volumeBinding = findAction("mixer_phones_vol")->binding;
        if (mixBinding == MidiBinding { MidiMessageType::CC, 7, 37 })
        {
            mixBinding.number = 5;
            if (volumeBinding == MidiBinding { MidiMessageType::CC, 7, 5 })
                volumeBinding.clear();
        }
    }

    if (onMappingChanged)
        onMappingChanged();

    return true;
}

bool MidiMappingManager::saveToUserFile()
{
    return exportToFile(getUserMappingFile());
}

bool MidiMappingManager::loadFromUserFile()
{
    auto file = getUserMappingFile();
    if (!file.existsAsFile())
        return false;

    return importFromFile(file);
}

bool MidiMappingManager::exportToFile(const juce::File& file)
{
    auto v = toVar();
    juce::String json = juce::JSON::toString(v, true);
    return file.replaceWithText(json);
}

bool MidiMappingManager::importFromFile(const juce::File& file)
{
    if (!file.existsAsFile())
        return false;

    juce::var parsed = juce::JSON::parse(file);
    return fromVar(parsed);
}
