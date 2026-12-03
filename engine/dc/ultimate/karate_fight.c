/* Battle's Chao Karate fight (karate_fight.h). its numbers are Battle's
 * (ChaoStgKarate's lbl_71_data_167E0 to 1689C and lbl_71_rodata_420 to
 * 4D0; ULTIMATE.md, step 8). Battle's fighters play Karate's own motion
 * sequences; the Dreamcast's Chao play the nearest of their own: boxing to
 * stand and charge, a punch (GENKOTU) or a jab (BOXING2) to attack, hit
 * (GENKOTU_YARARE) or knocked flying (FUTTOBU) when struck, crying when
 * discouraged */
#include <ninja.h>
#include <sg_xpt.h>
#include <stdlib.h>
#include <string.h>

#include "chao/behavior.h"
#include "chao/body.h"
#include "chao/garden.h"
#include "chao/face.h"
#include "chao/genes.h"
#include "chao/identity.h"
#include "chao/life.h"
#include "chao/motion.h"
#include "chao/motion_ids.h"
#include "chao/residents.h"
#include "chao/work.h"
#include "engine/dc/ultimate/chao_motions.h"
#include "engine/dc/ultimate/goods.h"
#include "engine/dc/ultimate/hats.h"
#include "engine/dc/ultimate/karate_fight.h"
#include "system/game_state.h"
#include "system/loader.h"
#include "system/text.h"
#include "system/pad.h"
#include "system/task.h"

/* lbl_71_data_167E0's constants */
#define BASE 1000.0F
#define SPEED_PER_RUN 1.5F
#define ATTACK_BASE 1200.0F
#define CHARGE_FULL 400.0F
#define HEAVY_ATTACK 1600.0F
#define HEAVY_CHARGE 0.87F
#define HIT_BASE 0.1F
#define HIT_RATIO 1.5F
#define HIT_ZEAL 50.0F
#define MISS_ZEAL 100.0F
#define MISS_LUCK (-50.0F)
#define DISCOURAGE_FROM 500.0F
#define DISCOURAGE_LEADER 2000.0F
#define DISCOURAGE_OTHER 4000.0F
#define CHEER_BASE 100.0F
#define CHEER_LUCK 300.0F
#define CHEER_MOST 200.0F
#define DAMAGE_ZEAL 3.0F
#define MEDIUM_BLOW 300.0F
#define HEAVY_BLOW 700.0F
#define LEAST_DAMAGE 50.0F
#define ZEAL_DRAIN 1800.0F
#define ZEAL_RECOVERED 980.0F
#define REACH 5.0F
#define LUNGE_GAP 3.0F
#define ATTACK_FRAMES 30
#define WIND_UP_FRAMES 12
#define ATTACK_MOST 150
#define HIT_FRAME 12
#define RETURN_FRAMES 20
#define STAGGER_FRAMES 30

/* the rivals' tables, raw big-endian (BT_KARATE_RIVALS.PRS) */
#define RIVAL_ROW 10
#define POINTS_AT 0x110
#define LOOKS_AT 0x2d0
#define LOOK_ROW 0x34
static Uint8 *rivals;
static char rival_names[32][8];

/* Karate's moves (BT_KARATE_MOVES.PRS, lbl_71_data_168A0): link frames, the
 * Chao motion, eye and mouth, and hit frames, raw big-endian */
#define MOVES 53
#define MOVE_BYTES 0x2c
enum {
    MOVE_READY = 0,
    MOVE_CHARGE = 1,
    MOVE_CHARGE_KEEN = 2,
    MOVE_WIND_UP = 3,
    MOVE_SPECIAL = 4,
    MOVE_SPECIAL_HEAVY = 5,
    MOVE_PUNCH = 7,
    MOVE_PUNCH_HEAVY = 8,
    MOVE_HIT = 9,
    MOVE_HIT_MEDIUM = 10,
    MOVE_HIT_HEAVY = 11,
    MOVE_DOWN = 12,
    MOVE_DISCOURAGED = 20
};
static Uint8 *moves;

