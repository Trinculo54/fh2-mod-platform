// A car pack volume's answer to "does a file exist", from a list of the pack's files (media_overrides.cpp, with Extra
// Options). A free-roam Drivatar's car loading asks every volume for each of the car's files: with four packs about
// 4,000 questions in one frame (measured with a hitch probe in game, 2 Dec 2026), each of them a trip to the disk through Azimuth's
// T:\ drive, which looks at every folder of the path on the way. A pack's files are put on the temp drive at start and
// don't change during the session, so the list answers the names it hasn't; a name it has goes to the disk as before.
// The first `verify` answers of each pack go to the disk as well and are held against the list: one that disagrees
// turns the list off for the session (the path is kept for the log). Pure logic: tests\pack_index_test.cpp checks it.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_set>

namespace pack_index {

// The path a folder volume is asked about, as a list key: lower case, '\' between parts, no leading or trailing '\',
// and without a "game:\media\" (or "game:\") in front.
inline std::string key(const char* text, std::size_t n) {
    std::string k;
    k.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        char c = text[i];
        if (c == '/') c = '\\';
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if (c == '\\' && (k.empty() || k.back() == '\\')) continue;   // a leading or doubled separator
        k.push_back(c);
    }
    while (!k.empty() && k.back() == '\\') k.pop_back();
    for (const char* front : {"game:\\media\\", "game:\\"})
        if (k.compare(0, std::char_traits<char>::length(front), front) == 0) {
            k.erase(0, std::char_traits<char>::length(front));
            break;
        }
    return k;
}

struct Index {
    std::unordered_set<std::string> names;   // the pack's files and every folder above them, as keys
    // `rel`: a file's path inside the pack (any case, '\' or '/')
    void add(const std::string& rel) {
        const std::string k = key(rel.data(), rel.size());
        if (k.empty()) return;
        names.insert(k);
        for (std::size_t at = k.find('\\'); at != std::string::npos; at = k.find('\\', at + 1)) names.insert(k.substr(0, at));
    }
    bool has(const std::string& k) const { return names.count(k) != 0; }
};

struct State {
    std::atomic<int> checked{0};                 // answers also asked of the disk so far
    std::atomic<bool> off{false};                // the list disagreed with the disk: the disk answers from then on
    std::atomic<uint64_t> asked{0}, saved{0};    // questions, and those the list answered without the disk
    std::atomic<std::string*> mismatch{nullptr}; // the first disagreement, for the log (taken by whoever logs it)
};

// `disk()` asks the folder volume itself (it returns the game's 0 or 1).
template <class Disk>
uint8_t answer(const Index& index, State& st, const char* text, std::size_t n, int verify, Disk disk) {
    if (st.off.load(std::memory_order_relaxed)) return disk();
    const std::string k = key(text, n);
    const bool listed  = index.has(k);
    st.asked.fetch_add(1, std::memory_order_relaxed);
    if (st.checked.load(std::memory_order_relaxed) < verify) {
        st.checked.fetch_add(1, std::memory_order_relaxed);
        const uint8_t real = disk();
        if ((real != 0) != listed && !st.off.exchange(true)) {
            auto* why        = new std::string("\"" + k + (real ? "\" is in the pack but not on its list" : "\" is on the pack's list but not on the disk"));
            std::string* none = nullptr;
            if (!st.mismatch.compare_exchange_strong(none, why)) delete why;
        }
        return real;
    }
    if (!listed) {
        st.saved.fetch_add(1, std::memory_order_relaxed);
        return 0;
    }
    return disk();
}

} // namespace pack_index
