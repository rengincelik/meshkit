#include <iostream>
#include "meshkit/version.hpp"

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cout << "meshcheck " << meshkit::version() << "\nusage: meshcheck <file>\n";
        return 1;
    }
    std::cout << "meshcheck " << meshkit::version() << ": not implemented yet (" << argv[1] << ")\n";
    return 0;
}
