#ifndef GROWTH_H
#define GROWTH_H

#include <stdbool.h>
#include "game_types.h"

/*
 * Growth system: three sizes of energy orb (small +1, medium +3, large +5),
 * several orbs on the map at once, automatic refilling, and gradual growth.
 */

/* --- orb properties (shared by the rules and by the renderer) --- */
int   growth_orb_value(OrbSize size);        /* segments gained: 1 / 3 / 5          */
float growth_orb_radius(OrbSize size);       /* drawn radius as a fraction of a cell */
int   growth_orb_rings(OrbSize size);        /* decorative rings: 0 / 1 / 2          */

/* --- spawning --- */
OrbSize growth_roll_orb_size(void);          /* rand(): 60% small, 30% medium, 10% large */
int     growth_target_orb_count(const GameState *state);   /* how many orbs the map should hold */
void    growth_refill_orbs(GameState *state);              /* top the map up to that number     */

/* --- growing the snake --- */
void growth_add(Snake *s, int amount);       /* queue `amount` new segments                      */
bool growth_update(Snake *s, float dt);      /* adds queued segments one by one; true if it did  */

#endif /* GROWTH_H */
