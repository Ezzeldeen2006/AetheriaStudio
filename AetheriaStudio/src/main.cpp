#include "core/App.hpp"
#include "harness/CommandLine.hpp"

#include <cstdint>

// Prefer dedicated discrete GPU on hybrid laptop/desktop systems (NVIDIA Optimus / AMD Enduro)
extern "C" {
__declspec(dllexport) uint32_t NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

int main(int argc, char** argv) {
    auto cli = primordia::harness::ParseCommandLine(argc, argv);
    primordia::App app;
    return app.Run(cli);
}
