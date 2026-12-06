// Opt-in feature settings beyond the classic generator.
#pragma once

#include <cstdint>
#include <string>

namespace spritegen {

enum class Style : uint8_t { Classic, Enhanced };
enum class OutlineStyle : uint8_t { Auto, Black, Selective };  // Auto: black (classic) / selective (enhanced)
enum class Light : uint8_t { TopLeft, Top };
enum class Markings : uint8_t { None, Auto, Belly, Spots, Stripes };
enum class EyeMode : uint8_t { Classic, Auto, None };
// Body plans. Blob .. Flyer steer the cellular automaton (Random picks one
// of them); Humanoid .. Spider are skeleton creatures (Rig picks one of
// them); Any picks from both groups.
enum class BodyPlan : uint8_t {
    Classic, Blob, Jelly, Beast, Insect, Flyer, Random,
    Humanoid, Quadruped, Serpent, Fish, Bird, Plant, Spider, Freeform, Rig, Any
};
enum class AnimStyle : uint8_t { None, Bob, Float, Idle, Wiggle, Sway, Walk, Flap, Auto, Hop };
// Camera of the skeleton creatures (Auto: the archetype's natural view).
enum class View : uint8_t { Auto, Side, Front, Top };
// Skin of the skeleton creatures: organic (lumpy outline, CA pattern) or clean.
enum class Texture : uint8_t { Organic, Clean };

// A skeleton creature (or the Rig pick), as opposed to a CA body plan.
constexpr bool is_rig_body(BodyPlan b) { return b >= BodyPlan::Humanoid && b <= BodyPlan::Rig; }

struct Features {
    Style style = Style::Classic;
    OutlineStyle outline = OutlineStyle::Auto;
    Light light = Light::TopLeft;
    bool dither = false;
    Markings markings = Markings::Auto;  // only used by the enhanced style
    int ramp = 7;                        // body ramp length (enhanced style)
    EyeMode eyes = EyeMode::Classic;
    BodyPlan body = BodyPlan::Classic;
    bool appendages = false;
    View view = View::Auto;              // skeleton creatures only
    Texture texture = Texture::Organic;  // skeleton creatures only

    bool selective_outline() const {
        return outline == OutlineStyle::Selective || (outline == OutlineStyle::Auto && style == Style::Enhanced);
    }
    bool is_classic() const {
        return style == Style::Classic && !selective_outline() && eyes == EyeMode::Classic &&
               body == BodyPlan::Classic && !appendages;
    }
};

const char* style_name(Style s);
const char* markings_name(Markings m);
const char* body_name(BodyPlan b);
const char* view_name(View v);
const char* texture_name(Texture t);
bool parse_style(const std::string& s, Style& out);
bool parse_outline(const std::string& s, OutlineStyle& out);
bool parse_light(const std::string& s, Light& out);
bool parse_markings(const std::string& s, Markings& out);
bool parse_eyes(const std::string& s, EyeMode& out);
bool parse_body(const std::string& s, BodyPlan& out);
bool parse_view(const std::string& s, View& out);
bool parse_texture(const std::string& s, Texture& out);

}  // namespace spritegen
