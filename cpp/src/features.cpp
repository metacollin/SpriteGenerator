#include "spritegen/features.hpp"

namespace spritegen {

const char* style_name(Style s) { return s == Style::Enhanced ? "enhanced" : "classic"; }

const char* markings_name(Markings m) {
    switch (m) {
        case Markings::None: return "none";
        case Markings::Auto: return "auto";
        case Markings::Belly: return "belly";
        case Markings::Spots: return "spots";
        case Markings::Stripes: return "stripes";
    }
    return "?";
}

const char* body_name(BodyPlan b) {
    switch (b) {
        case BodyPlan::Classic: return "classic";
        case BodyPlan::Blob: return "blob";
        case BodyPlan::Jelly: return "jelly";
        case BodyPlan::Beast: return "beast";
        case BodyPlan::Insect: return "insect";
        case BodyPlan::Flyer: return "flyer";
        case BodyPlan::Random: return "random";
        case BodyPlan::Humanoid: return "humanoid";
        case BodyPlan::Quadruped: return "quadruped";
        case BodyPlan::Serpent: return "serpent";
        case BodyPlan::Fish: return "fish";
        case BodyPlan::Bird: return "bird";
        case BodyPlan::Plant: return "plant";
        case BodyPlan::Spider: return "spider";
        case BodyPlan::Freeform: return "freeform";
        case BodyPlan::Rig: return "rig";
        case BodyPlan::Any: return "any";
    }
    return "?";
}

const char* view_name(View v) {
    switch (v) {
        case View::Auto: return "auto";
        case View::Side: return "side";
        case View::Front: return "front";
        case View::Top: return "top";
    }
    return "?";
}

const char* texture_name(Texture t) { return t == Texture::Clean ? "clean" : "organic"; }

bool parse_style(const std::string& s, Style& out) {
    if (s == "classic") out = Style::Classic;
    else if (s == "enhanced") out = Style::Enhanced;
    else return false;
    return true;
}

bool parse_outline(const std::string& s, OutlineStyle& out) {
    if (s == "auto") out = OutlineStyle::Auto;
    else if (s == "black") out = OutlineStyle::Black;
    else if (s == "selective") out = OutlineStyle::Selective;
    else return false;
    return true;
}

bool parse_light(const std::string& s, Light& out) {
    if (s == "top-left") out = Light::TopLeft;
    else if (s == "top") out = Light::Top;
    else return false;
    return true;
}

bool parse_markings(const std::string& s, Markings& out) {
    for (Markings m : {Markings::None, Markings::Auto, Markings::Belly, Markings::Spots, Markings::Stripes})
        if (s == markings_name(m)) {
            out = m;
            return true;
        }
    return false;
}

bool parse_eyes(const std::string& s, EyeMode& out) {
    if (s == "classic") out = EyeMode::Classic;
    else if (s == "auto") out = EyeMode::Auto;
    else if (s == "none") out = EyeMode::None;
    else return false;
    return true;
}

bool parse_body(const std::string& s, BodyPlan& out) {
    for (int i = 0; i <= static_cast<int>(BodyPlan::Any); ++i)
        if (s == body_name(static_cast<BodyPlan>(i))) {
            out = static_cast<BodyPlan>(i);
            return true;
        }
    return false;
}

bool parse_view(const std::string& s, View& out) {
    for (View v : {View::Auto, View::Side, View::Front, View::Top})
        if (s == view_name(v)) {
            out = v;
            return true;
        }
    return false;
}

bool parse_texture(const std::string& s, Texture& out) {
    if (s == "organic") out = Texture::Organic;
    else if (s == "clean") out = Texture::Clean;
    else return false;
    return true;
}

}  // namespace spritegen
