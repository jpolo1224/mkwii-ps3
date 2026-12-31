/* order.h — what is looked at one after another in every picture, in the order of the last one.
 *
 * The same shapes, textures, materials and lists come again with every picture, nearly in the same order, and each lies in
 * a line of memory of its own that a PS3 waits 450 cycles for. A picture's order is written down as it goes by; the next
 * picture follows it and asks for what comes a few places later while it still works on what is there. The order itself lies
 * in a row, 32 to a line, and is asked for too. It only says what to ask for: where it is wrong, nothing is but the time.
 */
#ifndef GX_ORDER_H
#define GX_ORDER_H
#include <stdint.h>

#define ORDER_ROOM 4096u
#define ORDER_LOOK 8u           /* so many left out are passed over */
typedef struct {
    uint32_t list[2][ORDER_ROOM + 64u] __attribute__((aligned(128)));
    uint32_t which, n, pos;     /* the one written now, how many are in it, where the other one is */
} Order;

/* `v` is what comes now, not 0. What came `far` places after it in the last picture, or 0. */
static inline uint32_t order_next(Order *o, uint32_t v, uint32_t far)
{
    uint32_t *const now = o->list[o->which], *const was = o->list[o->which ^ 1u];
    uint32_t p = o->pos;
    const uint32_t n = o->n;
    if (n < ORDER_ROOM) { now[n] = v; o->n = n + 1u; }
    if (was[p] != v) {
        uint32_t k = 1u;
        while (k <= ORDER_LOOK && was[p + k] != v) k++;
        if (k > ORDER_LOOK) return 0;
        p += k;
    }
    o->pos = p + 1u;
    if (!(p & 31u)) { __builtin_prefetch(&was[p + 64u]); __builtin_prefetch(&now[n + 64u], 1); }
    return was[p + far];
}

/* A picture ends. */
static inline void order_turn(Order *o)
{
    uint32_t i, *const now = o->list[o->which];
    for (i = 0; i < 32u; i++) now[o->n + i] = 0;    /* nothing equals what is behind the end */
    o->which ^= 1u; o->n = 0; o->pos = 0;
}
#endif
