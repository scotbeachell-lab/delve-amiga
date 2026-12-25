#ifndef SCORES_H
#define SCORES_H
#include <exec/types.h>

#define NUM_SCORES 8
typedef struct {
    char name[4];                     /* 3 letters + 0 */
    LONG score;                       /* 0 = empty row */
    WORD depth, level, kills, pad;
} Score;
extern Score scores[NUM_SCORES];

/* load and save use dos.library: only call them while the OS is running */
void scores_load(void);
BOOL scores_save(void);
LONG hero_score(void);
WORD scores_insert(void);             /* add the current run; its row, or -1 */
#endif
