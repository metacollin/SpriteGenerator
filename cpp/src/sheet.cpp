#include "spritegen/sheet.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace spritegen {

namespace {

std::vector<long long> cumulative(int frames, double fps, double unit) {
    std::vector<long long> d(frames > 0 ? frames : 0);
    for (int i = 0; i < frames; ++i)
        d[i] = std::llround(unit * (i + 1) / fps) - std::llround(unit * i / fps);
    return d;
}

}  // namespace

std::vector<int> frame_durations_ms(int frames, double fps) {
    std::vector<int> out;
    for (long long d : cumulative(frames, fps, 1000.0)) out.push_back(static_cast<int>(d < 1 ? 1 : d));
    return out;
}

std::vector<uint16_t> frame_delays_cs(int frames, double fps) {
    std::vector<uint16_t> out;
    // browsers treat 0-1 cs as 10 cs, so never go below 2
    for (long long d : cumulative(frames, fps, 100.0))
        out.push_back(static_cast<uint16_t>(d < 2 ? 2 : (d > 65535 ? 65535 : d)));
    return out;
}

Image make_strip(const std::vector<Image>& frames) {
    Image out;
    if (frames.empty()) return out;
    out.resize(frames[0].width * static_cast<int>(frames.size()), frames[0].height);
    for (std::size_t i = 0; i < frames.size(); ++i) blit(out, frames[i], static_cast<int>(i) * frames[0].width, 0);
    return out;
}

Image make_sheet(const std::vector<std::vector<Image>>& rows) {
    Image out;
    int fw = 0, fh = 0;
    std::size_t cols = 0;
    for (const auto& r : rows) {
        cols = std::max(cols, r.size());
        if (!r.empty() && fw == 0) {
            fw = r[0].width;
            fh = r[0].height;
        }
    }
    if (cols == 0) return out;
    out.resize(fw * static_cast<int>(cols), fh * static_cast<int>(rows.size()));
    for (std::size_t y = 0; y < rows.size(); ++y)
        for (std::size_t x = 0; x < rows[y].size(); ++x)
            blit(out, rows[y][x], static_cast<int>(x) * fw, static_cast<int>(y) * fh);
    return out;
}

std::string json_escape(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", c);
                    o += buf;
                } else {
                    o += static_cast<char>(c);
                }
        }
    }
    return o;
}

std::string aseprite_json(const SheetMeta& m) {
    std::string j = "{\n  \"frames\": [\n";
    char buf[512];
    for (std::size_t i = 0; i < m.frames.size(); ++i) {
        const SheetFrame& f = m.frames[i];
        std::snprintf(buf, sizeof buf,
                      "    {\"filename\": \"%s %zu\", \"frame\": {\"x\": %d, \"y\": %d, \"w\": %d, \"h\": %d}, "
                      "\"rotated\": false, \"trimmed\": false, "
                      "\"spriteSourceSize\": {\"x\": 0, \"y\": 0, \"w\": %d, \"h\": %d}, "
                      "\"sourceSize\": {\"w\": %d, \"h\": %d}, \"duration\": %d}%s\n",
                      json_escape(m.tag).c_str(), i, f.x, f.y, f.w, f.h, f.w, f.h, f.w, f.h, f.duration_ms,
                      i + 1 < m.frames.size() ? "," : "");
        j += buf;
    }
    const int fw = m.frames.empty() ? 0 : m.frames[0].w, fh = m.frames.empty() ? 0 : m.frames[0].h;
    j += "  ],\n  \"meta\": {\n";
    j += "    \"app\": \"spritegen\",\n    \"version\": \"2\",\n";
    j += "    \"image\": \"" + json_escape(m.image) + "\",\n";
    j += "    \"format\": \"RGBA8888\",\n";
    std::snprintf(buf, sizeof buf, "    \"size\": {\"w\": %d, \"h\": %d},\n    \"scale\": \"1\",\n", m.width,
                  m.height);
    j += buf;
    std::snprintf(buf, sizeof buf,
                  "    \"frameTags\": [{\"name\": \"%s\", \"from\": 0, \"to\": %d, \"direction\": \"forward\"}],\n",
                  json_escape(m.tag).c_str(), static_cast<int>(m.frames.size()) - 1);
    j += buf;
    std::snprintf(buf, sizeof buf,
                  "    \"slices\": [{\"name\": \"origin\", \"color\": \"#0000ffff\", \"keys\": [{\"frame\": 0, "
                  "\"bounds\": {\"x\": 0, \"y\": 0, \"w\": %d, \"h\": %d}, \"pivot\": {\"x\": %d, \"y\": %d}}]}],\n",
                  fw, fh, m.pivot_x, m.pivot_y);
    j += buf;
    std::snprintf(buf, sizeof buf,
                  "    \"spritegen\": {\"seed\": %llu, \"name\": \"%s\", \"style\": \"%s\", \"body\": \"%s\", "
                  "\"anim\": \"%s\", \"fps\": %g, \"cycles\": %d, \"scale\": %d}\n",
                  static_cast<unsigned long long>(m.seed), json_escape(m.name).c_str(), json_escape(m.style).c_str(),
                  json_escape(m.body).c_str(), json_escape(m.anim).c_str(), m.fps, m.cycles, m.scale);
    j += buf;
    j += "  }\n}\n";
    return j;
}

