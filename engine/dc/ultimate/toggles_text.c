/* English fallback in all five menu languages. TRANSLATE: j, f, s, g.
 * Text is drawn with the game's font, not a debug renderer. */
#include "engine/dc/ultimate/toggles_page.h"
static const char *labels[TOGGLE_COUNT] = {
    "Omochao hints",  "Text speed",       "All upgrades",      "All stages",
    "Lives",          "Total time",       "Quick restart",     "Costume",
    "Treasure radar", "Chao life",        "Chao growth",       "Chao lifespan",
    "Super form",     "Character select", "Light dash button", "Mech speed",
    "Full story"};
static const char *help[TOGGLE_COUNT] = {
    "\aTurn off Omochao's hints in the stages.",
    "\aMessage pages turn twice as fast.",
    "\aStart with every upgrade.",
    "\aOpen every stage and mission.",
    "\aInfinite lives, or hide the counter too.",
    "\aShow the story's running total.",
    "\aHold L and R and press Start to restart.",
    "\aWear a costume in single player.",
    "\aFollow every emerald piece at once.",
    "\aChoose whether Chao die or are reborn.",
    "\aChao gain skills and grow up faster.",
    "\aAdult Chao live longer.",
    "\aPress Up at 50 rings as Sonic or Shadow.",
    "\aY on the mission list changes the character.",
    "\aX light-dashes; B keeps your other actions.",
    "\aWalkers run like E-102 Gamma; FULL jumps too.",
    "\aHero, Dark and Last story as one run."};
static const char *words[TOGGLE_COUNT][3] = {{"ON", "OFF", 0},
                                             {"NORMAL", "FAST", 0},
                                             {"OFF", "ON", 0},
                                             {"OFF", "ON", 0},
                                             {"NORMAL", "INFINITE", "HIDDEN"},
                                             {"OFF", "ON", 0},
                                             {"OFF", "ON", 0},
                                             {"OFF", "ALT", "BATTLE"},
                                             {"ORIGINAL", "ALL PIECES", 0},
                                             {"NORMAL", "REBORN", "NEVER DIE"},
                                             {"x1", "x2", "x4"},
                                             {"x1", "x2", "x4"},
                                             {"OFF", "ON", "STAGE MUSIC"},
                                             {"OFF", "ON", 0},
                                             {"OFF", "ON", 0},
                                             {"NORMAL", "GROUND", "FULL"},
                                             {"OFF", "ON", 0}};
const char *ultimate_toggle_label(enum ultimate_toggle t)
{
    return labels[t];
}
const char *ultimate_toggle_help(enum ultimate_toggle t)
{
    return help[t];
}
const char *ultimate_toggle_word(enum ultimate_toggle t, int value)
{
    return words[t][value];
}
