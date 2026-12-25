/* High score table, kept in a small file next to the executable. */
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "game.h"
#include "scores.h"

#define SCORE_FILE  ((CONST_STRPTR)"PROGDIR:delve.scores")
#define SCORE_MAGIC 0x444c5631UL      /* "DLV1": change it if Score changes */

typedef struct { ULONG magic; Score rows[NUM_SCORES]; ULONG sum; } ScoreFile;

Score scores[NUM_SCORES];
static ScoreFile file;

static ULONG checksum(const ScoreFile *f)
{
    const UBYTE *p = (const UBYTE *)f->rows;
    ULONG s = SCORE_MAGIC;
    WORD i;
    for (i = 0; i < (WORD)sizeof(f->rows); i++) s = ((s << 5) | (s >> 27)) ^ p[i];
    return s;
}

/* no "please insert volume" requesters: nobody could see or answer them */
static APTR quiet_requesters(APTR win)
{
    struct Process *me = (struct Process *)FindTask(NULL);
    APTR old = me->pr_WindowPtr;
    me->pr_WindowPtr = win;
    return old;
}

/* a missing or damaged file leaves the table empty */
void scores_load(void)
{
    APTR old = quiet_requesters((APTR)-1);
    BPTR f = Open(SCORE_FILE, MODE_OLDFILE);
    WORD i;
    if (f) {
        LONG n = Read(f, &file, sizeof(file));
        Close(f);
        if (n == (LONG)sizeof(file) && file.magic == SCORE_MAGIC && file.sum == checksum(&file))
            for (i = 0; i < NUM_SCORES; i++) scores[i] = file.rows[i];
    }
    quiet_requesters(old);
}

BOOL scores_save(void)
{
    APTR old = quiet_requesters((APTR)-1);
    BOOL ok = 0;
    BPTR f;
    WORD i;
    file.magic = SCORE_MAGIC;
    for (i = 0; i < NUM_SCORES; i++) file.rows[i] = scores[i];
    file.sum = checksum(&file);
    f = Open(SCORE_FILE, MODE_NEWFILE);
    if (f) {
        struct DevProc *dp;
        ok = Write(f, &file, sizeof(file)) == (LONG)sizeof(file);
        if (!Close(f)) ok = 0;
        /* the game is about to stop the OS again: get the data onto the disk first */
        dp = GetDeviceProc(SCORE_FILE, NULL);
        if (dp) {
            DoPkt(dp->dvp_Port, ACTION_FLUSH, 0, 0, 0, 0, 0);
            FreeDeviceProc(dp);
        }
    }
    quiet_requesters(old);
    return ok;
}

/* gold is left out, so spending it at camp never costs points */
LONG hero_score(void)
{
    return (LONG)(hero.depth - 1) * 500 + (LONG)(hero.level - 1) * 100 + (LONG)hero.kills * 10;
}

WORD scores_insert(void)
{
    LONG s = hero_score();
    WORD i, row = 0;
    if (s <= 0) return -1;
    while (row < NUM_SCORES && scores[row].score >= s) row++;
    if (row == NUM_SCORES) return -1;
    for (i = NUM_SCORES - 1; i > row; i--) scores[i] = scores[i - 1];
    str_cpy(scores[row].name, "AAA");
    scores[row].score = s;
    scores[row].depth = hero.depth;
    scores[row].level = hero.level;
    scores[row].kills = hero.kills;
    scores[row].pad = 0;
    return row;
}
