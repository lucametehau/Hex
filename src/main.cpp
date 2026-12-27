#include <iostream>
#include "uhi/uhi.h"

int main(int argc, char **argv) {
    if (argc > 2) {
        std::cerr << "Usage: " << argv[0] << " [policy.nn]\n";
        return 1;
    }

    PolicyNetwork network;
    if (argc == 2 && !network.load(argv[1])) {
        std::cerr << "Cannot load policy network: " << argv[1] << '\n';
        return 1;
    }

    UHI uhi(argc == 2 ? &network : nullptr);

    uhi.uhi_loop();

    return 0;
}
