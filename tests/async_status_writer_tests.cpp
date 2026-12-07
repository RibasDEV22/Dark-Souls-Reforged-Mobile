#include "hle/nvn/async_status_writer.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <string>
#include <filesystem>

int main(int argc, char** argv) {
    assert(argc == 2);
    const std::string path = argv[1];
    std::filesystem::remove(path);
    std::filesystem::remove(path + ".tmp");
    const std::string final = std::string(8192, 'x') + "\nlast snapshot";
    {
        dsr::hle::nvn::AsyncStatusWriter writer;
        writer.Submit(path + "/unwritable", "must not prevent later snapshots");
        for (int i = 0; i < 200; ++i) writer.Submit(path, std::to_string(i));
        writer.Submit(path, final);
    } // destructor drains the latest pending snapshot and joins
    std::ifstream input(path, std::ios::binary);
    const std::string actual((std::istreambuf_iterator<char>(input)), {});
    assert(actual == final);
    assert(!std::filesystem::exists(path + ".tmp"));
    input.close();
    std::filesystem::remove(path);
}
