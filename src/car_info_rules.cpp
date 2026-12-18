// car_info's answers, without the game: tests\car_info_test.cpp checks these.
#include "car_info.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstring>

namespace fh2platform {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// `s` into a char[N] of the struct: cut at N - 1 bytes, never inside a UTF-8 letter, and ended with a NUL.
template <std::size_t N>
void put(char (&out)[N], const std::string& s) {
    std::size_t n = std::min(s.size(), N - 1);
    while (n > 0 && n < s.size() && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;   // s[n] continues a letter
    std::memcpy(out, s.data(), n);
    out[n] = '\0';
}

} // namespace

bool pack_source_is_mod(const std::string& source) {
    std::size_t a = 0;
    while (a < source.size()) {
        while (a < source.size() && std::isspace(static_cast<unsigned char>(source[a]))) ++a;
        std::size_t b = a;
        while (b < source.size() && !std::isspace(static_cast<unsigned char>(source[b]))) ++b;
        if (b > a) {
            const std::string w = lower(source.substr(a, b - a));
            if (w != "fh6" && w != "fh5" && w != "fm") return true;
        }
        a = b;
    }
    return false;
}

std::string car_key(const CarInfoRow& r) {
    if (!r.from_pack) return "fh2:" + lower(r.media);
    // a mod's car isn't the game's car it replaces: its own media name, which no other installed car has
    if (pack_source_is_mod(r.source)) return "mod:" + lower(r.media);
    if (!r.game.empty() && !r.source_media.empty()) return lower(r.game) + ":" + lower(r.source_media);
    return "pack:" + lower(r.media);
}

int fill_car_info(const CarInfoRow* row, bool known, int32_t car_id, FH2CarInfo* info) {
    constexpr uint32_t least = offsetof(FH2CarInfo, key);
    if (!info || info->size < least) return -1;
    FH2CarInfo full{};
    full.car_id = car_id;
    int answer  = -1;
    if (known && row) {
        full.from_pack = row->from_pack ? 1 : 0;
        full.source_id = row->from_pack ? row->source_id : 0;
        full.base_id   = row->from_pack ? row->base_id : 0;
        put(full.key, car_key(*row));
        put(full.media, row->media);
        put(full.game, row->from_pack ? row->game : std::string{"fh2"});
        if (row->from_pack) {
            put(full.pack, row->pack);
            put(full.source, row->source);
            put(full.source_media, row->source_media);
            put(full.base, row->base);
            put(full.name, row->name);
        }
        answer = row->from_pack ? 1 : 0;
    }
    const uint32_t n = std::min<uint32_t>(info->size, static_cast<uint32_t>(sizeof full));
    full.size        = n;
    std::memcpy(info, &full, n);
    return answer;
}

int32_t parse_source_id(const std::string& text) {
    std::size_t a = 0, b = text.size();
    while (a < b && std::isspace(static_cast<unsigned char>(text[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(text[b - 1]))) --b;
    if (a == b || b - a > 9) return 0;
    int32_t v = 0;
    for (std::size_t i = a; i < b; ++i) {
        if (!std::isdigit(static_cast<unsigned char>(text[i]))) return 0;
        v = v * 10 + (text[i] - '0');
    }
    return v;
}

} // namespace fh2platform
