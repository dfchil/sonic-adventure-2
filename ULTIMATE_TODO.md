# Ultimate: open items, misses and doubts

Running list of what is not done, not verified, or done on a guess. Each
item: what, why it is open, where to look. Closed items move to ULTIMATE.md.

## Goal: finish everything (set 2026-11-29)

Every item below closed, in this order (cheapest and most-blocking first).
Each step is done when it builds (release disc), its tests pass, and it is
seen working in Flycast where it shows on screen; then it moves to
ULTIMATE.md. Tick here as they close.

1. [x] On-screen checks (ULTIMATE.md, "Seen in Flycast", "menu theme
       pictures"); a Chao planting a Battle seed and buying a theme stay
       unseen (see below).
2. [x] Per-bite growth and life: compare fn_59_50800 with feed_chao, fix.
3. [x] Settle the questionable choices that the code can answer (Strong
       and Tasty rows, how the original draws shine).
4. [x] Chao visuals: wool hats hiding the emotion ball, Battle's face
       tables, costume colouring.
5. [x] Stadium: Omochao, the welcome speech, objects, button animations.
6. [x] Menu theme backgrounds (BG_<theme>).
7. [~] Step 10, 2P: 13 of Battle's 14 stages play as variants through the
       versus select's random games (ULTIMATE.md). Left: 53;
       Battle's 2P menu's options, Chao and kart categories (its
       stage select is in: ULTIMATE.md),
       the Dark Chao Walker DWALK (SONIC1, SHADOW1, EWALK2 are in; Battle's
       hidden karts are in, a finish and 2P unseen); the 2P
       options TIME LIMIT and AUTO HANDICAP (NUMBER OF BATTLES is in).
8. [ ] Karate: 2P, the Memory Card page, online.
9. [ ] Milestone 11: online for Karate, races, 2P battle, kart.
10. [ ] Milestone 12 polish; disc space and the music re-encode.
11. [ ] Final: release disc built, tests relevant pass, docs current.

## Not done

- **Karate:** the Memory Card page and online play (2P Interleague tested 2026-11-30).
- **Step 10, 2P additions:** 53 Cosmic Wall 2P (no land table
  found in stg53D: no table, no entry array, no landtx name in the module;
  landtx53.prs is on the disc), the tasks Battle's modules add, Battle's 2P menu's options page and
  its Chao and kart categories, the costumes, the boss stages. GD directory room: 2100
  entries, ~160 left.
- **Disc space:** dropping the Japanese voices is optional now that the
  track grows. The music re-encode is not done, because ffmpeg's ADX
  encoder drops loop points.

## Done but not verified

- **Planting Battle's seeds by a Chao**: not tested in play. Battle's trees
  grow, drop their fruit and frame their crowns (seen); shaking by the
  player was not done (the fruit dropped by itself, past 1.9).
- **Menu themes:** buying a theme at the market is checked in the code
  only. Battle's theme menu colours were not compared.
- **Karate fight rules:** Battle's constants are used. The AI and timing
  have not been compared frame for frame against Battle.
- **Chao visuals:** types 23..25 (Tails, Knuckles, Amy Chao) are not
  ported (unreachable in Battle's play); Battle's shine on eggs isn't drawn
  (kinds 27 to 53 show without it).
- **The square tree's grown trunk** has 2 more vertices than its sapling.
  The blend reads the sapling's count, as Battle's does, so this should be
  harmless.

## Questionable choices (made on a guess)

- **Maria's theme** is stocked by emblems alone (180). Battle also needs a
  Game Boy Advance plugged in, which the Dreamcast can't have.

- **Delivered fruit start 6 units higher** (market.c FRUIT_LIFT), because
  fruit.c's 20-step drop has no ground check, as in the original.
- **Tone rides in the colour byte's bit 7**, so colour and tone are
  inherited together; Battle passes them apart. A save with these bits,
  or with jewel values 17..32, would break in the original game.
- **Rival Chao in Karate** copy the player's record as their base, then
  take Battle's whole look row (fixed 2026-11-28: they had read the eye
  as the colour). The look rows' eighth part byte is taken as empty.

## Test-harness flakes

- The online connection sometimes stalls at "Connecting to the server"
  (seen twice on 2026-11-28); a rerun passes.
- The test driver sometimes drops A or DOWN presses, so routes retry.

## Ultimate toggles framework (2026-11-30)

- Storage, page controller/text, DC options renderer, room event 9 and stage
  lifecycle hooks implemented. Feature consumers (simple, hunt/Chao,
  player, super form, loading tips/interview) remain their own handoffs;
  the framework's menu choices alone do not implement those features.
- ULTSTAGE/UOV1 blob build/loading/unloading is deferred. No stage-blob
  feature may be treated as available until its loader and failure path land.
- Translate the new English labels/help into Japanese, French, Spanish and
  German. The fallback uses the game's own font.
- Flycast/hardware validation still needed: page layout/scroll/fades and
  PAL wheel spacing, VMU cold boot and stock-save import, two-console host
  overrides, stage retries, then heap measurements and twenty-entry leak
  test when ULTSTAGE exists. Compilation is not runtime validation.
- Leaderboards: done, uploads skip tainted bests by ultimate_tainted(kind,
  index) (ULTIMATE.md, Leaderboards). To see in Flycast: a page of rows from
  the server, My Score, the pause menu's row, an upload after a new best.
- AO: event 0x0009 is documented in PROTOCOL.md (done). No server relay change needed. KOSNet clear event 0x0005
  needs a taint flag if that upload path is added.
- Simple toggles (ids 0..7): online rooms don't carry TOGGLE_COSTUME's
  look, so other consoles draw a 1P costume wearer plainly. Flycast checks
  still due (ULTIMATE.md, The simple toggles).
- Super form (id 12, ULTIMATE.md "Super form"): not yet seen in Flycast.
  Measure the heap (readout MEMORY page) on City Escape as Sonic and on
  Radical Highway as Shadow with the form on, and on the biggest stage
  overlay; tune SUPER_HEAP_RESERVE and super_tuning. Open phase 2: the
  super quills' jiggle and head look (they stay on the normal model's
  nodes), the light dash's blue afterimage, Final Hazard's aura
  (SSONEFFTEX), speed lines, a transform sound, no modifier shadow while
  super (sonic_shadows tests the body slot). A super player stays super
  through a pause-menu restart until its rings (restored) run out. j/f/s/g
  text to translate.
- Player toggles (ids 13..16, ULTIMATE.md "The player toggles"): not yet
  seen in Flycast (route in ~/.local/state/sa2-ultimate/agents/
  claude_player_report.md). Character select's other looks draw their
  base's icon tinted; the versus select's real alt icons (ALT_ICON_CELL)
  need its texlist in the stage map (VRAM to measure). Alts in 1P may meet
  objects 2P never showed them: fix per finding or drop that alt from that
  stage. Fast mechs FULL may overshoot the hover gaps (Eternal Engine,
  Cosmic Wall). j/f/s/g text to translate.
