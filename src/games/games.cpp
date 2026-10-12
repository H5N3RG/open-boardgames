#include "games.hpp"

#include "checkers/module.hpp"
#include "chess/module.hpp"
#include "klondike/module.hpp"
#include "mill/module.hpp"
#include "shell/shell.hpp"

void registerGames(Shell& shell) {
    shell.addGame(chess::gameInfo());
    shell.addGame(mill::gameInfo());
    shell.addGame(checkers::gameInfo());
    shell.addGame(klondike::gameInfo());
}
