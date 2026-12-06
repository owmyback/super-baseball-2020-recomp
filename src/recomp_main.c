/* The generator: recompiles the program into C, from the disc image or
 * from the extracted files.
 *   sb2020_recomp (--disc IMAGE | --game-path DIR) --out generated [--entries FILE]... */
#include "game.h"
#include "disc.h"
#include <neogeorecomp/recomp.h>

int main(int argc, char **argv) {
    ng_cd_game_t game = k_sb2020;
    game.open_disc = disc_open;
    return ng_recomp_main_cd(argc, argv, &game);
}
