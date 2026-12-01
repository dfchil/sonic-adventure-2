/* Battle's Chao Karate fight (ULTIMATE.md, step 8): KarateChaoExec's rules
 * (ChaoStgKarate fn_71_10E0C and its states, fn_71_EDE8, fn_71_EA20), on
 * the Dreamcast's own Chao */
#ifndef ENGINE_DC_ULTIMATE_KARATE_FIGHT_H
#define ENGINE_DC_ULTIMATE_KARATE_FIGHT_H
#include <ninja.h>
#include <sg_xpt.h>

struct task;
struct chao_save;

#define KARATE_LEVELS 4   /* Beginner, Standard, Expert, Super */
#define KARATE_ROUNDS 5
#define KARATE_SECONDS 90

enum karate_state {
    KARATE_READY = 1,
    KARATE_CHARGE,
    KARATE_ATTACK,
    KARATE_HIT,
    KARATE_STRUCK = 6,
    KARATE_DISCOURAGED,
    KARATE_DONE
};

struct karate_fighter {
    struct task *chao;
    int side;              /* 0 on the left, 1 on the right */
    Bool cheered_by_pad;   /* A cheers it (player side's pad) */
    int pad;
    /* KarateChaoExec's fields (+0x20 on) */
    Float defence, evasion, speed, attack, accuracy, intelligence;
    Float zeal, hp, hp_most, luck, charge;
    int state, step, timer, frame;
    Bool struck, struck_hard, special, landed, cheered;
    int move;              /* the attack's move (Battle's 4, 5, 7 or 8) */
    Float damage;          /* the last blow's, for the HUD */
    NJS_POINT3 home;
};

struct karate_match {
    struct karate_fighter fighter[2];
    int frames, seconds;
    Bool over;
    int winner;            /* 0, 1, or 2 for a draw */
};

/* read the rivals' tables from the disc: FALSE where they aren't there */
Bool karate_rivals_load(void);
/* a rival's record for level's round (0 to 4), made into save from base (a
 * real Chao's record): its look, name and points from Battle's tables,
 * jittered as Battle's are */
void karate_rival_record(int level, int round, struct chao_save *save,
                         const struct chao_save *base, const char **name);
/* start a fighter on chao, at position, facing the other side */
void karate_fighter_start(struct karate_fighter *f, struct task *chao,
                          int side, const NJS_POINT3 *position);
/* keep a standing fighter on its spot, facing the other way's side */
void karate_fighter_hold(struct karate_fighter *f);
void karate_match_start(struct karate_match *m);
/* a frame of the match */
void karate_match_step(struct karate_match *m);

#endif
