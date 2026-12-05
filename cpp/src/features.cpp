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
    }
    return "?";
}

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
    for (BodyPlan b : {BodyPlan::Classic, BodyPlan::Blob, BodyPlan::Jelly, BodyPlan::Beast, BodyPlan::Insect,
                       BodyPlan::Flyer, BodyPlan::Random})
        if (s == body_name(b)) {
            out = b;
            return true;
        }
    return false;
}

}  // namespace spritegen
