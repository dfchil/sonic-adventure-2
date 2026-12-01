/* the Ultimate Edition's Kindergarten (ULTIMATE.md, step 4): Battle's remade
 * map and rooms, from the files make dc-disc BATTLE=... adds to the disc. a
 * disc without them keeps the Dreamcast's Kindergarten as it was */
#ifndef ENGINE_DC_ULTIMATE_KINDER_ULTIMATE_H
#define ENGINE_DC_ULTIMATE_KINDER_ULTIMATE_H
#include <ninja.h>
#include <sg_xpt.h>

struct land_table;

/* at the Kindergarten's start and stop: finds Battle's files, and loads and
 * frees the doors and the object textures */
void kinder_ultimate_start(void);
void kinder_ultimate_stop(void);
/* whether this disc holds Battle's Kindergarten */
Bool kinder_ultimate_active(void);
/* Battle's land for room, a KINDER_ room, loaded in place of the last one
 * this returned, which world_land_stop must have let go. NULL for a room
 * Battle has no land for */
struct land_table *kinder_ultimate_land(Sint32 room);
/* Battle's door for room (Battle numbers doors by their room: 8 is the
 * Fortune-Telling House) and the textures it draws with. FALSE where there
 * is none */
Bool kinder_ultimate_door(Sint32 room, NJS_CNK_OBJECT **object,
                          NJS_MOTION **motion);
NJS_TEXLIST *kinder_ultimate_object_texlist(void);
/* the rooms' figures Battle draws, after the doors in BT_KINDER_DOORS.PRS:
 * the fortune teller's lit candelabra. NULL where there is none */
enum kinder_figure { KINDER_FIGURE_CANDELABRA };
NJS_CNK_OBJECT *kinder_ultimate_figure(int figure);
/* Battle's corridor entrance for a Dreamcast corridor entrance (a door's
 * slot, rooms.h), which Battle numbers differently */
Sint32 kinder_ultimate_corridor_entrance(Sint32 entrance);
/* a line of Battle's corridor text (MsgAlKinderCo): 4 is "Fortune-Telling
 * House". NULL where it didn't load */
const char *kinder_ultimate_corridor_text(int line);

/* show text in the room's dialog, broken into its lines
 * (kinder_bt_rooms.c) */
void kinder_bt_show(const char *text);

#endif
