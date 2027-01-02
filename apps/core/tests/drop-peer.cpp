// A device without a window: reads commands from the keyboard, one JSON per line, and prints every event.
//   drop-peer <folder> [server] [origin]
#include <iostream>

#include <rtc/rtc.hpp>

#include "api.h"
#include "base.h"

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    if (getenv("DROP_LOG")) rtc::InitLogger(rtc::LogLevel::Verbose, [](rtc::LogLevel, std::string m) { std::cerr << m << std::endl; });
    std::string dir = argv[1];
    drop::Json s = {{"data", dir + "/data"}, {"cache", dir + "/cache"}, {"downloads", dir + "/downloads"}};
    if (argc > 2) s["server"] = argv[2];
    if (argc > 3) s["origin"] = argv[3];
    VaultDrop* d = vd_start(s.dump().c_str(), [](const char* e, void*) { std::cout << e << std::endl; }, nullptr, nullptr);
    if (!d) return 1;
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line == "quit") break;
        size_t n = 0;
        vd_frame(d, 900, 640, 90, 0, 0, &n);  // the picture is made as well, so that it is tested with real devices
        vd_send(d, line.c_str());
    }
    vd_stop(d);
}
