#include "games.hpp"

#include "chess/module.hpp"
#include "mill/module.hpp"
#include "shell/shell.hpp"

void registerGames(Shell& shell) {
    shell.addGame(chess::gameInfo());
    shell.addGame(mill::gameInfo());
}
