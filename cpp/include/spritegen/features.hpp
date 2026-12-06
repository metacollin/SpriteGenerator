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
enum class BodyPlan : uint8_t { Classic, Blob, Jelly, Beast, Insect, Flyer, Random };
enum class AnimStyle : uint8_t { None, Bob, Float, Idle, Wiggle, Sway, Walk, Flap, Auto };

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
bool parse_style(const std::string& s, Style& out);
bool parse_outline(const std::string& s, OutlineStyle& out);
bool parse_light(const std::string& s, Light& out);
bool parse_markings(const std::string& s, Markings& out);
bool parse_eyes(const std::string& s, EyeMode& out);
bool parse_body(const std::string& s, BodyPlan& out);

}  // namespace spritegen
