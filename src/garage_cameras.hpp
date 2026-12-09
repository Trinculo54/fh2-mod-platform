// The cameras of the pictures the game renders of a car for MY CARS (its garage shots), for car packs' cars.
//
// The game reads game:\media\ThumbnailCamSettings.xml as it starts (CCarThumbnailManager's constructor,
// game+0x269790, through game+0x274920; after its database, which game+0x21E3C0 opens first): a <Thumbnails> list of
//   <Thumb ordinal="<car Id>" size="big|small" posx="" posy="" posz="" facex="" facey="" facez="" fov="" roll=""/>
// lines. ordinal -1 is the camera of every car with no line of its own, placed for a car about 4.5 m long; the game
// has lines for 394 of its cars (its bus and trucks are moved well back). A pack's car has none, so one much taller or
// longer than a car leaves the picture. The scene: the car's front to +x, up +y, its centre of mass over the origin;
// pos is the camera's place in metres, face the way it looks, fov the picture's vertical angle in degrees, roll in
// degrees.
//
// A pack gives a car's cameras in pack.ini ([car] garage_camera_big and garage_camera_small: the eight numbers in the
// line's order), and the platform adds the lines to the game's list under the car's Id (car_packs.cpp,
// write_garage_cameras). This file is the reading of a pack's numbers and the adding, with no Windows in it
// (tests/garage_cameras_test.cpp).
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace garage_cameras {

using Camera = std::array<double, 8>;   // posx posy posz facex facey facez fov roll

// pack.ini's eight numbers, with spaces or commas between. False for anything else, and for numbers no camera of the
// game's could have (a place over a kilometre off, no direction, an angle the picture can't have): the game is given
// only lines like its own.
inline bool parse(const std::string& text, Camera& out) {
    std::size_t n = 0;
    const char* p = text.c_str();
    for (;;) {
        while (*p == ' ' || *p == '\t' || *p == ',') ++p;
        if (!*p) break;
        char* end      = nullptr;
        const double v = std::strtod(p, &end);
        if (end == p || n == out.size() || !std::isfinite(v)) return false;
        out[n++] = v;
        p        = end;
    }
    if (n != out.size()) return false;
    const double face = std::sqrt(out[3] * out[3] + out[4] * out[4] + out[5] * out[5]);
    for (int i = 0; i < 3; ++i)
        if (std::fabs(out[i]) > 1000.0) return false;
    return face > 0.5 && face < 1.5 && out[6] >= 1.0 && out[6] <= 120.0 && std::fabs(out[7]) <= 180.0;
}

struct Entry {
    int64_t id = 0;   // the car's Id
    bool big   = false;
    Camera camera{};
};

// The line for one picture's camera, as the game's own are written.
inline std::string line(const Entry& e) {
    char text[400];
    std::snprintf(text, sizeof text,
                  "  <Thumb ordinal=\"%lld\" size=\"%s\" posx=\"%.6f\" posy=\"%.6f\" posz=\"%.6f\" facex=\"%.6f\" facey=\"%.6f\" "
                  "facez=\"%.6f\" fov=\"%.6f\" roll=\"%.6f\"/>",
                  static_cast<long long>(e.id), e.big ? "big" : "small", e.camera[0], e.camera[1], e.camera[2], e.camera[3],
                  e.camera[4], e.camera[5], e.camera[6], e.camera[7]);
    return text;
}

// A <Thumb> line's ordinal and size; false for any other line.
inline bool thumb_of(const std::string& text, int64_t& id, bool& big) {
    const auto t = text.find("<Thumb ");
    if (t == std::string::npos) return false;
    const auto o = text.find("ordinal=\"", t), s = text.find("size=\"", t);
    if (o == std::string::npos || s == std::string::npos) return false;
    char* end = nullptr;
    id        = std::strtoll(text.c_str() + o + 9, &end, 10);
    if (end == text.c_str() + o + 9 || *end != '"') return false;
    if (text.compare(s + 6, 4, "big\"") == 0) big = true;
    else if (text.compare(s + 6, 6, "small\"") == 0) big = false;
    else return false;
    return true;
}

// The game's list with the entries' lines added at its end, and any line it had for the same car and picture left out
// (`replaced` counts those). "" when the text isn't the game's list.
inline std::string merge(const std::string& base, const std::vector<Entry>& entries, std::size_t* replaced = nullptr) {
    if (base.find("<Thumbnails>") == std::string::npos || base.find("</Thumbnails>") == std::string::npos) return {};
    std::string merged;
    std::size_t pos = 0, gone = 0;
    bool added = false;
    while (pos < base.size()) {
        const auto nl          = base.find('\n', pos);
        const std::string text = base.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos + 1);
        pos                    = nl == std::string::npos ? base.size() : nl + 1;
        const auto close       = text.find("</Thumbnails>");
        int64_t id             = 0;
        bool big               = false;
        if (close == std::string::npos && thumb_of(text, id, big)) {
            bool mine = false;
            for (const Entry& e : entries) mine = mine || (e.id == id && e.big == big);
            if (mine) {
                ++gone;
                continue;
            }
        }
        if (close != std::string::npos && !added) {
            added = true;
            // What the line holds before the closing tag stays ahead of the new lines, on a line of its own.
            const std::string before = text.substr(0, close);
            if (before.find_first_not_of(" \t\r\n") != std::string::npos) merged += before + "\r\n";
            for (const Entry& e : entries) merged += line(e) + "\r\n";
            merged += text.substr(close);
            continue;
        }
        merged += text;
    }
    if (replaced) *replaced = gone;
    return merged;
}

} // namespace garage_cameras