static Float unit(void)
{
    return rand() / (RAND_MAX + 1.0F);
}

static Uint16 be16(const Uint8 *at)
{
    return (Uint16)((at[0] << 8) | at[1]);
}

static Uint32 be32(const Uint8 *at)
{
    return ((Uint32)at[0] << 24) | ((Uint32)at[1] << 16) |
           ((Uint32)at[2] << 8) | at[3];
}

static Float move_float(int move, int field)
{
    Uint32 word = be32(moves + move * MOVE_BYTES + 16 + field * 4);
    Float value;

    memcpy(&value, &word, 4);
    return value;
}

/* play move as fn_59_3FF60 does: its motion, linked in its frames, and its
 * eye and mouth where it names them. without Battle's moves, the
 * Dreamcast's nearest motion stands in */
static void play_move(struct task *chao, int move, int fallback)
{
    const Uint8 *at;
    Sint32 motion, eye, mouth;

    if (moves == NULL || move < 0 || move >= MOVES) {
        chao_link_motion(chao, fallback);
        return;
    }
    at = moves + move * MOVE_BYTES;
    motion = (Sint32)be32(at + 4);
    if (motion < 0 || motion >= chao_motions_count()) {
        chao_link_motion(chao, fallback);
        return;
    }
    chao_link_motion_frames(chao, motion, (Uint16)((at[0] << 8) | at[1]));
    eye = (Sint32)be32(at + 8);
    mouth = (Sint32)be32(at + 12);
    if (eye >= 0) {
        chao_set_eye(chao, eye);
    }
    if (mouth >= 0) {
        chao_set_mouth(chao, mouth);
    }
}

/* the move's first hit frame, or -1: the frame of its motion a blow lands */
static Float hit_frame(int move)
{
    if (moves == NULL || move < 0 || move >= MOVES) {
        return -1.0F;
    }
    return move_float(move, 2);
}

Bool karate_rivals_load(void)
{
    if (moves == NULL && chao_motions_count() > CHAO_ANIM_COUNT) {
        moves = loader_read_prs_alloc("BT_KARATE_MOVES.PRS");
    }
    Uint8 *names;
    Uint32 first, offset, i, j;

    if (rivals == NULL) {
        rivals = loader_read_prs_alloc("BT_KARATE_RIVALS.PRS");
        /* MsgChaoKarateName: the rivals' names, in the Chao names' code,
         * English or Japanese */
        names = loader_read_prs_alloc(game_state.text_language == TEXT_JAPANESE
                                          ? "MSGCHAOKARATENAME_J.PRS"
                                          : "MSGCHAOKARATENAME_E.PRS");
        if (names != NULL) {
            memcpy(&first, names, sizeof(first));
            for (i = 0; i < 32 && i * 4 < first; i++) {
                memcpy(&offset, names + i * 4, sizeof(offset));
                for (j = 0; j < 7 && names[offset + j] != 0; j++) {
                    rival_names[i][j] = (char)names[offset + j];
                }
            }
            loader_free(names);
        }
    }
    return rivals != NULL;
}

/* Battle's skill order in its points rows to the Dreamcast's skills */
static const Sint8 point_skill[7] = {CHAO_SWIM,        CHAO_FLY,     CHAO_RUN,
                                     CHAO_POWER,       CHAO_STAMINA, CHAO_LUCK,
                                     CHAO_INTELLIGENCE};