std::string aseprite_clip_json(const SheetMeta& m, const std::vector<SheetClip>& clips, const std::string& view,
                               int canvas_w, int canvas_h) {
    std::string j = "{\n  \"frames\": [\n";
    char buf[640];
    for (const SheetClip& c : clips)
        for (int i = c.from; i <= c.to; ++i) {
            const SheetFrame& f = m.frames[i];
            std::snprintf(buf, sizeof buf,
                          "    {\"filename\": \"%s %d\", \"frame\": {\"x\": %d, \"y\": %d, \"w\": %d, \"h\": %d}, "
                          "\"rotated\": false, \"trimmed\": false, "
                          "\"spriteSourceSize\": {\"x\": 0, \"y\": 0, \"w\": %d, \"h\": %d}, "
                          "\"sourceSize\": {\"w\": %d, \"h\": %d}, \"duration\": %d}%s\n",
                          json_escape(c.name).c_str(), i - c.from, f.x, f.y, f.w, f.h, f.w, f.h, f.w, f.h,
                          f.duration_ms, i + 1 < static_cast<int>(m.frames.size()) ? "," : "");
            j += buf;
        }
    const int fw = m.frames.empty() ? 0 : m.frames[0].w, fh = m.frames.empty() ? 0 : m.frames[0].h;
    j += "  ],\n  \"meta\": {\n";
    j += "    \"app\": \"spritegen\",\n    \"version\": \"3\",\n";
    j += "    \"image\": \"" + json_escape(m.image) + "\",\n";
    j += "    \"format\": \"RGBA8888\",\n";
    std::snprintf(buf, sizeof buf, "    \"size\": {\"w\": %d, \"h\": %d},\n    \"scale\": \"1\",\n", m.width,
                  m.height);
    j += buf;
    j += "    \"frameTags\": [\n";
    for (std::size_t i = 0; i < clips.size(); ++i) {
        const SheetClip& c = clips[i];
        std::snprintf(buf, sizeof buf, "      {\"name\": \"%s\", \"from\": %d, \"to\": %d, \"direction\": \"forward\"%s}%s\n",
                      json_escape(c.name).c_str(), c.from, c.to, c.loop ? "" : ", \"repeat\": \"1\"",
                      i + 1 < clips.size() ? "," : "");
        j += buf;
    }
    j += "    ],\n";
    std::snprintf(buf, sizeof buf,
                  "    \"slices\": [{\"name\": \"origin\", \"color\": \"#0000ffff\", \"keys\": [{\"frame\": 0, "
                  "\"bounds\": {\"x\": 0, \"y\": 0, \"w\": %d, \"h\": %d}, \"pivot\": {\"x\": %d, \"y\": %d}}]}],\n",
                  fw, fh, m.pivot_x, m.pivot_y);
    j += buf;
    std::snprintf(buf, sizeof buf,
                  "    \"spritegen\": {\"seed\": %llu, \"name\": \"%s\", \"style\": \"%s\", \"body\": \"%s\", "
                  "\"view\": \"%s\", \"scale\": %d, \"canvas\": {\"w\": %d, \"h\": %d}, \"clips\": [\n",
                  static_cast<unsigned long long>(m.seed), json_escape(m.name).c_str(), json_escape(m.style).c_str(),
                  json_escape(m.body).c_str(), json_escape(view).c_str(), m.scale, canvas_w, canvas_h);
    j += buf;
    for (std::size_t i = 0; i < clips.size(); ++i) {
        const SheetClip& c = clips[i];
        std::string ev;
        for (std::size_t e = 0; e < c.events.size(); ++e) {
            std::snprintf(buf, sizeof buf, "%s{\"name\": \"%s\", \"frame\": %d}", e ? ", " : "",
                          json_escape(c.events[e].first).c_str(), c.events[e].second);
            ev += buf;
        }
        std::snprintf(buf, sizeof buf,
                      "      {\"name\": \"%s\", \"from\": %d, \"to\": %d, \"row\": %d, \"frames\": %d, \"fps\": %g, "
                      "\"loop\": %s, \"cycles\": %d, \"motion\": \"%s\", \"gain\": %g, \"events\": [",
                      json_escape(c.name).c_str(), c.from, c.to, c.row, c.to - c.from + 1, c.fps,
                      c.loop ? "true" : "false", c.cycles, json_escape(c.motion).c_str(), c.gain);
        j += buf;
        j += ev;
        j += i + 1 < clips.size() ? "]},\n" : "]}\n";
    }
    j += "    ]}\n  }\n}\n";
    return j;
}

}  // namespace spritegen
