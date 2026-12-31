/* A path clicked out with Shift, point by point (squad.c); kept in the world's memory, so save states have it. */
#ifndef BB_WALK_H
#define BB_WALK_H
#include <stdint.h>
enum { WALK_MOST = 64, WALKS = 160, WALK_STEPS = 250 };
typedef struct {
    uint16_t id;                          /* the object's number and 1; 0: nobody */
    uint8_t of, n, at, done, tries, straight;      /* whose; points, the one he goes to; he is there; the way to it is a straight line */
    uint8_t sx, sy, ex, ey;               /* where he began; where this part ends for him */
    uint8_t xy[WALK_MOST][2];
} Walk;
const Walk* squad_walk(uint32_t o);       /* or NULL */
void squad_path(uint32_t p, int x, int y);          /* the order: the chosen go on to that square */
int  squad_path_end(int* x, int* y, int* n);        /* where the chosen one's path ends, or he stands; his object */
/* path.c. The squares from one to another: how many, -1 if there is no way (to[0] is then the nearest one). */
int  bb_route(uint32_t who, int sx, int sy, int gx, int gy, uint8_t (*to)[2], int* straight);
void bb_route_lay(const uint8_t (*to)[2], int n);   /* the next search for a way that ends there takes these; n 0: no more */
/* ui.c: Shift is held and a click would add a point: from there to there */
int  ui_path_next(int* x0, int* y0, int* x1, int* y1);
#endif
