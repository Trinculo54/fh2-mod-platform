// garage_cameras.hpp: a pack's eight numbers read, and their lines added to the game's list of thumbnail cameras.
// With the game's ThumbnailCamSettings.xml given, also on the real one: everything the game had is still there, in
// its order, and the new lines are the last ones before the closing tag.
//   garage_cameras_test.exe [<ThumbnailCamSettings.xml>]
#include "../src/garage_cameras.hpp"

#include <fstream>
#include <sstream>

static int failed = 0;
#define CHECK(x)                                                         \
    do {                                                                 \
        if (!(x)) {                                                      \
            std::printf("FAIL line %d: %s\n", __LINE__, #x);             \
            ++failed;                                                    \
        }                                                                \
    } while (0)

using namespace garage_cameras;

static std::size_t count(const std::string& text, const std::string& what) {
    std::size_t n = 0;
    for (std::size_t p = 0; (p = text.find(what, p)) != std::string::npos; p += what.size()) ++n;
    return n;
}

int main(int argc, char** argv) {
    Camera c{};
    CHECK(parse("8.520548 1.213333 -10.089935 -0.649602 0.028570 0.759737 18.681919 0.000000", c));
    CHECK(c[0] == 8.520548 && c[2] == -10.089935 && c[6] == 18.681919 && c[7] == 0.0);
    CHECK(parse("  5.69, 0.71,-6.31 , -0.65 0.03 0.76\t18.7 -0.2  ", c) && c[7] == -0.2);
    CHECK(!parse("", c));
    CHECK(!parse("5.69 0.71 -6.31 -0.65 0.03 0.76 18.7", c));               // seven
    CHECK(!parse("5.69 0.71 -6.31 -0.65 0.03 0.76 18.7 0 1", c));           // nine
    CHECK(!parse("5.69 0.71 -6.31 -0.65 0.03 0.76 18.7 zero", c));
    CHECK(!parse("5.69 0.71 -6.31 -0.65 0.03 0.76 18.7 0\" x=\"1", c));     // nothing but numbers reaches the list
    CHECK(!parse("5.69 0.71 -6.31 0 0 0 18.7 0", c));                       // no direction
    CHECK(!parse("5.69 0.71 -6.31 -6.5 0.3 7.6 18.7 0", c));                // not a direction
    CHECK(!parse("5.69 0.71 -6.31 -0.65 0.03 0.76 0.5 0", c));              // no angle
    CHECK(!parse("5.69 0.71 -6.31 -0.65 0.03 0.76 170 0", c));
    CHECK(!parse("5.69 0.71 -6.31 -0.65 0.03 0.76 18.7 270", c));
    CHECK(!parse("5000 0.71 -6.31 -0.65 0.03 0.76 18.7 0", c));
    CHECK(!parse("nan 0.71 -6.31 -0.65 0.03 0.76 18.7 0", c));
    CHECK(!parse("1e999 0.71 -6.31 -0.65 0.03 0.76 18.7 0", c));

    Entry big{3041, true, {8.520548, 1.213333, -10.089935, -0.649602, 0.02857, 0.759737, 18.681919, 0.0}};
    Entry small{3041, false, {18.29674, 0.873655, 6.14567, -0.94591, 0.041978, -0.321702, 11.680755, -0.217202}};
    CHECK(line(big) == "  <Thumb ordinal=\"3041\" size=\"big\" posx=\"8.520548\" posy=\"1.213333\" posz=\"-10.089935\" "
                       "facex=\"-0.649602\" facey=\"0.028570\" facez=\"0.759737\" fov=\"18.681919\" roll=\"0.000000\"/>");
    int64_t id = 0;
    bool is_big = false;
    CHECK(thumb_of(line(big), id, is_big) && id == 3041 && is_big);
    CHECK(thumb_of(line(small), id, is_big) && id == 3041 && !is_big);
    CHECK(thumb_of("  <Thumb ordinal=\"-1\" size=\"big\" posx=\"5.691259\"/>\r\n", id, is_big) && id == -1 && is_big);
    CHECK(!thumb_of("<Thumbnails>", id, is_big) && !thumb_of("  <Thumb ordinal=\"x\" size=\"big\"/>", id, is_big));
    CHECK(!thumb_of("  <Thumb ordinal=\"7\" size=\"huge\"/>", id, is_big));

    const std::string dflt  = "  <Thumb ordinal=\"-1\" size=\"big\" posx=\"5.691259\"/>\r\n";
    const std::string stock = "  <Thumb ordinal=\"247\" size=\"small\" posx=\"10.2\"/>\r\n";
    const std::string old   = "  <Thumb ordinal=\"3041\" size=\"big\" posx=\"1.0\"/>\r\n";
    const std::string list  = "\r\n<Thumbnails>\r\n" + dflt + stock + old + "</Thumbnails>";
    std::size_t replaced    = 99;
    std::string m           = merge(list, {big, small}, &replaced);
    CHECK(m == "\r\n<Thumbnails>\r\n" + dflt + stock + line(big) + "\r\n" + line(small) + "\r\n</Thumbnails>");
    CHECK(replaced == 1);
    CHECK(merge(m, {big, small}, &replaced) == m && replaced == 2);         // adding again changes nothing
    CHECK(merge(list, {}, &replaced) == list && replaced == 0);
    CHECK(merge("<Zips></Zips>", {big}).empty() && merge("", {big}).empty());
    CHECK(merge("<Thumbnails>\r\n" + dflt, {big}).empty());                 // cut short: left alone
    // A closing tag at the end of a camera's line, and lines with no carriage return.
    m = merge("<Thumbnails>\n  <Thumb ordinal=\"-1\" size=\"big\" posx=\"5.691259\"/></Thumbnails>\n", {small});
    CHECK(m == "<Thumbnails>\n  <Thumb ordinal=\"-1\" size=\"big\" posx=\"5.691259\"/>\r\n" + line(small) + "\r\n</Thumbnails>\n");

    if (argc > 1) {
        std::ifstream f(argv[1], std::ios::binary);
        std::ostringstream s;
        s << f.rdbuf();
        const std::string game = s.str();
        const std::size_t had  = count(game, "<Thumb ");
        CHECK(had > 700);
        m = merge(game, {big, small}, &replaced);
        CHECK(replaced == 0 && count(m, "<Thumb ") == had + 2);
        const std::string tail = line(big) + "\r\n" + line(small) + "\r\n</Thumbnails>";
        CHECK(m.size() == game.size() + tail.size() - 13);
        CHECK(m.size() > tail.size() && m.compare(m.size() - tail.size(), tail.size(), tail) == 0);
        CHECK(m.compare(0, game.size() - 13, game, 0, game.size() - 13) == 0);   // all the game had, as it was
        // One of the game's own cars given other cameras: its two lines go, the new ones are added.
        Entry bus_big = big, bus_small = small;
        bus_big.id = bus_small.id = 414;
        m = merge(game, {bus_big, bus_small}, &replaced);
        CHECK(replaced == 2 && count(m, "<Thumb ") == had && count(m, "ordinal=\"414\"") == 2);
        std::printf("the game's list: %zu cameras, %zu bytes\n", had, game.size());
    }
    std::printf(failed ? "%d check(s) FAILED\n" : "garage cameras: all checks passed\n", failed);
    return failed ? 1 : 0;
}
