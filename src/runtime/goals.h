/* goals.c: what a mission of the story asks for, as it stands now, and advice on it. */
enum { GOAL_COUNT, GOAL_DONE, GOAL_VILLAGE, GOAL_LIFE, GOAL_TIME, GOALS = 9 };
typedef struct {
    int kind, ok;                         /* ok: reached, destroyed, or safe; -1 lost */
    int now, need;                        /* of a count; health; people left; seconds */
    char name[40];
} Goal;
typedef struct { uint8_t x, y; const char* name; } Spot;
typedef struct { const char* hard; Spot spot[9]; const char* tip[8]; } Advice;

int  goals_mission(void);                 /* 1 to 30 while one of them is played, or 0 */
const char* goals_now(Goal* g, int* n);   /* the sentence, and the lines under it */
const Advice* goals_advice(int mission);
