/* Tools for mapping the game's RAM (explore.c). */
#pragma once

int  explore_args(int *argc, char **argv);   /* takes its options out; 1 = on */
void explore_observe(long frame);            /* after each frame */
void explore_end(void);
