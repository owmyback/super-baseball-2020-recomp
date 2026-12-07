/* Infield coverage (mods/infield-coverage.md): who goes for a batted ball and who covers
 * which base. */
#pragma once

int  coverage_args(int *argc, char **argv);   /* takes --cover-log, --cover-fix out of argv */
void coverage_init(int fix, int switchable);  /* fix: the setting (--cover-fix forces it on); switchable:
                                                 coverage_set() may turn it on later */
void coverage_set(int fix);                   /* the menu's choice, from the next batted ball */
int  coverage_on(void);
void coverage_frame(long frame);              /* once a game frame */
