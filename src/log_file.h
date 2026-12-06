/* The run's log as a file (see log_file.c). */
#pragma once

const char *log_file_start(const char *dir);   /* the file's path, or NULL (stderr as it was) */
void        log_file_stop(void);               /* copies what is left to the console */
