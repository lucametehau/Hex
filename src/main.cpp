#include <iostream>
#include <string_view>
#include "uhi/uhi.h"

using Network = PolicyNetwork<BOARD_SIZE>;

extern "C" const Network::Weights embedded_policy;
extern "C" const unsigned int embedded_policy_size;

asm(R"(
    .pushsection .rodata
    .balign 4
embedded_policy_size:
    .long .Lpolicy_end - embedded_policy
    .balign 64
embedded_policy:
    .incbin "src/network/policy-128.nn"
.Lpolicy_end:
    .size embedded_policy, .Lpolicy_end - embedded_policy
    .popsection
)");

int main(int argc, char **argv) {
    if (argc > 2) {
        std::cerr << "Usage: " << argv[0] << " [--uniform | policy.nn]\n";
        return 1;
    }

    const char *path = argc == 2 ? argv[1] : nullptr;
    const bool uniform = path ? std::string_view(path) == "--uniform" : !Network::SUPPORTED;
    Network network;
    if (!uniform) {
        const bool loaded = path ? network.load(path) : network.load(embedded_policy, embedded_policy_size);
        if (!loaded) {
            std::cerr << "Cannot load policy network: " << (path ? path : "embedded") << '\n';
            return 1;
        }
    }

    UHI uhi(uniform ? nullptr : &network);
    uhi.uhi_loop();

    return 0;
}
