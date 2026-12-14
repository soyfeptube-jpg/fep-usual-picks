#pragma once
// fep's usual picks (FUP) - shared plugin description types.
// Every plugin describes its parameters, presets and panel layout with these structs;
// the shared processor and pedal editor build everything else from them.
#include <juce_audio_processors/juce_audio_processors.h>
#include <string>
#include <vector>
#include <utility>

namespace fup
{
enum class Kind { Float, Bool, Choice };

struct ParamDef
{
    std::string id, name;
    float mn = 0.f, mx = 1.f, def = 0.f, step = 0.f, skew = 1.f;
    std::string unit;      // "%" (0..1 shown as percent), "Hz", "dB", "ms", "st", "ct", "s", "x", "" (raw)
    Kind kind = Kind::Float;
    std::string choices;   // "A|B|C" for Kind::Choice
    std::string tip;       // tooltip text (English)
    bool keep = false;     // presets don't change it (e.g. song key)

    juce::StringArray choiceList() const { return juce::StringArray::fromTokens (choices, "|", ""); }
};

// Helpers so plugin tables stay short and readable.
inline ParamDef fparam (std::string id, std::string name, float mn, float mx, float def, std::string unit,
                        std::string tip, float skew = 1.f, float step = 0.f)
{
    ParamDef d; d.id = std::move (id); d.name = std::move (name); d.mn = mn; d.mx = mx; d.def = def;
    d.unit = std::move (unit); d.tip = std::move (tip); d.skew = skew; d.step = step; return d;
}
inline ParamDef bparam (std::string id, std::string name, bool def, std::string tip)
{
    ParamDef d; d.id = std::move (id); d.name = std::move (name); d.mn = 0; d.mx = 1; d.def = def ? 1.f : 0.f;
    d.kind = Kind::Bool; d.tip = std::move (tip); return d;
}
inline ParamDef cparam (std::string id, std::string name, std::string choices, int def, std::string tip)
{
    ParamDef d; d.id = std::move (id); d.name = std::move (name); d.choices = std::move (choices);
    d.kind = Kind::Choice; d.mn = 0; d.mx = (float) (d.choiceList().size() - 1); d.def = (float) def; d.step = 1;
    d.tip = std::move (tip); return d;
}

inline ParamDef keep (ParamDef d) { d.keep = true; return d; }

enum Category { Factory = 0, FepsPicks = 1 };

struct Preset
{
    std::string name;
    Category category = Factory;
    std::vector<std::pair<std::string, float>> values;   // id -> value; ids not listed use the default
};

struct Palette
{
    juce::uint32 bodyHi, bodyLo;   // enclosure gradient
    juce::uint32 accent;           // LCD / arcs / LEDs
    juce::uint32 ledAlt;           // second footswitch LED
};

struct Layout
{
    std::vector<std::string> knobs;           // Normal mode, max 6
    std::vector<std::string> selectors;       // Normal mode switches (choice/bool), max 3
    std::vector<std::string> techKnobs;       // Tech mode, max 10 (two rows of 5)
    std::vector<std::string> techSelectors;   // Tech mode switches, max 4
    std::string footId, footLabel;            // second footswitch (bool param), optional
    int displayH = 0;                         // height of the plugin's own screen (0 = none)
};

struct Info
{
    std::string name;      // short product word, e.g. "SNAP"
    std::string tagline;   // e.g. "pitch correction"
    Palette palette;
    std::vector<ParamDef> params;   // "bypass" is appended automatically
    std::vector<Preset> presets;
    Layout layout;

    int indexOf (const std::string& id) const
    {
        for (size_t i = 0; i < params.size(); ++i) if (params[i].id == id) return (int) i;
        return -1;
    }
};

inline const char* kPackName  = "fep's usual picks";
inline const char* kPackShort = "FUP";
inline const char* kCreator   = "Fep";
} // namespace fup