void karate_rival_record(int level, int round, struct chao_save *save,
                         const struct chao_save *base, const char **name)
{
    struct chao_parameters *p = &save->record.saved.parameters;
    const Uint8 *row, *points, *look;
    int index = (round + level * KARATE_ROUNDS + 2), i;
    Float jitter;
    int value;

    /* a rival starts as a copy of a real Chao's record, whose many fields
     * (feelings, leanings, growth) the Dreamcast's body and palette read,
     * then takes Battle's template's type, color, name and points */
    if (base != NULL) {
        *save = *base;
    } else {
        memset(save, 0, sizeof(*save));
    }
    if (rivals == NULL) {
        return;
    }
    row = rivals + index * RIVAL_ROW;
    /* now and then Battle sends the round's rare rival instead */
    if (row[8] != 0xff && unit() > 0.5F) {
        row = rivals + row[8] * RIVAL_ROW;
    }
    points = rivals + POINTS_AT + row[1] * 16;
    look = rivals + LOOKS_AT + row[4] * LOOK_ROW;
    /* Battle's look row (fn_59_4544C): type, eye, mouth, ball, hat,
     * costume, medal, colour, tone, texture, shiny, then eight parts */
    p->type = look[0];
    p->eye = (Sint8)look[1];
    p->mouth = (Sint8)look[2];
    p->emotion_ball = (Sint8)look[3];
    /* Battle's hats: 1 and 2 are the Dreamcast's; 3 to 15 its own (hats.h);
     * 16 the plain egg shell, the Dreamcast's 3 */
    if (look[4] == 16) {
        p->hat = 3;
    } else if (look[4] >= 3 && look[4] <= 15) {
        p->hat = hats_ready() ? HAT_FROM_BATTLE(look[4]) : 0;
    } else {
        p->hat = look[4] <= 2 ? look[4] : 0;
    }
    p->costume = look[5];
    p->medal = look[6];
    p->color = look[7]; /* 0 on every row Battle has */
    /* Battle's jewels on its own maps (goods.h) */
    p->texture = look[9] >= 1 && look[9] <= 16 ? BATTLE_JEWEL(look[9]) : 0;
    p->shiny = look[10];
    memset(p->name, 0, sizeof(p->name));
    p->garden = CHAO_AREA_NEUTRAL;
    p->classroom_slot = -1;
    /* seven parts (0xff empty, the Dreamcast's CHAO_NO_PART); the byte
     * after them is 0 on nearly every row, so the eighth slot stays empty */
    for (i = 0; i < CHAO_PART_SLOTS; i++) {
        p->animal_parts[i] = i < 7 ? (Sint8)look[11 + i] : CHAO_NO_PART;
    }
    for (i = 0; i < 7; i++) {
        /* points * (1 + 0.05 - 0.1 rand), as fn_71_11038 */
        jitter = 1.0F + (0.05F - 0.1F * unit());
        value = (int)(be16(points + i * 2) * jitter);
        p->stats[point_skill[i]] = (Uint16)(value < 0      ? 0
                                            : value > 9999 ? 9999
                                                           : value);
    }
    memcpy(p->name, rival_names[row[3] & 31], sizeof(p->name) - 1);
    if (name != NULL) {
        *name = rival_names[row[3] & 31];
    }
}

static int hold_behavior(struct task *chao)
{
    (void)chao;
    return BEHAVIOR_CONTINUE;
}

/* the fighter keeps its line and faces the other: the Dreamcast's Chao
 * would wander off by their own will and their mover */
static void face(struct karate_fighter *f)
{
    NJS_POINT3 *pos = &f->chao->work->pos;

    pos->y = f->home.y;
    pos->z = f->home.z;
    f->chao->work->ang.y = f->side == 0 ? 0 : 0x8000;
    CHAO_WORK(f->chao)->flags &= ~CHAO_MOVES;
    if (chao_current_behavior(f->chao) != hold_behavior) {
        chao_set_behavior(f->chao, hold_behavior);
    }
}

