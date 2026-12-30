#pragma once
#include <vector>
#include <deque>
#include <string>
#include <cstring>
#include "InstrumentPreset.h"
#include "VoiceId.h"
#include "DrumVoice.h"

// The drum sound catalogue (docs/architecture/DRUM_LIBRARY_PLAN.md).
// A sound is described once: stable id, type, origin, name, one-line
// description, and where its values live (the engine plus an index into that
// engine's preset table; for the Clap, Block, Shaker, Hat and Cymbal engines
// the preset also carries the Character). The catalogue adds no sound and
// changes none: every entry points at a preset that already exists.
//
// Ids are permanent. Never change or reuse an id once it has shipped; a
// renamed sound keeps its id, and a removed sound leaves its id retired.
// The position in the list means nothing.
namespace RawDub
{
enum class SoundType
{
    Kick, Snare, Rim, Clap, Tom, ClosedHat, OpenHat, Cymbal,
    Block, CongaBongo, Bell, Shaker, Tambourine,
    SynthPerc,   // reserved: empty until real sources exist (Synare, Syndrum, PC-2)
    Count
};

struct CatalogueSound
{
    const char* id;
    SoundType type;
    const char* origin;       // "HR-16A", "HR-16B", "RawDub", later other machines
    const char* name;         // equals the preset's name in its table
    const char* description;
    DrumEngine engine;
    int preset;               // index in that engine's preset table, -1 = the engine's defaults
    const InstrumentPreset* own = nullptr;   // a user sound carries its own values (see UserSound)
};

inline const char* soundTypeName (SoundType t)
{
    static const char* names[] = { "Kick", "Snare", "Rim", "Clap", "Tom", "Closed Hat", "Open Hat", "Cymbal",
                                   "Block", "Conga / Bongo", "Bell", "Shaker", "Tambourine", "Synth Perc" };
    return names[(int) t];
}

// A name that fits a voice (DrumVoice::maxNameLength = 10 characters).
inline const char* soundTypeVoiceName (SoundType t)
{
    static const char* names[] = { "Kick", "Snare", "Rim", "Clap", "Tom", "Hat", "Open Hat", "Cymbal",
                                   "Block", "Conga", "Bell", "Shaker", "Tamb", "Synth" };
    return names[(int) t];
}

// Size and names of an engine's preset table (the HiHat engine has none).
inline int enginePresetCount (DrumEngine e)
{
    switch (e)
    {
        case DrumEngine::Kick:    return (int) kickPresets().size();
        case DrumEngine::Snare:   return (int) snarePresets().size();
        case DrumEngine::Perc:    return (int) percPresets().size();
        case DrumEngine::Clap:    return (int) clapPresets().size();
        case DrumEngine::Block:   return (int) blockPresets().size();
        case DrumEngine::Shaker:  return (int) shakerPresets().size();
        case DrumEngine::Hat:     return (int) hatPresets().size();
        case DrumEngine::Cymbal:  return (int) cymbalPresets().size();
        default: return 0;
    }
}

inline const InstrumentPreset* enginePreset (DrumEngine e, int index)
{
    if (index < 0 || index >= enginePresetCount (e))
        return nullptr;
    switch (e)
    {
        case DrumEngine::Kick:    return &kickPresets()[(size_t) index];
        case DrumEngine::Snare:   return &snarePresets()[(size_t) index];
        case DrumEngine::Perc:    return &percPresets()[(size_t) index];
        case DrumEngine::Clap:    return &clapPresets()[(size_t) index];
        case DrumEngine::Block:   return &blockPresets()[(size_t) index];
        case DrumEngine::Shaker:  return &shakerPresets()[(size_t) index];
        case DrumEngine::Hat:     return &hatPresets()[(size_t) index];
        case DrumEngine::Cymbal:  return &cymbalPresets()[(size_t) index];
        default: return nullptr;
    }
}

inline const std::vector<CatalogueSound>& drumCatalogue()
{
    using T = SoundType;
    using E = DrumEngine;
    static const std::vector<CatalogueSound> sounds {
        // ---- Kick ----
        { "rawdub.kick.classic", T::Kick, "RawDub", "Classic", "the first RawDub kick, round", E::Kick, 0 },
        { "rawdub.kick.babylon", T::Kick, "RawDub", "Babylon", "long sweep, from the Babylon reference", E::Kick, 1 },
        { "rawdub.kick.jungle",  T::Kick, "RawDub", "Jungle",  "short spike over a lower tail", E::Kick, 2 },
        { "rawdub.kick.tnt",     T::Kick, "RawDub", "TNT",     "tight, held body", E::Kick, 3 },
        { "hr16a.bd9",           T::Kick, "HR-16A", "Bd9",      "short gated thud with a click", E::Kick, 4 },
        { "hr16b.rap_kick",      T::Kick, "HR-16B", "Rap Kick", "punchy rap kick", E::Kick, 5 },
        { "hr16a.bd1",           T::Kick, "HR-16A", "Bd1",      "dry, no audible tune", E::Kick, 6 },
        { "hr16b.tight_kick",    T::Kick, "HR-16B", "Tight",    "very short and tight", E::Kick, 9 },
        { "hr16a.bd10",          T::Kick, "HR-16A", "Bd10",     "deeper, a little longer", E::Kick, 10 },
        // ---- Tom ----
        { "hr16a.tom5", T::Tom, "HR-16A", "Tom5", "low tom with a harmonic trail", E::Kick, 7 },
        { "hr16a.tom1", T::Tom, "HR-16A", "Tom1", "mid tom, short", E::Kick, 8 },
        // ---- Snare ----
        { "rawdub.snare.classic", T::Snare, "RawDub", "Classic", "plain snare", E::Snare, 0 },
        { "rawdub.snare.wood",    T::Snare, "RawDub", "Wood",    "tuned, woody, from the TNT snare", E::Snare, 1 },
        { "rawdub.snare.ring",    T::Snare, "RawDub", "Ring",    "ringing, from the Jungle Dub snare", E::Snare, 2 },
        { "hr16a.snar5",          T::Snare, "HR-16A", "Snar5",   "low, with a pitch drop", E::Snare, 3 },
        // ---- Rim ----
        { "hr16a.rim",              T::Rim, "HR-16A", "Rim",             "dry rim click", E::Block, 4 },
        { "hr16b.sidestick",        T::Rim, "HR-16B", "Sidestick",       "short sidestick", E::Block, 5 },
        { "hr16b.gated_sidestick",  T::Rim, "HR-16B", "Gated Sidestick", "sidestick with a gated tail", E::Block, 6 },
        { "hr16b.hi_picolo_rim",    T::Rim, "HR-16B", "Hi Picolo Rim",   "high, bright rim", E::Block, 7 },
        // ---- Clap ----
        { "hr16a.clap",        T::Clap, "HR-16A", "Clap",  "hand clap", E::Clap, 0 },
        { "hr16b.gated_claps", T::Clap, "HR-16B", "Gated", "clap with a hard gated tail", E::Clap, 1 },
        // ---- Closed hat ----
        { "rawdub.hat.classic",    T::ClosedHat, "RawDub", "Classic Hat",   "the original RawDub hat", E::HiHat, -1 },
        { "hr16a.chh1",            T::ClosedHat, "HR-16A", "Chh1",           "closed, tight", E::Hat, 0 },
        { "hr16a.chh2",            T::ClosedHat, "HR-16A", "Chh2",           "closed, a little longer", E::Hat, 1 },
        { "hr16a.halfhat",         T::ClosedHat, "HR-16A", "Halfhat",        "half open", E::Hat, 2 },
        { "hr16b.closed_hihat",    T::ClosedHat, "HR-16B", "Closed Hihat",   "closed", E::Hat, 5 },
        { "hr16b.rnb_closed_hat",  T::ClosedHat, "HR-16B", "R&B Closed Hat", "closed, with a low knock", E::Hat, 6 },
        // ---- Open hat ----
        { "hr16a.ohh1",          T::OpenHat, "HR-16A", "Ohh1",       "open, long ring (0.7 s)", E::Hat, 3 },
        { "hr16a.ohh2",          T::OpenHat, "HR-16A", "Ohh2",       "open, medium (0.3 s)", E::Hat, 4 },
        { "hr16b.mid_hihat",     T::OpenHat, "HR-16B", "Mid Hihat",  "mid-open, ringing", E::Hat, 7 },
        { "hr16b.rock_hihat",    T::OpenHat, "HR-16B", "Rock Hihat", "open, rock (0.5 s)", E::Hat, 8 },
        { "hr16b.open_hihat",    T::OpenHat, "HR-16B", "Open Hihat", "open, very long (1.3 s)", E::Hat, 9 },
        // ---- Cymbal ----
        { "hr16b.ride_cymbal",  T::Cymbal, "HR-16B", "Ride Cymbal",  "ride", E::Cymbal, 0 },
        { "hr16a.ride1",        T::Cymbal, "HR-16A", "Ride1",        "ride", E::Cymbal, 1 },
        { "hr16a.ride2",        T::Cymbal, "HR-16A", "Ride2",        "ride, a little longer", E::Cymbal, 2 },
        { "hr16a.crash",        T::Cymbal, "HR-16A", "Crash",        "crash, 1.7 s", E::Cymbal, 3 },
        { "hr16b.crash_cymbal", T::Cymbal, "HR-16B", "Crash Cymbal", "crash, 1.4 s", E::Cymbal, 4 },
        // ---- Block ----
        { "hr16a.loblock",     T::Block, "HR-16A", "Loblock",     "low wood block", E::Block, 0 },
        { "hr16a.hiblock",     T::Block, "HR-16A", "Hiblock",     "high wood block", E::Block, 1 },
        { "hr16b.jam_block",   T::Block, "HR-16B", "Jam Block",   "wood block", E::Block, 2 },
        { "hr16b.synth_block", T::Block, "HR-16B", "Synth Block", "electronic block", E::Block, 3 },
        { "hr16a.clave",       T::Block, "HR-16A", "Clave",       "clave, very short", E::Block, 10 },
        // ---- Conga / Bongo ----
        { "hr16a.hicon",         T::CongaBongo, "HR-16A", "Hicon",         "high conga", E::Block, 11 },
        { "hr16a.locon",         T::CongaBongo, "HR-16A", "Locon",         "low conga", E::Block, 12 },
        { "hr16b.open_conga",    T::CongaBongo, "HR-16B", "Open Conga",    "open conga", E::Block, 13 },
        { "hr16b.conga_slap",    T::CongaBongo, "HR-16B", "Conga Slap",    "conga slap", E::Block, 14 },
        { "hr16b.ambient_bongo", T::CongaBongo, "HR-16B", "Ambient Bongo", "bongo", E::Block, 15 },
        // ---- Bell ----
        { "hr16a.hicow", T::Bell, "HR-16A", "Hicow", "high cowbell", E::Block, 8 },
        { "hr16a.locow", T::Bell, "HR-16A", "Locow", "low cowbell", E::Block, 9 },
        // ---- Shaker ----
        { "hr16a.shaker",      T::Shaker, "HR-16A", "Shaker",      "shaker, 0.2 s", E::Shaker, 0 },
        { "hr16a.mara1",       T::Shaker, "HR-16A", "Mara1",       "maraca, longer", E::Shaker, 1 },
        { "hr16a.mara2",       T::Shaker, "HR-16A", "Mara2",       "maraca, very short", E::Shaker, 2 },
        { "hr16a.cabasa",      T::Shaker, "HR-16A", "Cabasa A",    "cabasa, swelling", E::Shaker, 3 },
        { "hr16b.cabasa",      T::Shaker, "HR-16B", "Cabasa B",    "cabasa, quick attack", E::Shaker, 4 },
        { "hr16b.fast_cabasa", T::Shaker, "HR-16B", "Fast Cabasa", "cabasa without its first 16 ms", E::Shaker, 5 },
        // ---- Tambourine ----
        { "hr16a.tamb",        T::Tambourine, "HR-16A", "Tamb",       "tambourine", E::Shaker, 6 },
        { "hr16b.tambourine",  T::Tambourine, "HR-16B", "Tambourine", "tambourine, brighter", E::Shaker, 7 },
        // ---- RawDub's modal percussion (the original Perc engine; its presets are starting points), filed by what they are ----
        { "rawdub.perc.block",   T::Block, "RawDub", "Block",   "modal click, block modes", E::Perc, 0 },
        { "rawdub.perc.rim",     T::Rim, "RawDub", "Rim",     "modal rim, wood modes", E::Perc, 1 },
        { "rawdub.perc.clave",   T::Block, "RawDub", "Clave",   "modal clave", E::Perc, 2 },
        { "rawdub.perc.bongo",   T::CongaBongo, "RawDub", "Bongo",   "modal bongo, skin modes", E::Perc, 3 },
        { "rawdub.perc.cowbell", T::Bell, "RawDub", "Cowbell", "modal cowbell, bell modes", E::Perc, 4 },
    };
    return sounds;
}

// What a new project starts with: its four drum voices (Kick, Snare, Hi-Hat, Perc slots) take these HR-16A sounds,
// which were fitted to the machine and listened to, rather than the RawDub sounds made by ear (2026-12-30).
inline const std::vector<const char*>& starterSoundIds()
{
    static const std::vector<const char*> ids { "hr16a.bd9", "hr16a.snar5", "hr16a.chh1", "hr16a.rim" };
    return ids;
}

// A kit is a shortcut: a list of sounds that fill the project's drum voices in board order (more voices are
// added when the kit has more sounds than the project has voices). Kits do not need one sound per type.
struct Kit
{
    const char* id;
    const char* name;
    const char* origin;
    std::vector<const char*> sounds;   // catalogue ids
};

inline const std::vector<Kit>& drumKits()
{
    static const std::vector<Kit> kits {
        { "kit.hr16a", "HR-16A", "HR-16A", { "hr16a.bd9", "hr16a.snar5", "hr16a.chh1", "hr16a.ohh1", "hr16a.clap", "hr16a.rim", "hr16a.hicon", "hr16a.hicow" } },
        { "kit.hr16b", "HR-16B", "HR-16B", { "hr16b.rap_kick", "hr16b.gated_claps", "hr16b.closed_hihat", "hr16b.open_hihat", "hr16b.sidestick", "hr16b.open_conga", "hr16b.jam_block", "hr16b.tambourine" } },
        { "kit.rawdub.roots", "RawDub Roots", "RawDub", { "rawdub.kick.babylon", "rawdub.snare.wood", "rawdub.hat.classic", "rawdub.perc.block" } },
    };
    return kits;
}

// ---- the personal library ----
// A user sound is a snapshot of one voice's engine (every knob, the engine's selector and mode set), kept in
// ~/Library/RawDubPrototype/user_sounds.json (ProjectIO::saveUserSounds / loadUserSounds), apart from the projects.
// It behaves as a catalogue sound of origin "Mine": same picker, same apply, same label in a project ("sound": its id).
// Message thread only. Entries are never moved (a deque) so a CatalogueSound pointer stays valid; a deleted one is
// only flagged, which keeps every index stable.
struct UserSound
{
    std::string id, name, description;
    InstrumentPreset preset { nullptr, {} };   // values + engine (= selector) + modeSet
    CatalogueSound view {};                    // what the rest of the code sees; points into this object
    bool removed = false;
};

inline constexpr const char* userOrigin = "Mine";

inline std::deque<UserSound>& userSounds()
{
    static std::deque<UserSound> sounds;
    return sounds;
}

// Adds a sound to the library and returns its entry (null if the id is taken or the name is empty).
inline const CatalogueSound* addUserSound (std::string id, std::string name, std::string description, SoundType type, DrumEngine engine, InstrumentPreset preset)
{
    if (id.empty() || name.empty() || id.rfind ("user.", 0) != 0)
        return nullptr;
    for (const auto& u : userSounds())
        if (u.id == id)
            return nullptr;
    userSounds().emplace_back();
    auto& u = userSounds().back();
    u.id = std::move (id);
    u.name = std::move (name);
    u.description = std::move (description);
    u.preset = std::move (preset);
    u.preset.name = u.name.c_str();
    u.view = { u.id.c_str(), type, userOrigin, u.name.c_str(), u.description.c_str(), engine, 0, &u.preset };
    return &u.view;
}

// The library's entries still present (not deleted).
inline std::vector<const CatalogueSound*> userSoundViews()
{
    std::vector<const CatalogueSound*> out;
    for (const auto& u : userSounds())
        if (! u.removed)
            out.push_back (&u.view);
    return out;
}

// Positions: 0..catalogue-1 are the catalogue, after them the library in the order it was built.
inline int soundCount() { return (int) (drumCatalogue().size() + userSounds().size()); }

inline const CatalogueSound* soundAt (int index)
{
    const int n = (int) drumCatalogue().size();
    if (index < 0)
        return nullptr;
    if (index < n)
        return &drumCatalogue()[(size_t) index];
    const size_t k = (size_t) (index - n);
    return k < userSounds().size() && ! userSounds()[k].removed ? &userSounds()[k].view : nullptr;
}

// The position of an entry, -1 for something that is neither in the catalogue nor in the library.
inline int indexOfSound (const CatalogueSound& s)
{
    const auto& all = drumCatalogue();
    if (&s >= all.data() && &s < all.data() + all.size())
        return (int) (&s - all.data());
    for (size_t k = 0; k < userSounds().size(); ++k)
        if (&userSounds()[k].view == &s && ! userSounds()[k].removed)
            return (int) (all.size() + k);
    return -1;
}

// Deletes a library sound (a voice that was based on it keeps its values and loses the label).
inline bool removeUserSound (const CatalogueSound& s)
{
    const int i = indexOfSound (s);
    if (i < (int) drumCatalogue().size())
        return false;   // the catalogue is not editable
    userSounds()[(size_t) i - drumCatalogue().size()].removed = true;
    return true;
}

// The preset behind an entry (null for an entry that means the engine's defaults).
inline const InstrumentPreset* presetOf (const CatalogueSound& s) { return s.own != nullptr ? s.own : enginePreset (s.engine, s.preset); }

inline int soundIndex (const char* id)
{
    for (int i = 0; i < soundCount(); ++i)
        if (const auto* s = soundAt (i))
            if (std::strcmp (s->id, id) == 0)
                return i;
    return -1;
}

inline const CatalogueSound* findSound (const char* id) { return soundAt (soundIndex (id)); }

// The sound a drum slot still is, or null. The slot's label counts only while the engine and the engine's
// selector (the Character, or the kick / snare engine) are still the sound's: choosing another character by hand
// clears it, tweaking a knob does not (the label then means "based on").
inline const CatalogueSound* soundOf (const DrumVoice& slot)
{
    const auto* s = soundAt (slot.sound.load());
    if (s == nullptr || slot.engine.load() != (int) s->engine)
        return nullptr;
    const auto* preset = presetOf (*s);
    if (preset == nullptr || preset->engine < 0)
        return s;
    int selector = -1;
    switch (s->engine)
    {
        case DrumEngine::Kick:   selector = slot.kick.engine.load(); break;
        case DrumEngine::Snare:  selector = slot.snare.engine.load(); break;
        case DrumEngine::Clap:   selector = slot.clap.character.load(); break;
        case DrumEngine::Block:  selector = slot.block.character.load(); break;
        case DrumEngine::Shaker: selector = slot.shaker.character.load(); break;
        case DrumEngine::Hat:    selector = slot.hat.character.load(); break;
        case DrumEngine::Cymbal: selector = slot.cymbal.character.load(); break;
        default: return s;
    }
    return selector == preset->engine ? s : nullptr;
}

}
