#include <iostream>

#include "CLIBot.h"
#include "Zobrist.h"
#include "include/Fen.h"

int main(const int argc, char* argv[]){
    CliBot engine;
    UCIParser parser;
    Zobrist::init();

    // command line bench: OnyxCPP.exe bench [depth]
    if (argc > 1 && std::string(argv[1]) == "bench") {
        BenchCommand bench;
        if (argc > 2) bench.depth = std::stoi(argv[2]);
        engine.HandleCommand(bench);
        return 0;
    }

    std::string line;

    // UCI engines read commands line-by-line from stdin
    while (std::getline(std::cin, line)) {
        if (line.empty())
            continue;

        auto cmd = parser.parse(line);
        if (cmd.has_value()) {
            engine.HandleCommand(cmd.value());

            // Optional: break on quit
            if (std::holds_alternative<QuitCommand>(cmd.value()))
                break;
        }
    }

    return 0;
}