/* The game: the recompiled program on neogeorecomp's Neo Geo CD board.
 * Built without the recompiled code (no SB2020_GAME_DIR at configure time)
 * it runs the program in the interpreter. */
#include "game.h"

#ifdef SB2020_RECOMPILED
extern const ng_func_entry_t ng_recomp_table[];
extern const size_t ng_recomp_count;
#endif

int main(int argc, char **argv) {
#ifdef SB2020_RECOMPILED
    return ng_main_cd(argc, argv, &k_sb2020, ng_recomp_table, ng_recomp_count);
#else
    return ng_main_cd(argc, argv, &k_sb2020, NULL, 0);
#endif
}
