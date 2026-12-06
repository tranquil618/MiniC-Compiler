#include <iostream>
#include <string_view>

int main(int argc, char* argv[]) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "Usage: minic --help\n"
                     "MiniC compiler skeleton. Source compilation is pending.\n";
        return 0;
    }

    std::cerr << "minic: source compilation is not implemented yet.\n";
    return 1;
}
