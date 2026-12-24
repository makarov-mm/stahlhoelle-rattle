// Builds the characters of the game.  forge build|draft DIR [NAME...] | fields NAME PNG | move NAME FILE | show FILE
// PNG

#include "cast.h"

#include <cstdio>
#include <cstring>
#include <exception>
#include <string_view>

namespace {
constexpr const char *kUsage =
    "forge build DIR [NAME...]   writes the models\n"
    "forge draft DIR [NAME...]   the same with half the skin, for a quick look\n"
    "forge fields NAME PNG       renders the shape before it is meshed\n"
    "forge move NAME FILE       replaces the animation of a finished model\n"
    "forge show FILE PNG         renders a finished model\n"
    "options: --yaw D --pitch D --size W H --pose N --at X Y Z --span M --clay --wires --coarse\n";

View parse(int argc, char **argv, int from) {
    View v;
    for (int i = from; i < argc; ++i) {
        const std::string_view a = argv[i];
        const auto next = [&] { return std::strtof(++i < argc ? argv[i] : "0", nullptr); };
        if (a == "--yaw")
            v.yaw = next();
        else if (a == "--pitch")
            v.pitch = next();
        else if (a == "--size")
            v.width = int(next()), v.height = int(next());
        else if (a == "--pose")
            v.pose = int(next());
        else if (a == "--at")
            v.target.x = next(), v.target.y = next(), v.target.z = next();
        else if (a == "--span")
            v.span = next();
        else if (a == "--clay")
            v.clay = true;
        else if (a == "--wires")
            v.wires = true;
        else if (a == "--coarse")
            v.coarse = true;
        else
            throw std::runtime_error(std::string("unknown option ") + argv[i]);
    }
    return v;
}
} // namespace

int main(int argc, char **argv) try {
    const std::string_view command = argc > 1 ? argv[1] : "";
    if ((command == "build" || command == "draft") && argc > 2) {
        for (const auto &[name, make] : cast()) {
            bool wanted = argc == 3;
            for (int i = 3; i < argc; ++i)
                wanted |= name == argv[i];
            if (!wanted)
                continue;
            Character c = make();
            if (command == "draft")
                c.skin /= 2, c.draft = true;
            save(build(c), std::filesystem::path(argv[2]) / c.file);
        }
        return 0;
    }
    if (command == "fields" && argc > 3) {
        for (const auto &[name, make] : cast())
            if (name == argv[2])
                return renderFields(make(), parse(argc, argv, 4), argv[3]), 0;
        throw std::runtime_error(std::string("no character called ") + argv[2]);
    }
    if (command == "move" && argc > 3) { // new poses for a model that is already built
        for (const auto &[name, make] : cast())
            if (name == argv[2]) {
                Asset asset = load(argv[3]);
                asset.poses = poses(make());
                save(asset, argv[3]);
                return 0;
            }
    }
    if (command == "show" && argc > 3) {
        const View v = parse(argc, argv, 4);
        writePng(argv[3], v.width, v.height, render(load(argv[2]), v));
        return 0;
    }
    std::fputs(kUsage, stderr);
    return 2;
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
