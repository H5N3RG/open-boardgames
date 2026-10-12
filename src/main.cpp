// Open Boardgames – Programmstart.
#include <algorithm>
#include <cstdlib>
#include <string>

#include "games/games.hpp"
#include "shell/shell.hpp"

int main(int argc, char** argv) {
    Shell shell;
    registerGames(shell);
    for (int i = 1; i + 1 < argc; i++) {
        std::string a = argv[i];
        if (a == "--game") shell.startGame = argv[++i];
        else if (a == "--scene") shell.startScene = argv[++i];
        else if (a == "--shot") shell.shotFile = argv[++i];
        else if (a == "--frames") shell.shotFrames = std::max(2, std::atoi(argv[++i]));
    }
    shell.run();
    return 0;
}