void karate_fighter_start(struct karate_fighter *f, struct task *chao, int side,
                          const NJS_POINT3 *position)
{
    const struct chao_parameters *p = &CHAO_WORK(chao)->profile.parameters;

    memset(f, 0, sizeof(*f));
    f->chao = chao;
    f->side = side;
    f->home = *position;
    /* fn_71_11038's fields, from the skills' points */
    f->defence = BASE + p->stats[CHAO_SWIM];
    f->evasion = BASE + p->stats[CHAO_FLY];
    f->speed = (BASE + SPEED_PER_RUN * p->stats[CHAO_RUN]) / BASE;
    f->attack = ATTACK_BASE + p->stats[CHAO_POWER];
    f->accuracy =
        BASE + p->stats[CHAO_SWIM] / 2.0F - p->stats[CHAO_POWER] / 3.0F;
    f->intelligence = p->stats[CHAO_INTELLIGENCE];
    f->luck = p->stats[CHAO_LUCK];
    f->hp = f->hp_most = BASE + p->stats[CHAO_STAMINA];
    f->zeal = BASE;
    f->state = KARATE_READY;
    chao->work->pos = *position;
    CHAO_WORK(chao)->flags &= ~CHAO_MOVES;
    face(f);
    chao_set_behavior(chao, hold_behavior);
    /* fn_71_F8F8: the stance by luck */
    play_move(chao,
              f->luck < 300.0F   ? MOVE_READY
              : f->luck < 500.0F ? MOVE_CHARGE
                                 : MOVE_CHARGE_KEEN,
              CHAO_ANIM_BOXING1);
    /* shape it again: its palette went to the slot it had before the
     * garden registered it, and its own slot would stay unset (dark) */
    CHAO_WORK(chao)->shape.flags |= CHAO_SHAPE_RESHAPE;
}

void karate_fighter_hold(struct karate_fighter *f)
{
    face(f);
}

void karate_match_start(struct karate_match *m)
{
    m->frames = 0;
    m->seconds = KARATE_SECONDS;
    m->over = FALSE;
    m->winner = 2;
}

/* who leads by HP, as fn_71_133CC: 0, 1, or 2 for even */
static int leader(const struct karate_match *m)
{
    int a = (int)(100.0F * m->fighter[0].hp / m->fighter[0].hp_most);
    int b = (int)(100.0F * m->fighter[1].hp / m->fighter[1].hp_most);

    return a == b ? 2 : a > b ? 0 : 1;
}

static void enter(struct karate_fighter *f, int state)
{
    f->state = state;
    f->step = 0;
    f->timer = 0;
}

static Float cheer_amount(const struct karate_fighter *f)
{
    Float amount = CHEER_BASE + CHEER_LUCK * (f->luck / BASE);

    return amount > CHEER_MOST ? CHEER_MOST : amount;
}

/* a blow lands on f, from attacker (fn_71_1010C) */
static void strike(struct karate_match *m, struct karate_fighter *f,
                   const struct karate_fighter *attacker)
{
    Float scale, damage, least;

    if (unit() >= 0.1F || unit() <= 0.9F) {
        scale = 1.1F - 0.2F * unit();
    } else {
        scale = 1.3F;
    }
    damage = attacker->attack * scale - f->defence;
    least = f->hp_most * (LEAST_DAMAGE / BASE);
    if (damage < least) {
        damage = least;
    }
    f->damage = damage;
    f->hp -= damage;
    if (f->hp <= 0.0F) {
        f->hp = 0.0F;
        m->over = TRUE;
        m->winner = f->side == 0 ? 1 : 0;
    }
    f->zeal -= damage / DAMAGE_ZEAL;
    if (f->zeal < 0.0F) {
        f->zeal = 0.0F;
    }
    f->struck_hard = damage >= MEDIUM_BLOW;
    enter(f, KARATE_STRUCK);
    /* fn_71_1010C: the reaction by the blow; fn_71_10AD4: down at 0 */
    if (f->hp <= 0.0F) {
        play_move(f->chao, MOVE_DOWN, CHAO_ANIM_FUTTOBU);
    } else {
        play_move(f->chao,
                  damage >= HEAVY_BLOW    ? MOVE_HIT_HEAVY
                  : damage >= MEDIUM_BLOW ? MOVE_HIT_MEDIUM
                                          : MOVE_HIT,
                  damage >= MEDIUM_BLOW ? CHAO_ANIM_FUTTOBU
                                        : CHAO_ANIM_GENKOTU_YARARE);
    }
}

