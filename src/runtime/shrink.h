#ifndef SHRINK_H
#define SHRINK_H
/* Save states without what is in the game's own boxes: see shrink.c. */
#define SHRINK_BOXES 16
typedef struct { char name[16]; uint32_t size, sum; } shrink_box;
uint32_t shrink_sum(const void* p, uint32_t n);
uint8_t* shrink(const uint8_t* a, uint32_t n, uint32_t* out_n, shrink_box* used, int* nused);     /* malloc'd; NULL: keep it whole */
uint8_t* shrink_library(const shrink_box* b, int n, uint32_t* total);                              /* malloc'd; NULL: other game files */
int      shrink_back(const uint8_t* in, uint32_t in_n, const uint8_t* lib, uint32_t total, uint8_t* out, uint32_t n);
#endif
