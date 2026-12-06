/* The game: the recompiled program on neogeorecomp's Neo Geo CD board.
 * Built without the recompiled code (neither SB2020_DISC nor
 * SB2020_GAME_DIR at configure time) it runs the program in the interpreter. */
#include "game.h"
#include "disc.h"

#ifdef SB2020_RECOMPILED
extern const ng_func_entry_t ng_recomp_table[];
extern const size_t ng_recomp_count;
extern const uint32_t ng_recomp_program_crc32, ng_recomp_program_size;
#endif

int main(int argc, char **argv) {
    ng_cd_game_t game = k_sb2020;
    game.open_disc = disc_open;
#ifdef SB2020_RECOMPILED
    game.program_crc32 = ng_recomp_program_crc32;
    game.program_size = ng_recomp_program_size;
    return ng_main_cd(argc, argv, &game, ng_recomp_table, ng_recomp_count);
#else
    return ng_main_cd(argc, argv, &game, NULL, 0);
#endif
}