static void fighter_step(struct karate_match *m, struct karate_fighter *f)
{
    struct karate_fighter *other = &m->fighter[f->side ^ 1];
    NJS_POINT3 *pos = &f->chao->work->pos;
    Float threshold, p, gap;

    if (f->state == KARATE_READY || f->state == KARATE_DONE) {
        face(f);
        return;
    }
    /* fn_71_EDE8: zeal drains, slower for the intelligent */
    f->zeal -= BASE / (ZEAL_DRAIN + ZEAL_DRAIN * (f->intelligence / BASE));
    if (f->zeal <= 0.0F) {
        f->zeal = 0.0F;
        if (f->state != KARATE_DISCOURAGED && f->state != KARATE_STRUCK) {
            enter(f, KARATE_DISCOURAGED);
        }
    }
    f->timer++;
    switch (f->state) {
    case KARATE_CHARGE:
        if (f->step == 0) {
            f->step = 1;
            /* fn_71_FAB8 */
            play_move(f->chao,
                      f->luck >= 500.0F ? MOVE_CHARGE_KEEN : MOVE_CHARGE,
                      CHAO_ANIM_BOXING1);
            /* a flagging Chao may lose heart, more so behind */
            if (f->zeal < DISCOURAGE_FROM) {
                p = (DISCOURAGE_FROM - f->zeal) / (leader(m) == f->side
                                                       ? DISCOURAGE_LEADER
                                                       : DISCOURAGE_OTHER);
                if (unit() < p) {
                    enter(f, KARATE_DISCOURAGED);
                    break;
                }
            }
        }
        f->charge += f->speed * (1.0F + 0.15F * unit() - 0.3F);
        threshold = f->attack >= HEAVY_ATTACK ? CHARGE_FULL * HEAVY_CHARGE
                                              : CHARGE_FULL;
        if (f->charge >= threshold) {
            enter(f, KARATE_ATTACK);
            f->special = unit() >= 0.5F;
            /* fn_71_FCC8: the wind-up, then the blow */
            play_move(f->chao, MOVE_WIND_UP, CHAO_ANIM_BOXING1);
            f->move = f->special
                          ? (f->attack > HEAVY_ATTACK ? MOVE_SPECIAL_HEAVY
                                                      : MOVE_SPECIAL)
                          : (f->attack > HEAVY_ATTACK ? MOVE_PUNCH_HEAVY
                                                      : MOVE_PUNCH);
        }
        break;
    case KARATE_ATTACK:
        /* step in to the other, strike at HIT_FRAME */
        gap = other->chao->work->pos.x - pos->x;
        if (gap > LUNGE_GAP || gap < -LUNGE_GAP) {
            pos->x += (gap > 0 ? 1.0F : -1.0F) * 0.6F;
        }
        if (f->timer == WIND_UP_FRAMES) {
            play_move(f->chao, f->move,
                      f->special ? CHAO_ANIM_BOXING2 : CHAO_ANIM_GENKOTU);
        }
        /* the blow lands on its move's hit frame (Battle's motion marks it),
         * or HIT_FRAME after the wind-up without Battle's moves */
        if (!f->landed && f->timer > WIND_UP_FRAMES &&
            (hit_frame(f->move) >= 0.0F
                 ? chao_motion_frame(f->chao) >= hit_frame(f->move)
                 : f->timer == WIND_UP_FRAMES + HIT_FRAME)) {
            f->landed = TRUE;
            gap = other->chao->work->pos.x - pos->x;
            if (gap < 0) {
                gap = -gap;
            }
            /* fn_71_EA20 */
            p = HIT_BASE +
                HIT_RATIO * (f->accuracy / (f->accuracy + other->evasion));
            if (p > 1.0F) {
                p = 1.0F;
            }
            if (gap <= REACH && other->state != KARATE_STRUCK && unit() < p) {
                strike(m, other, f);
                f->zeal += HIT_ZEAL;
                if (f->zeal > BASE) {
                    f->zeal = BASE;
                }
            } else {
                f->zeal -= MISS_ZEAL - MISS_LUCK * (f->luck / BASE);
                if (f->zeal < 0.0F) {
                    f->zeal = 0.0F;
                }
            }
        }
        /* the attack lasts its move: until the motion ends past its hit, or
         * ATTACK_FRAMES without Battle's moves, at most ATTACK_MOST */
        if ((hit_frame(f->move) >= 0.0F
                 ? f->landed && chao_motion_ended(f->chao)
                 : f->timer >= WIND_UP_FRAMES + ATTACK_FRAMES) ||
            f->timer >= ATTACK_MOST) {
            f->charge = 0.0F;
            f->landed = FALSE;
            enter(f, KARATE_HIT);
        }
        break;
    case KARATE_HIT:
        /* back to its place */
        pos->x += (f->home.x - pos->x) * 0.2F;
        if (f->timer >= RETURN_FRAMES) {
            pos->x = f->home.x;
            enter(f, KARATE_CHARGE);
        }
        break;
    case KARATE_STRUCK:
        pos->x += (f->home.x - pos->x) * 0.2F;
        f->charge += 0.5F * f->speed * (1.0F + 0.1F * unit() - 0.2F);
        if (f->timer >=
            (f->struck_hard ? STAGGER_FRAMES * 2 : STAGGER_FRAMES)) {
            enter(f, f->zeal <= 0.0F ? KARATE_DISCOURAGED : KARATE_CHARGE);
        }
        break;
    case KARATE_DISCOURAGED:
        if (f->step == 0) {
            f->step = 1;
            f->charge = 0.0F;
            play_move(f->chao, MOVE_DISCOURAGED,
                      CHAO_ANIM_CRY_STAND_SHIKUSHIKU);
        }
        /* fn_71_106F0: after a while, one of Battle's sulks */
        if (f->timer == 60) {
            Float roll = unit();

            play_move(f->chao,
                      roll < 0.2F   ? 0x15
                      : roll < 0.4F ? 0x1c
                      : roll < 0.5F ? 0x18
                      : roll < 0.6F ? 0x1a
                      : roll < 0.7F ? 0x17
                      : roll < 0.8F ? 0x1b
                                    : 0x1c,
                      CHAO_ANIM_CRY_STAND_SHIKUSHIKU);
        }
        /* the player cheers with A; Battle's rivals recover in time */
        if (f->cheered_by_pad) {
            if (pad_press_repeat[f->pad] & pad_choose_buttons) {
                f->zeal += cheer_amount(f);
                f->cheered = TRUE;
            }
        } else if (f->timer % 30 == 0) {
            f->zeal += cheer_amount(f) * (0.6F + 0.4F * unit());
        }
        if (f->zeal > ZEAL_RECOVERED) {
            f->zeal = BASE;
            enter(f, KARATE_CHARGE);
        }
        break;
    }
    face(f);
}

void karate_match_step(struct karate_match *m)
{
    int i;

    if (m->over) {
        for (i = 0; i < 2; i++) {
            face(&m->fighter[i]);
        }
        return;
    }
    if (m->frames == 0) {
        for (i = 0; i < 2; i++) {
            enter(&m->fighter[i], KARATE_CHARGE);
        }
    }
    for (i = 0; i < 2 && !m->over; i++) {
        fighter_step(m, &m->fighter[i]);
    }
    if (++m->frames % 60 == 0 && --m->seconds <= 0) {
        m->seconds = 0;
        m->over = TRUE;
        m->winner = leader(m);
    }
    if (m->over) {
        for (i = 0; i < 2; i++) {
            struct karate_fighter *f = &m->fighter[i];

            f->state = KARATE_DONE;
            f->chao->work->pos.x = f->home.x;
            face(f);
            chao_link_motion(f->chao, m->winner == i ? CHAO_ANIM_GLAD_STAND_LOOP
                                                     : CHAO_ANIM_GAKKARI);
        }
    }
}
