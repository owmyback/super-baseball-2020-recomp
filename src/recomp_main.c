/* The generator: recompiles the program from the disc's files into C.
 *   sb2020_recomp --game-path game --out generated [--entries FILE]... */
#include "game.h"
#include <neogeorecomp/recomp.h>

int main(int argc, char **argv) { return ng_recomp_main_cd(argc, argv, &k_sb2020); }
