/* The frame renderer checked against the scanline renderer (render_check.c). */
#pragma once

int render_check_args(int *argc, char **argv);   /* takes its options out; 1 = on */
int render_check_report(void);                   /* after the run; 1 = mismatches */
