# SA2 Ultimate Edition: the goal

One Dreamcast disc of Sonic Adventure 2 (JP HDR-0165 v1.008, this repo's
port) that holds everything the Dreamcast release has, everything Sonic
Adventure 2: Battle (GameCube) and SA2 PC (2012, with the Battle DLC) added,
and online play (PORTS.md#online, ~/Documents/adventure-online). It boots and
plays on a real Dreamcast and in Flycast. All changes sit on the NONMATCHING
side, so the matching build stays byte-identical.

## Decisions (owner)

- Gardens: the Dreamcast Hero, Dark and Neutral gardens stay.
- Everything else Chao takes Battle's remake: Kindergarten, lobby,
  entrance, race, Stadium, Karate, Black Market, transporter.
- Emblems: Battle's split, 180 in all, until later features add more.
  Green Hill opens at exactly 180 (src/save/save.c:1347); the stage map
  already offers it single-player (modules/advertise/stage_map.c:280).
- Dreamcast features stay: HOME PAGE, download events and costumes,
  VMU Chao Adventure 2 (the link in place of the GBA), Intelligence and Luck.
- Visuals are official only: from the Dreamcast disc, or the owner's SA2 PC
  install (~/.local/share/Steam/steamapps/common/Sonic Adventure 2), which
  holds the Battle content. Never committed; taken at build time.
- Online play reaches every mode where two players make sense: stages,
  story, Chao World, Karate, races, 2P battle.

## Where the Battle content is

The PC install's Chao areas are GameCube relocatable modules (big-endian
PowerPC code and data; ChaoStg*.prs, PRS-compressed REL, module ids 0x47+)
with GameCube textures (GVM) and models (GC Ninja). So each remake is:
1. textures: GVR to PVR (tools, below);
2. models: GC Ninja to Dreamcast chunk models;
3. logic: the REL's PowerPC translated to C against this repo's engine,
   checked against SADX's GameCube-era Chao code
   (~/Work/sadx-decomp/SonicAdventure/sonic/src/Chao) where they share it.

### Findings

As of 2026-11-27.

- `tools/battle/gvm.py` converts GVM to PVM: all 94 of the PC install's
  Chao texture archives convert; Kindergarten round-trips and matches the
  DC disc's own textures (Battle kept the building's textures).
- `tools/battle/rel.py` reads the modules. Code sizes (PowerPC .text):
  ChaoMain 0x5927c (the whole Battle Chao system), Karate 0x14b4c,
  Kindergarten 0x13e7c, Entrance 0xf94c, Odekake (Black Market and
  transporter) 0x9604, Stadium 0x1d80, Lobby 0x19e0.
- Every module imports from module 0, the GameCube main.dol, which the PC
  install lacks. Names come from the GameCube decomp
  github.com/roeming/SA2B (cloned to ~/Work/SA2B, US GSNE8P), which has
  symbols for main.dol and each module (mostly unnamed so far: ChaoMain has
  520 named of 20257).
- The PC modules are not byte-identical to GSNE8P's. Kindergarten and
  Odekake keep GSNE8P's code layout (same .text end, prolog and epilog), so
  its symbols apply to them. ChaoMain and Karate differ (prolog 0x4d4f8 vs
  0x28a74 in ChaoMain): those need the owner's own SA2B disc, or the PC
  modules mapped on their own.
- The DC repo has the Dreamcast Chao areas decompiled (modules/chao*), the
  reference for what each Battle function replaces.
- The owner's GameCube disc is the Japanese Battle, GSBJ8P
  (~/Downloads/Sonic Adventure 2 - Battle (Japan) ...ciso). Its Chao modules
  are byte-identical to the PC install's (ChaoMain 81eff698...), so the PC
  files and the disc agree, and the disc adds the main.dol they import from.
- `tools/battle/gcdisc.py` reads the disc (CISO or ISO). The disc's
  main.dol and Chao modules are in ~/.local/state/sa2-ultimate/gsbj8p
  (never committed), split by decomp-toolkit 1.8.3 (`dtk dol config`,
  `dtk dol split`; ../tools/dtk) into per-function assembly with every
  cross-module call resolved: split/<module>/asm.
- References: github.com/roeming/SA2B (US decomp, symbols to carry over by
  signature) and github.com/sonsegajp/Sonic-Adventure-2-Battle-Recompiled
  (US static recompilation to C++; PolyForm Noncommercial: read for
  understanding, copy nothing).

### Method

Battle's Chao code is a port of the Dreamcast Chao code this repo has
decompiled. For each Battle function: find its Dreamcast counterpart
(strings, constants, call graph), port what Battle changed into the
Dreamcast C on the NONMATCHING side, and write the functions Battle added
(Karate, Stadium, Black Market, stats display, naming) as new C in the
repo's style. Battle's data (models, motions, textures, text) is converted
to Dreamcast formats at build time from the owner's disc.

### Reading Battle's code

1. `python3 -I tools/battle/image.py ~/.local/state/sa2-ultimate/gsbj8p
   ~/.local/state/sa2-ultimate/ghidra`: one 32 MB image at 0x80000000 of
   the disc's main.dol and every Chao module, each linked at its own base
   (ChaoMain 0x80800000, Kinder 0x80e70000, Karate 0x80db0000, ...) with all
   relocations applied, and symbols.txt from decomp-toolkit's labels.
2. Ghidra 12.1 (/opt/ghidra), project ~/Work/sa2u-ghidra (Ghidra refuses
   paths with a dot), imported once with
   tools/battle/ghidra/BattleSymbols.java (names, functions, r2 0x803B6120,
   r13 0x803B4EC0).
3. `analyzeHeadless ~/Work/sa2u-ghidra battle -process image.bin
   -noanalysis -readOnly -scriptPath tools/battle/ghidra -postScript
   BattleDecompile.java OUT fn_73_8D14 ...` writes OUT/<fn>.c.
4. `tools/battle/xref.py SPLIT MODULE '"string"'` walks references up from
   a string or symbol, through data tables, to the code.
Battle's own text (MsgAl*) names what each message index says, so a
decompiled state machine reads against its dialogue.

### Step 1: pairing (tools/battle/pair.py)

`python3 -I tools/battle/pair.py ~/.local/state/sa2-ultimate/gsbj8p/split
~/.local/state/sa2-ultimate/pairs.tsv` pairs Battle functions with the
port's own (build/dc/images ELFs, engine/ excluded) by referenced strings,
rarity-weighted float and integer constants, callee/caller alignment,
mapped globals, and order-free neighbour sets (the two compilers inline
differently). 2026-11-27, share of each module's code paired:

| module | paired | meaning |
|---|---|---|
| ChaoMain | 34% | the rest: Battle's changes, inlined helpers, and new systems |
| ChaoStgEntrance | 74% | mostly the DC entrance |
| ChaoStgLobby | 67% | mostly the DC lobby |
| ChaoStgRace | 58% | mostly the DC race |
| ChaoStgKinder | 19% | largely rebuilt in Battle |
| ChaoStgKarate, Stadium, Odekake | 0-9% | new in Battle |
| main (main.dol) | 33% | engine and libraries |

An unpaired Battle function is new, changed beyond its features, or a
helper the DC compiler inlined: each area's port reads pairs.tsv first.

### Step 2: models (tools/battle/gjmodel.py)

`python3 -I tools/battle/gjmodel.py MODULE SECTION:OFFSET NAME OUTDIR`
writes a node tree as the port's model .inc files (vertices, polygons,
model, object) plus NAME.c declarations. Battle stores two kinds:
- chunk models, big-endian (every ChaoMain object, the lobby, the race
  objects): copied chunk by chunk, colours' halves swapped. The jack box's
  node 5 comes out identical to the DC disc's, texture id aside (Battle's
  texlists number differently). Existing objects keep the DC art (owner's
  rule); this path serves objects new in Battle.
- GJ (GameCube Ninja) models: the environments (Kindergarten 241 objects,
  gardens, Karate 27, Stadium 8, race courses). Converted to VN/VND vertex
  chunks and UVN strips with material, texture, blend and strip flags.
  All 27 Karate models pass index and bounds checks (8691 triangles) and
  render as the arena's hall.
Still to add as areas need them: land tables (collision) and motions.

### Step 3: Battle's Chao records (engine/dc/ultimate/battle_save.h)

Battle's per-Chao record is the Dreamcast one plus Karate (its
AL_KNOWLEDGE_BTL behaviour likes already fill the DC profile's 120 bytes
at 0x308). The port keeps the DC file and adds:
- each Chao's Karate record (rank, level, tournament, battles, wins,
  losses, draws) in its record's unused tail at 0x3b4;
- a versioned block after the Chao records ("BLT1"): Karate tournaments
  cleared, Black Market goods on sale and bought, and each garden's kept
  items (Battle keeps fruit, seeds, hats, toys and eggs between visits).
A DC-written file loads with the block empty; the DC game reads the port's
file as its own. Tested: tests/chao/save_file.c (both sizes, round trip),
and in Flycast a marker in the block survives quitting Chao World and a
cold boot (read back from the VMU).

### Step 4: the Kindergarten, as Battle has it

From Battle's own text on the owner's disc (MsgAlKinder*_e, MsgAlItem_e,
MsgAlWarn_e; ~/.local/state/sa2-ultimate/gsbj8p/msg), its rooms are the
Principal's Office, Health Center, Classroom, Black Market, Fortune-Telling
House, Exit and a Bulletin Board. Against the Dreamcast's (modules/chaostgkinder:
house, corridor, classroom, health center, library, principal, and the
online black market, connection and account rooms):
- Fortune-Telling House: new in Battle (no FO textures on the DC disc).
  A lucky name from MsgAlKinderFoName (Battle's Chao-name encoding), or the
  player's own. New map and textures from Battle (owner's rule).
- Health Center: Battle's medical chart (type, personality, likes, times
  transformed, abilities, Karate rank and record, race record, feelings
  for each character). The DC doctor and room stay.
- Black Market: ring-paid buy and sell, rarer stock with more emblems, an
  inventory with a limit, a cap on garden items; Battle's interior. Its 45
  textures match the DC disc's pixel for pixel, so the interior differs in
  geometry and objects only. (Step 6.)
- Bulletin Board: Battle's messages; the DC's online services stay where
  they are.
- Classroom and Principal: as the DC has them.
Items (MsgAlItem): coloured and shiny eggs, seeds, fruits, hats (stump,
pacifier, paper bag, wool hat, bucket, watermelon, can, box, flower pot,
apple, mushroom, mint candy, grapes) and the Omochao, Amy and Maria themes.

### Step 4 progress (2026-11-27)

Built:
- tools/disc_add.py adds new files to the built disc (free runs from gdi
  map, the directory relocated when it outgrows its sectors, path tables,
  '.' and subdirectories' '..' updated, EDC/ECC resealed, read back by
  gdi). make dc-disc BATTLE=<GSBJ8P image> runs tools/battle/assets.py and
  adds its files: Battle's Kindergarten text (MsgAlKinder{Fo,FoName,Bl,He,
  Co,Pr}, MsgAlItem, MsgAlWarn; string tables swapped to little-endian) in
  the DC's five languages, and the Fortune-Telling House textures.
- tools/battle/landblob.py: a Battle land as a relocatable blob ('ULB1':
  size, root, relocations; pointers as offsets) laid out as the port's
  land_table/land_entry/NJS_CNK_OBJECT/NJS_CNK_MODEL/NJS_TEXLIST. Checked
  by walking it back (fortune: 17 entries, 48 textures, 94 KB).
  tools/battle/gjland.py writes the same land as C (compiles clean, -Werror).
Found:
- Battle's Kindergarten is a remade map: its corridor's doors move
  (lbl_73_rodata_1024, 0x1c a door: room, entrance, model, x, y, z, yaw):
  principal (0,88.3), health (-57,67.6), classroom (57,67.6), black market
  (78.2,-24.5), fortune house (-87,15.3), house (0,-24). The DC corridor has
  house, classroom, health (87,15.3) and principal (-87,15.3).
- Battle's room ids keep the DC's (0 house, 1 corridor, 2 black market,
  3 classroom, 4 health, 6 principal) and give 8 to the fortune house
  (DC: KINDER_CONNECT); it drops the library and playground. Dispatcher
  fn_73_79C; inits fortune fn_73_8C04 (dialogue fn_73_8D14), black market
  fn_73_A40, health fn_73_B1C8, classroom fn_73_4CA4, corridor fn_73_8170,
  house fn_73_DC14, principal fn_73_FEFC.
- Lands (ChaoStgKinder .data): fortune B5490, black market B4C90, health
  B56F0, principal B6070, classroom B4F90, corridor B5250, house B5E30;
  together ~620 KB, more than the module's ~420 KB of headroom
  (build/dc/memory/chaostgkinder.txt), hence the blobs, loaded per room
  with loader_read_prs_alloc into the heap.
- The fortune dialogue's message numbers are MsgAlKinderFo's lines; names
  come from MsgAlKinderFoName (rand over the list), or the player's own.
Done since: engine/dc/ultimate/land_blob.c (in 1st_read: load, check,
relocate, free); assets.py makes every room's blob (BT_KINDER_xx_LAND.PRS,
collision entries as basic models, Battle's drawn count kept: drawn
entries lead in every room) and texture archive (AL_BT_KINDER_xx_TEX.PRS),
and tools/battle/objblob.py the new doors with their motions
(BT_KINDER_DOORS.PRS: Black Market, Fortune House; Battle's door table
lbl_73_rodata_3668 holds 9, the DC's 8 with 2, 5 and 7 empty). The rooms'
cameras match the DC's entrance table (classroom (0,10,45), health
(0,6,16), black market (0,7,8) = DC entrance 9, which no DC room used).
Next:
1. (done) land blobs.
2. Per-room entrance and camera data from Battle's inits (house's table at
   lbl_73_rodata_2B00, the corridor's at FD0, fn_73_A260's camera for the
   menu rooms), extracted by a spec in tools/battle.
3. rooms.c (NONMATCHING): Battle's rooms, doors and entrances where the
   blobs are on the disc, the DC's otherwise; KINDER_FORTUNE as its own id.
4. The fortune house's dialogue (fn_73_8D14) on the DC kinder dialog, its
   yes/no and the soft keyboard; the Black Market (step 6) and the health
   chart (step 5) follow on the same rooms.

### Step 4: running (2026-11-28)

In Flycast, from a disc made with BATTLE=: the Kindergarten loads Battle's
map. The corridor draws Battle's land, carpet and doors (all seven doors
Battle's models, from Battle's object textures, at Battle's places and
yaws; screenshots in ~/Pictures/Screenshots/sa2-ultimate-*). The Fortune
House's door opens on Battle's Fortune-Telling House, whose talk runs on
the Dreamcast dialog in Battle's words, wrapped to the Dreamcast's lines,
and returns to the corridor at Battle's entrance; the door's caption is
Battle's "Fortune-Telling House".
Fixed on the way: converted textures took global index 0, and the texture
cache folded them into one (now 0xb70000 + archive * 0x100 + index).
Battle never shows the fortune teller (her chair stands empty there too);
the room's lit candelabra (fn_73_AE70) is drawn. A carried Chao gets a
lucky name: run with a Chao record in Flycast, it took "Chapon" (#HAPON in
the Chao names' code) and the talk said so. Text wraps at 40 columns, an
overflowing space becoming the break.
Battle's own name entry runs (engine/dc/ultimate/kinder_naming.c, from
fn_73_95E8's input and fn_73_9B88's draw): its window from Battle's
AL_BT_KINDER_AD_TEX, its layout from the disc (BT_KINDER_NAMING.PRS: the
Chao alphabet's 15x16 grid and the sprite lists), the letters in the
Dreamcast's Chao font, the key under the cursor drawn larger, the name in
its field by the Kindergarten's own label (the Chao font draws white on
Battle's white field, and quad tints don't take on it). The talk follows
fn_73_8D14's order: lucky name, "Really?", "a different name?", "name it
yourself?", the entry, "Do you like the name?", a wish, goodbye. In
Flycast a typed "SONIC" reached the Chao's record. The bulletin board
stays the Dreamcast's (its online services). The other rooms keep the
Dreamcast's figures (doctor, principal) on Battle's lands.

### Step 5: the stats window, and Battle's levels under it

Battle's window is ParamFukidasiExecutor (fn_59_46A44, its step
fn_59_47350, draws fn_59_46BE8/46BCC): a balloon over a Chao the player
picks up in a garden (fn_59_614C: the Chao turns held, flag 0x8000;
fn_59_469D8: areas 1 to 3 only). It shows each skill's level (Lev, +0x30
of Battle's CHAO_PARAM_GC) and points (Skill, +0x38). (AL_ChaoParamWindow
is the transporter's and the race entrance's menu panel, fn_59_23E08.)
The Dreamcast has points only. Battle's levels (SADX's AL_ParameterGrow,
the same code): a skill's Exp gains a table's amount for each animal,
drive or fruit; at 100 it levels (to 99) and its points rise by
3 * Abl + rand(0..5) + 11 (to 4000). Battle's tables, from the disc:
animals lbl_59_rodata_6890 (25 rows of mood, belly, exp[8], s16), fruit
lbl_59_rodata_6A84 (24 rows). Battle's skill order is swim, fly, run,
power, stamina, luck, intelligence; the Dreamcast's swim, fly, run,
power, luck, intelligence, stamina.
Done: engine/dc/ultimate/chao_growth.c (Battle's growth; each Chao's
exp, grade and level, 7 each, after its Karate record; a Dreamcast Chao's
grade is its expressed allele, best_stats / skill_step, 0 to 4, as
Battle's; animals and drives grow through it in place of the Dreamcast's
points where BT_CHAO_GROW.PRS is on the disc). Fruit: a quarter of
Battle's row a bite, the remainder on the last (SADX's divide and finish),
in place of the Dreamcast's stamina, Chao-fruit and Smart-fruit points.
Battle's fruit rows: 0 to 2 the Chao, Hero and Dark gardens' fruit, 3
Strong, 4 Tasty, 5 Hero, 6 Dark, 7 Round, 8 Triangle, 9 Square, 10 Heart,
11 Chao (50 to five skills), 12 Smart (50 intelligence), 13 to 19 the
colour fruit, 20 and 21 mushrooms (luck), 22 and 23 the last two. The
Dreamcast's trees' fruit take their gardens' rows; its Active and Calm
fruit take Strong's and Tasty's (an assumption: Battle has neither).
The balloon: done (engine/dc/ultimate/chao_balloon.c; tested in
Flycast: it opens over a Chao picked up in the Neutral Garden, its rows
count to a raised level one cell each 20 frames, and it moves aside where
the Chao goes under it; ~/Pictures/Screenshots/sa2-ultimate-stats-balloon*.png).
Its quads each need their own njQuadTextureStart/End, the gauges' polygons
coming between them. Left out: Battle's level-up gauge tick (0x4006,
Battle's sound bank; the Dreamcast's cursor sound stands in) and the
Chao's name at the balloon's top (fn_59_44D90; the Dreamcast already
shows the name of a held Chao). Its design: states open (scale up to 5 frames), show 180
frames, close; five skills, each the level's two digits, the points, the
exp gauge (exp+5)/10 and a points gauge, drawn with Battle's sprite
descriptors (0x24 bytes: uv mode, width, height, u0, v0, u1, v1, a pointer
to a texlist pointer, texture number; fn_59_F14/fn_59_AFC), digits at
lbl_59_data_2ABB20 (+0x24 each, 0 to 9), skill icons from +13. They draw
from lbl_59_data_3435A8, which ChaoMain fills from AL_TEX_COMMON (Battle
only; shipped as AL_BT_TEX_COMMON.PRS).
Plan was: each Chao's Exp, Abl and Lev (8 each) beside its Karate record in
the record's tail (36 of 52 bytes), reached through chao_work.save; the
growth beside the Dreamcast's own where an animal, drive or fruit is
taken; a Dreamcast Chao starts at level 0 with its points as they are; the
balloon from Battle's draw with Battle's art.

### Step 6: the Black Market (2026-11-28)

Battle's shop is fn_73_B50 (ChaoStgKinder): Shopping, Sell items, Back
(MsgAlKinderBl 6, 8, 11). Its catalogue is BlackMarketItemAttributes
(ChaoMain lbl_59_rodata_2CB8: by category, 16 bytes an item: buy, sell,
emblems needed, MsgAlItem name and description): eggs (1, 69: 1 to 13
the colors, 27 to 39 shiny), fruit (3, 24), seeds (7, 7), hats (9, 85),
menu themes (16, 3). Its stock (fn_73_2D14) restocks 10800 to 25200
frames on: an egg of each tier the emblems open (lbl_73_rodata_990, one of
three colors by the save, shiny 3 in 10 past the tier's second mark), 1 to
5 of them; Hero, Dark, Heart and Chao fruit at 70, 70, 50, 50 percent; two
of Round, Triangle and Square fruit; the Strong seed, a Tasty, Hero or
Dark seed 7 in 10, two of the Round, Triangle and Square seeds; five hats
the emblems open; the mushroom 7 in 10; themes 1 in 10.

Done: engine/dc/ultimate/market.c (catalogue BT_MARKET_ITEMS.PRS, rules
BT_MARKET_STOCK.PRS, the stock, the inventory in the Battle block's
reserved bytes, 24 items; delivery beside the player as a garden opens),
kinder_market.c (the room, in the Dreamcast Kindergarten's panels and
buttons with Battle's words and MsgAlItem's names), ring_bank.c (Battle's
ring bank: each cleared stage's rings, in the main save's unused unk_2c).
Tested in Flycast: the shop greets, lists the stock with prices, a Hero
fruit bought takes 120 of 5000 rings, the next garden receives the
purchases (a fruit and eggs), and a bought Red egg hatches a red Chao.
Screenshots: ~/Pictures/Screenshots/sa2-ultimate-black-market*.png and
sa2-ultimate-market-red-egg-chao.png.

Open:
- Battle's flat monotone Chao: a bought colored egg's Chao takes the
  color on the Dreamcast's plain jewel body (texture 13 to its jewel 9),
  which looks jeweled. Battle's monotone body textures to port.
- Goods with no Dreamcast object stay off the shelves: Battle's 13 hats
  (models to convert, and wearing them), its Strong, Tasty, Round,
  Triangle and Square trees (seeds), the mushrooms, mint candy and grapes,
  and the menu themes.
- Sell (done 2026-11-28): leaving a garden holding a fruit, seed or hat
  now carries it along (chao_change_area, NONMATCHING: market_carry, as
  Battle's lbl_59_bss_1D4FC); the Black Market's Sell items offers the
  catalogue's sell price ("I will buy it with %d rings."), A sells it into
  the ring bank, B keeps it ("You don't want to trade it?"), an item with
  no price gets "I can't buy it from you."; an unsold item comes back in
  the next garden. Tested in Flycast with a carried Hero fruit: the ring
  bank went 5000 to 5040. Battle's prices for the Dreamcast's own kinds:
  fruit by the fruit map, the hero and dark seeds, the pumpkin and skull
  as Battle's hats 1 and 2, the shell as its egg shell 16.
- Battle's shop list window (fn_73_1312C) and its BM shopkeeper's lines'
  voices are not used; the Dreamcast's panels stand in.

### Step 7: the Stadium (2026-11-28)

Battle's ChaoStgStadium is a hub on its own cave map: AL_CaveMenuMaster
(fn_70_DB4, fn_70_EF0) offers CHAO RACE (to the race entrance, area 5),
CHAO KARATE (area 10) and BACK (area 1, the Neutral Garden, whose cave
leads in). The Dreamcast's Neutral Garden cave leads to its race entrance,
so engine/dc/ultimate/stadium.c fronts the entrance module: entering from a
garden opens the Stadium (BT_STADIUM_LAND.PRS on AL_BT_STADIUM_TEX, Battle's
fixed camera at (0, 5, 28) and light, the cave menu from
BT_STADIUM_MENU.PRS's sprites on AL_BT_CAVE_MENU_E/J, music CHAO_L_M.ADX,
which the Dreamcast already has). Race reopens the area as the Dreamcast's
own entrance; Back returns to the Neutral Garden. Tested in Flycast: the
cave and menu render as Battle's; Race reaches the race entry; Back
returns to the garden by the cave
(~/Pictures/Screenshots/sa2-ultimate-chao-stadium.png).

Finished 2026-11-29. The Omochao and "the objects" are one thing:
fn_70_1CC4's CaveOmochaoExec, an object (lbl_70_data_2570) playing its
motion (2DB0, frames 0 to 8 at 0.05) at (0, 0, 3) on AL_TEX_STADIUM_OBJ
(al_omo01..06, three lamps): BT_STADIUM_OMOCHAO.PRS and
AL_BT_STADIUM_OBJ_TEX.PRS, drawn by stadium.c. The welcome is the title
bar: fn_59_3D6E0 loads msgChaoStadium_<lang>.bin, which neither Battle's
disc nor the PC install has, so Battle shows no speech either. The menu
runs Battle's button steps (fn_70_0, fn_70_758, fn_70_11D8): after 20
frames each bar grows (the event buttons' 13 pieces one a frame, the exit
16 a frame to 112, the title 32 to 432), then its label fades in at 0.05;
the selected exit's label pulses (1 + 0.1 sin, squashed as much); chosen,
all hold 30 frames, fade at 0.08 and shrink 20 a frame (the pieces one),
and only then does the area change. Seen in Flycast
(~/Pictures/Screenshots/sa2-ultimate-stadium-omochao.png, -opening.png):
the bars grow before the labels, the Omochao plays, Back closes the menu
and returns to the garden.

Found on the way: tools/battle/gvm.py read a GVM's entry flags from the
high byte where they sit in the low one (0x0109, 0x0509: 12 of the PC's
archives, al_tex_stadium_obj among them), giving its entries numbers like
12338, which the PVM loader refuses; it reads the low byte now, and
write_pvm numbers textures in order where the GVM's aren't 0 to n-1.
ultimate_land_load wanted a whole land_table past a blob's root; an
object blob's root is smaller, so ultimate_blob_load takes the root's
size.

### Step 8: Karate, Battle's code mapped (2026-11-28)

ChaoStgKarate (fn_71_*, base 0x80db0000; all 209 functions decompiled to
~/.local/state/sa2-ultimate/c/karate). Prolog fn_71_30C: land
lbl_71_data_67D34, textures (al_stg_karate_tex, al_karate_obj_tex, the
language's al_karate_adv_tex with MsgChaoKarateName), light from (0, 1, 0),
back color 0xff3333ff, msgChaoKarate. KarateMainExec fn_71_60E4 (made by
fn_71_3E3C) runs by state:
- 2 fn_71_400C: c_btl_sl.adx, panels; to 3 (or 6 when come from 2P);
- 3 fn_71_40D8: mode menu, Tournament / Interleague (2P) / Quit (to 15);
- 4 fn_71_4840: Chao select (ChaoMain's chooser fn_59_20BB4/20F84/20E5C);
  a Chao whose karate rank (+0x10a) is 15 or more opens Super;
- 5 fn_71_4454: level, Beginner / Standard / Expert / Super;
- 6 fn_71_4AC0: 2P, both players choose (fn_59_20E5C(0) and (1));
- 7 fn_71_4D7C, 8 fn_71_4EE8: start; 9 fn_71_5020: the match's setup;
- 10 fn_71_53D8, 11 fn_71_54A4: the match and its result (fn_71_F4CC the
  winner; a 1P win moves the round on, to 5);
- 12 fn_71_5974, 13 fn_71_5F28, 14 fn_71_5D48: results, prizes, emblem;
- 15: back to the Neutral Garden (fn_59_4C884(1)).
Fighters: fn_71_11038(record or opponent row, position, yaw, side,
is_record) makes KarateChaoExec (fn_71_10E0C). Its stats from the Chao's
skill points (fn_59_453B8(chao, skill)), lbl_71_data_167E0's constants:
HP = 1000 + stamina; 1000 + swim; 1000 + fly; (1000 + 1.5 run) / 1000;
1200 + power; intelligence; luck; 1000 + swim / 2 - power / 3. An
opponent's points are jittered by 1 + (0.05 - 0.1 rand). Opponents:
lbl_71_data_1008, 10-byte rows (1 strength, its points' row of
lbl_71_data_1118, 8 u16 each; 3 name, MsgChaoKarateName; 4 its look,
lbl_71_data_12D8, 0x34 each; 6 and 7 a u16; 8 a rare row to take
instead, at lbl_71_rodata_26C's chance), the round's row
(level * 5 + round + 2).
The fight (KarateChaoExec's states; constants lbl_71_data_167E0 on and
lbl_71_rodata_420 on): a fighter's fields are +0x20 defence (1000 + swim),
+0x24 evasion (1000 + fly), +0x28 speed ((1000 + 1.5 run) / 1000), +0x2c
attack (1200 + power), +0x30 accuracy (1000 + swim / 2 - power / 3), +0x34
intelligence, +0x38 zeal (from 1000), +0x3c HP (+0x44 its most: 1000 +
stamina), +0x40 luck, +0x48 the charge.
- 2 fn_71_FAB8, charging: charge += speed * (1 + 0.15 rand - 0.3) a frame,
  to 400 (to 400 * 0.87 for attack 1600 or more); then 3.
- 3 fn_71_FCC8, attack: a special (motions 4 or 5) at half chance unless
  barred, else 7 or 8 (by attack 1600).
- 4 fn_71_FE9C, the hit: fn_71_EA20(accuracy, target): within 5 (fn_71_13258),
  p = 0.1 + 1.5 accuracy / (accuracy + the target's evasion), at most 1
  (another kind, 5: 0.05 + 0.6 of the ratio). A hit: zeal + 50, to 1000; a
  miss: zeal - (100 + 50 luck / 1000), not below 0. Charge to 0, back to 2.
- 6 fn_71_1010C, struck: damage = the striker's attack (fn_71_EDA4) * (1.1 -
  0.2 rand; 1.3 at times) - defence, at least HP-most * 50 / 1000; HP -=
  damage (0 ends the match), zeal -= damage / 3; the reaction by damage
  (under 300, 300 to 700, more: motions 9, 10, 11; 0x1d-0x1f guarding);
  sound 0 or 2; then charging on at 0.5 the rate.
- 7 fn_71_106F0: zeal at 0 (discouraged); the player cheers with A
  (msgChaoKarate 30, 31).

Step 8 progress (2026-11-28): the Stadium's CHAO KARATE opens Battle's
Karate stage (BT_KARATE_LAND.PRS, its light and back color, Battle's music
C_BTL_GM/WN/LS.ADX) with a 1P Beginner Tournament: the player's first
garden Chao against Battle's rivals (BT_KARATE_RIVALS.PRS: rows, points,
looks; names from MsgChaoKarateName) by the rules above
(engine/dc/ultimate/karate_fight.c, in the Chao module; karate.c hosts it
in the race entrance's overlay). Fighters hold their places and face
each other (the Dreamcast's Chao would wander), A cheers a discouraged
Chao, a win moves the round on, a loss or the fifth win returns to the
Neutral Garden. Tested in Flycast: a full match ran its 90 seconds and the
next round began (~/Pictures/Screenshots/sa2-ultimate-karate-*.png).
Findings: a rival record must start from a real Chao's (a zeroed one wears
penguin parts and reads unset fields); a Chao spawned second has its
palette slot unset until reshaped (CHAO_SHAPE_RESHAPE).
Menus (2026-11-28): engine/dc/ultimate/karate_menu.c draws Battle's
menus from its own cells (lbl_71_data_1980, BT_KARATE_MENU.PRS: 35
NJS_TEXANIMs, the Dreamcast's Ninja layout, drawn with njDrawSprite2D on
AL_BT_KARATE_ADV_E/J) and names Chao in Battle's ASCII font (AL_TEX_COMMON's
ad_22ascii: 23 columns of 22-pixel cells from '!'), with msgChaoKarate's
help lines: SELECT MODE (Tournament, Interleague Game, QUIT), SELECT CHAO
(a garden's Chao, L and R for the garden, the Chao standing on the stage),
SELECT LEVEL (Beginner, Standard, Expert, and Super once the Chao's best
rank is 15); Interleague has both players choose (pad 2 for the second)
and fight one match, each cheering their own. Finished matches return to
the menus; QUIT to the Neutral Garden. Tested in Flycast through the mode,
Chao and level screens into a match (~/Pictures/Screenshots/
sa2-ultimate-karate-menu.png, -chao-select.png, -level.png). Not yet: the
panels' slide-in animations, Battle's chooser's parameter page (the
Defense/Stealth/Speed/Power/Health art) and its Memory Card page.
Interleague, 2026-11-30: tested with both pads (PORT_DEV builds now take
a second pad's buttons through port_inject_b, engine/dc/port.c): 1P picks,
then 2P from the same garden's list less 1P's Chao (build_list), and the
match runs (-karate-interleague.png). It hadn't: a round killed its
fighters (task_kill, done at the frame's end) and spawned the next pair in
the same frame, four Chao bodies at once, and since actor.c destroys a
Chao whose body fails to build (the black Chao fix), both spawns came back
null and Interleague fell back to the menus. karate.c now spawns a round's
fighters a frame later (STAGE_SPAWN), for every round.
HUD (2026-11-28): the match draws Battle's match art (lbl_71_data_CA8,
BT_KARATE_HUD.PRS, 41 cells): each side's name (Battle's font), HP and
Zeal gauges in Battle's frames, the seconds; before a match the round's
caption ('1' to '3' BATTLE, SEMI FINAL, FINAL) and FIGHT while the
fighters stand ready; after it TIME OUT or MATCH OVER, then WIN, LOSE,
DRAW, or GRAND CHAMPION after the final. A cell's own point (cx, cy) is
where njDrawSprite2D puts it. Layout by eye: Battle's own coordinates for
the HUD are still to read (fn_71_7634, 854C, 9D0C, 65C4).
Was still to do: the mode, level and Chao menus (Battle's texanim art,
lbl_71_data_1980 on al_karate_adv_tex, drawn with njDrawSprite2D) and the
race entrance's picker for the Chao; Battle's HUD; the four levels; the
results, rank (+0x10a) and prizes, the emblems; Battle's motions for the
moves; 2P (Interleague, through the picker's VMU drives) and online.

### Step 9: emblems, Battle's split of the 180 (2026-11-28)

Battle's count is main.dol fn_80057C4C (its save_award): 29 stages x 5
missions (145) and the 2 cart stages x 5 (10), as the Dreamcast's; 5 Chao
race emblems (save +0x3224 to 0x3228, set by ChaoStgRace: all 4 Beginner
courses, all 6 Jewel courses, then Challenge all, Dark, Hero), 4 Karate
emblems (+0x3231 to 0x3234, set by fn_71_5D48 when a level's tournament is
won), the 3 kart records, and 13 awards: the Dreamcast's 12 and every
mission of stage 34 (Cannon's Core, the relay's shared records) at rank 5.
145 + 10 + 5 + 4 + 3 + 13 = 180. The Dreamcast's: 145 + 10 + 10 race
emblems (Beginner and its all, Jewel four, six and all, Challenge four,
eight and all, Dark, Hero) + 3 + 12.
Done (NONMATCHING): save_award counts Battle's way (src/save/save.c
ultimate_count_emblems): of the Dreamcast's race emblems only chao_emblems
1, 4, 7, 8, 9 (Battle's five); Karate's four and the thirteenth award in
save_data.unk_2c bytes 5 to 8 and 4 (engine/dc/ultimate/emblems.c; bytes 0
to 3 are the ring bank). Karate sets its level's emblem as its tournament
is won. The all-emblems unlock (Green Hill) comes at 180 as before.
Karate's emblem: a won tournament's new emblem is saved (save_write) and
shown on the Dreamcast's emblem screen, as a race's (Battle's
getEmblemExec): engine/dc/ultimate/karate_emblem.c links a copy of
modules/shared/emblem.c into the entrance overlay (the race and the
stages link their own); tested in Flycast (GRAND CHAMPION, then the
emblem). The congratulations an unlocking emblem (the 180th) starts need
all the game's text, which the overlay has no room for: there Karate's
screen closes as one with nothing to unlock (to check: whether the unlock
then shows elsewhere).
The emblem results screen (modules/advertise/emblem_results.c, under
NONMATCHING): the MINI GAMES page's Chao row shows nine boxes, Battle's
five race emblems then Karate's four; tested in Flycast (TOTAL 1/180 with
the Beginner Karate emblem in the sixth box;
~/Pictures/Screenshots/sa2-ultimate-emblem-results-chao.png). Its label
still reads CHAO RACE (Battle's own art for the row is to check).
Was open: the emblem results screen's Chao page (advertise/emblem_results.c lists the
Dreamcast's ten).

### Step 10: the 2P additions, scope (2026-11-28)

Files on Battle's disc and not the Dreamcast's, outside the Chao world:
stages 46 to 52, 57 to 61, 63 to 66 (STGnnD code, LANDTXnn, OBJTEX_STGnn,
SETnnnn_U and _2P_U layouts, STGnnCAM, lights), 2P layouts for stages 4, 8,
10, 25, 26, 30, 40, 44 (SET00nn_2P_U), alternate costumes (SONIC1MDL/TEX,
SHADOW1MDL/TEX), the Dark Chao Walker (DWALKMDL/MTN/TEX), METAL_2P, a
second Eggman walker (EWALK2), KARTEXMODEL, Battle's 2P music (BTL_CE, HB,
IG, MH, OPNG, PC, RH, SEL, SO, WB, WJ), its 2P menu (BATADVPLAYER,
BATADVPLAYERCHARA, NSW_SELECT). By SA2B's stage numbers (to confirm from
the code): 46 Dry Lagoon 2P, 47 Pyramid Race, 48 Hidden Base 2P, 49 Pool
Quest, 50 Planet Quest, 51 Deck Race, 52 Downtown Race, 57 Metal Harbor 2P,
58 Iron Gate 2P, 59 Death Chamber 2P; 60 on, Battle's boss stages (Big
Foot, Hot Shot, King Boom Boo, the Egg Golems, Biolizard, Final Hazard),
which the Dreamcast keeps under other numbers. The Dreamcast has 53 to 56
(Cosmic Wall, Grind Race, Lost Colony and Eternal Engine 2P) already.
Findings: Battle's sets share the Dreamcast's object numbering (stage
3's 2P layout: the same ids, a few more objects; an id past a stage's list
is skipped). Battle also reworked some 1P layouts (stage 10's: 296 entries
to the Dreamcast's 216). Battle's menu module (advertiseD.rel) keeps the
Dreamcast's ten versus games (3 per pair and Green Hill, at 0x41e68);
its other stage lists (0x48a68 on, pairs of numbers) are to read from its
code. Done: the 'set' asset kind and the eight 2P layouts on the disc
(SET0004/0008/0010/0025/0026/0030/0040/0044_2P_U.BIN), which the
Dreamcast's set_read_stage takes in 2P; reachable once the versus select
offers those stages.
Order: the 2P layouts of stages the Dreamcast has (data only); each new
2P stage on its original's objects with Battle's land (gjland.py), sets,
cameras and textures; the costumes and characters in the 2P menu; the
music.

### Fix: the Battle tail outlives packing (2026-11-28)

garden_pack_chao (modules/chao/residents.c) clears a whole record before
it writes the profile and the gene back, which wiped the Battle tail
(the Karate record at 0x3b4 and Battle's growth after it) each time a Chao
was packed: on leaving a garden, or a Karate round's respawn. Under
NONMATCHING it now keeps the tail. Found by a Flycast tournament whose
record kept only its last match.
Verified in Flycast (a Beginner tournament, each match ended by the
clock): the record reads 5 battles, 5 wins, best rank 4, Karate level 1
(five wins at its level); the Beginner Karate emblem is set
(save_data.unk_2c[5]) and the emblem count, Battle's way, rose to 1 on a
fresh save. TIME OUT shows at each match's end.

### Battle's Chao motions (2026-11-28)

Battle's Chao motion table (ChaoMain lbl_59_data_2EB360) has 622 entries
of the Dreamcast's 28-byte motion_table_entry; its first 576 match the
Dreamcast's chao_motion_table entry for entry, and it adds 46, whose
motions live in ChaoMotionsD (section 4). engine/dc/ultimate/chao_motions.c
builds the 622-entry table at the Chao world's start (BT_CHAO_MOTION_TABLE
the entries, BT_CHAO_MOTIONS the motions, tools/battle/motionblob.py) and
every Chao's motion control takes it (modules/chao/motion.c, NONMATCHING).
(A first build counted 583 by mistake: its blob never loaded, and Karate
played the Dreamcast stand-ins until fixed.) Karate's moves (lbl_71_data_168A0, 53 records of 0x2c: link frames, the
motion, eye, mouth, speed, hit frames; BT_KARATE_MOVES.PRS) now play as
fn_59_3FF60 plays them, chosen per state as Battle's fighter states choose
(stance 0 to 2 by luck, wind-up 3, specials 4/5 and punches 7/8 by attack,
reactions 9 to 11 by damage, 12 down, 20 and Battle's sulks discouraged),
and a blow lands on its move's own hit frame. Tested in Flycast: the
guarded stance and the exchanges play Battle's motions
(~/Pictures/Screenshots/sa2-ultimate-karate-battle-moves.png). Battle's
other new motions (Chao behaviours among the 39) are in the table for the
garden's code to use as their behaviours come.

### Step 10 findings (a research pass, 2026-11-28)

The full report: ~/.local/state/sa2-ultimate/battle_2p_map.md. In short: Battle's new 2P stages are 46 to
59, all fourteen (46 Dry Lagoon 2P, 47 Pyramid Race, 48 Hidden Base 2P, 49
Pool Quest, 50 Planet Quest, 51 Deck Race, 52 Downtown Race, 53 Cosmic Wall
2P, 54 Grind Race, 55 Lost Colony 2P, 56 Eternal Engine 2P, 57 Metal
Harbor 2P, 58 Iron Gate 2P, 59 Death Chamber 2P); its bosses moved to 60
to 67 (the Dreamcast's are 50 to 56, so the numbering must be settled
first). Each new stage module is a near copy of a base stage (57 of 10, 59
of 25, 50 of 44, 51 of 12, 52 of 13 at 0.92 to 0.94 of code shared; 56
reuses stage 29's arena). Battle's 2P entry is a new menu mode (advertiseD
fn_90_1DF30) whose stage table is data 0x204EF8: 3 types by 4 tiers by 3
slots; tier 3 opens with the Hero and Dark story clears. Costumes: one per
character, all A ranks in its story stages (fn_80057C4C); SONIC1, SHADOW1,
EWALK2 take the Dreamcast's first costume slot; DWALK is the Dark Chao
Walker. Recommended order: numbering, the 2P layout fallback (the
Dreamcast has it) and layouts, the btl music, the menu tables and unlock
bytes, the costumes, then the stages cheapest first (56, 57, 59, 51, 50,
49, ...), the full 2P menu, 2P Chao and kart last.

### Battle's monotone Chao: findings (2026-11-28)

Battle's genes carry a fourth color gene (bytes 0x96 and 0x97) that the
Dreamcast lacks: fn_59_34C38 expresses it into the Chao's +0xd9 (beside
+0xd8 color, +0xda texture, +0xdb shiny), but no ChaoMain code reads +0xd9
again but the record packing, and Battle colors a body as the Dreamcast
does (fn_59_3C800, the same body_palette). A try that greyed a colored
Chao's palette (so the tint would read flat) drew them black: the
Dreamcast's palette and material don't combine as a tint over the
palette. Bought colored eggs and colored rivals keep the plain jewel body
(texture 13) for now. To find: where Battle's monotone look comes from
(its AL_BODY palettes, which gvm.py can't read yet: external palettes).

### Disc space (2026-11-28)

tools/disc_add.py places Battle's files in the image's free sectors: 8.6
MB remain (8.2 MB in one run) after steps 4 to 9. Step 10 won't fit there:
Battle's eleven 2P tracks (btl_*.adx) are 27 MB, and each new 2P stage
brings its land, textures and layouts. The high-density track (Track 3,
1.19 GB of raw sectors) already reaches the GD-ROM's end (disc_add keeps
off its last 150 sectors), so a rebuild can't make room: room has to come
from the Dreamcast disc's own files (a voice language, the movies) or from
re-encoding the new music smaller. The owner's call: build the GDI past
the GD-ROM's size (emulators and optical drive emulators read it whole),
keep English voices, get everything in. Done: tools/disc_add.py now grows
the data track where no free run holds a file (fresh mode 1 sectors past
its end, their addresses in BCD, sealed; the volume's size in the PVD
follows). With Battle's 2P music added the track grew 9145 sectors to LBA
558295, gdi read every added file back, and in Flycast Karate's match
music (C_BTL_GM.ADX, in the grown part) plays (ADXT status 3). Battle's
music goes in unchanged for now: ffmpeg's ADX encoder writes no loop
points, which the game's music loops by. Japanese voices: to drop, with
the voice language held to English, as the growth makes it optional.

### Step 10: the plan for the new 2P stages (2026-11-28)

Numbering: the Dreamcast's stages take 0 to 45, its bosses 50 to 57, carts
70 and 71, Chao World 90; free are 46 to 49, 58 to 69 and 72 to 89.
Battle's fourteen keep their own numbers where free and move past the
bosses where not: 46 Dry Lagoon 2P, 47 Pyramid Race, 48 Hidden Base 2P, 49
Pool Quest, then 58 Planet Quest (Battle's 50), 59 Deck Race (51), 60
Downtown Race (52), 61 Cosmic Wall 2P (53), 62 Grind Race (54), 63 Lost
Colony 2P (55), 64 Eternal Engine 2P (56), 65 Metal Harbor 2P (57), 66 Iron
Gate 2P (58), 67 Death Chamber 2P (59). Their files keep Battle's names on
the disc, read through a table of the new number to Battle's.
Code: Battle's STGnnD modules are GameCube code. Each new stage runs the
Dreamcast's own overlay of its base stage (Metal Harbor 2P: stg10's) with
Battle's map (its land converted, as the Kindergarten's rooms), layouts,
cameras, light and textures; the few tasks a Battle module adds or drops
(battle_2p_map.md) are ported by hand. loader_read_stage_overlay reads
stg<stage> below STAGE_BOSS_BIGFOOT and boss names above: the new numbers
take their base stage's overlay instead. First: 65 Metal Harbor 2P (0.94
of stg10's code), then 67 (25), 59 (12), 60 (13), 58 (44).

### Battle's hats (2026-11-28)

The map: ~/.local/state/sa2-ultimate/hats_map.md. Battle's hats 3 to 15
(apple to pacifier) are the Dreamcast's headgear kinds 4 to 16 (after its
pumpkin, skull and shell; engine/dc/ultimate/hats.h). BT_HATS.PRS holds
each kind's loose model and worn model(s) from ChaoMain (the pan's three),
their texture ids moved from AL_BODY's 69 to 95 to 0 to 26 by the
converter (gjmodel.TEX_OFFSET, objblob's --tex-offset), and
AL_BT_HAT_TEX.PRS those 27 textures alone (the gvmsome kind; numbered 0
on, as the PVM loader takes only numbers below its count). The loose draw
(headgear.c) and the worn one (body_draw.c, the head node) take them; the
Black Market stocks five as Battle does, delivers them, and buys them
back. Tested in Flycast: bought hats lie in the garden, a Chao wears the
apple (~/Pictures/Screenshots/sa2-ultimate-hats-*.png, -hat-worn.png).
Findings on the way: land_blob.c's slots (2) ran out; Battle's motions
and hats load at the first area's opening (the heap has no room at
chao_init). Not yet: Battle's egg-shell hats (16 to 84, a shell per egg
color), the worn-pan check.

### Battle's goods: fruits (2026-11-28)

BT_GOODS.PRS (tools/battle/assets.py GOODS_OBJECTS) holds Battle's fruits,
seeds and trees the Dreamcast lacks, on AL_BT_GOODS_TEX.PRS (23 of
AL_OBJECT's textures, renumbered by objblob's --tex-map); engine/dc/
ultimate/goods.c loads them at the first area's opening, as the hats.
Fruits in: Strong, Tasty, Mushroom (Battle's two rows), Mint candy and
Grapes as the Dreamcast's fruit kinds 22 to 27 (fruit.h), drawn at Battle's
0.8, growing by Battle's rows 3, 4, 20 to 23 (chao_growth.c). Their
special eating effects, if any, are not traced (Battle's fruit task has
none; fn_59_37798, which tests kinds 20 and 22, is the eye drawing). The
market sells, delivers and buys them. Tested in Flycast
(~/Pictures/Screenshots/sa2-ultimate-battle-fruits.png).
Found on the way: a fruit falls its first 20 steps without meeting the
ground (fruit.c DROP_STEPS, as the original), so one dropped 3 units up
sank through the garden; delivered and carried-back fruit now start 6
higher (market.c FRUIT_LIFT).

Seeds and trees: Battle's Strong, Tasty, Round, Triangle and Square seeds
are the Dreamcast's seed kinds 10 to 14 (goods.h GOODS_SEED_FIRST), so
their trees are kinds 11 to 15, clear of the save's permanent tree 10;
Battle's Hero and Dark seeds are the Dreamcast's hero_1 and dark_1
(market.c dc_seed). tree.c takes their sapling, grown and dead models
from the goods (tree_model, tree_seed_model), their textures (planted or
loaded), and their fruit (tree_fruit_kind: Strong and Tasty on Battle's
models, the shaped fruit on the Dreamcast's); the Tasty tree's 10
branches wrap the 5 sway phases. The garden file's check takes kinds 11
to 15. Each tree's three models keep one vertex layout, as the blend
needs (the Square tree's grown trunk has two extra vertices, which the
sapling's count leaves out, as Battle's blend does). Tested in Flycast
with grown trees written into the save
(~/Pictures/Screenshots/sa2-ultimate-battle-trees.png).
(Tree size checked 2026-11-30: Battle's grown trees stand 30 to 32 units,
its saplings 8.5 to 12, as the Dreamcast's own planted trees do, 29 to 35
and 7.5 to 12, from the models' vertices; both draw unscaled. In
-battle-trees.png Sonic stands nearer the camera than the trees.)

Battle's eating (followups_research.md, from the US decomp's names):
nothing beyond the growth rows for Strong, Tasty, Mushroom, Mint candy
and Grapes; "If you keep eating this…" has no code behind it.

### Battle's menu themes (2026-11-28)

The Dreamcast's options theme wheel is Battle's (followups_research.md).
advertise/options.c (NONMATCHING) keeps the card key files (the costume
themes 4 and 12 need them still), then opens Battle's seven free themes
(0, 3, 5, 7, 8, 10, 11) and four by game flags: Amy 1 by 100, Maria 6 by
101, the secretary 9 by 102, Omochao 2 by 103 (a key file opens them too).
Flag 102 is Battle's stick secret (fn_90_2A0B0: twenty full turns of the
stick either way in the options). The Black Market stocks Omochao's,
Amy's and Maria's themes (10% a restock, fn_73_2D14, while the flag is
clear and the emblems are in) and buying one sets its flag (no delivery).
Battle offers Maria's only with a GBA plugged in; here the emblems alone
(ULTIMATE_TODO.md). The market also stocks Battle's mushroom (70%, B6C).
Tested in Flycast: seven themes on a fresh save, eleven with the flags
set (~/Pictures/Screenshots/sa2-ultimate-battle-themes.png). Not tested:
the stick secret, buying a theme at the market.

### Battle's jewels and the Karate rivals' looks (2026-11-28)

The audit (~/.local/state/sa2-ultimate/chao_visuals_audit.md) found the
rivals read the eye as the colour; karate_rival_record now takes Battle's
whole look row (type, eye, mouth, ball, hat, costume, medal, colour,
texture, shiny, seven parts; hat 16 the Dreamcast's shell 3).
Battle's jewels are new art: the Dreamcast tints ten maps (AL_ENV_TEX)
for its fifteen jewels and has no black, lime, metal or glass, where
Battle has a map per jewel (al_body 18 to 33, its shine 34; compared by
eye in the scratchpad's jewel sheet). AL_BT_JEWEL_TEX.PRS ships them, the
goods module loads them, and the Dreamcast's texture values 17 to 32 are
Battle's 1 to 16 (goods.h BATTLE_JEWEL): model.c draws them white on
Battle's map (CHAO_SHAPE_BATTLE_JEWEL, body_draw.c's BODY_TEXTURE); the
Dreamcast's 1 to 15 keep its look. Tested in Flycast: a rival with
Battle's jewel 7 shows its sky blue, wearing Battle's paper bag
(~/Pictures/Screenshots/sa2-ultimate-battle-jewel-rival.png). A save with
values 17 to 32 would index past the original game's jewel table.

### Battle's Chao colours: monotone, two-tone, shine (2026-11-28)

Battle's tone (gene +0xd9) rides in bit 7 of the colour byte, in both gene
copies and the parameters (goods.h BATTLE_MONOTONE), so a Chao passes
colour and tone on together (Battle passes them apart). Battle's 13
colours are the body palette's 28 to 40 (model.c, its exact values). A
monotone Chao draws its colour flat on a white texture
(AL_BT_JEWEL_TEX.PRS's last, BATTLE_WHITE_TEXTURE); two-tone tints the
body texture as the Dreamcast does. Battle's jewels and monotone take its
shine over them (its shine map sits at 9 in that archive, where the
shiny pass names its texture). Market eggs follow Battle's egg kinds 1 to
68 (goods_egg_gene: flat, tinted, shiny, jewel); the jewel-texture-13
stand-in is gone.

Found on the way: nothing in the original image calls
chao_append_shiny_pass, so a Chao made shiny drew on past its polygon
list's end and hung in njCnkSimplePlist. copy_node now writes the pass
into the room it leaves for it (body.c, NONMATCHING).

Tested in Flycast with looks written into two garden Chao: Dreamcast
shine, monotone pink, Battle's onyx with shine, two-tone pink
(~/Pictures/Screenshots/sa2-ultimate-chao-shiny-monotone.png,
-chao-jewel-twotone.png). Not yet: coloured eggs before hatching, the
egg-shell hats, Battle's face tables, costume colouring.

### Settled from the code (2026-11-29)

- Per-bite growth and life: the Dreamcast's feed_chao already gives
  Battle's fn_59_50800 every bite, with the same numbers (chao_tuning:
  growth 0.005 a child, 0.00125 an adult; life 3; a child's lifespan 5).
  Nothing added, so nothing doubles.
- Strong and Tasty: Battle's fruit rows 3 and 4 are Strong and Tasty, and
  Battle has no Active or Calm fruit. Here Strong and Tasty are their own
  kinds (no temper change, as in Battle); the Dreamcast's Active and Calm
  keep their temper effect and take rows 3 and 4 for their skill, standing
  in for the stamina feed_chao skips under Battle's levels.
- The shiny pass: no module and no 1ST_READ.BIN literal holds
  chao_append_shiny_pass's address (0x0c517a6c), and an SH-4 call loads its
  target from one, so the original never calls it: a shiny Chao there draws
  past its end chunk into the calloc's zeros. body.c's copy_node writing the
  pass (NONMATCHING) is the fix, not a change of look.

### Seen in Flycast, and the bugs it found (2026-11-29)

A PORT_DEV disc driven by ~/.local/state/sa2-ultimate/tools/garden_route.py
(boots, opens the stage map, enters Chao World, writes test records into
the garden save, takes the lobby door to the Neutral Garden) and dev.py
(lists, moves and lines up garden objects; reads the palette RAM).

Seen working (~/Pictures/Screenshots/sa2-ultimate-*.png): bought eggs in
Battle's looks (flat 1, tinted 14, plain 27, gold 54, glass 68:
-battle-eggs*.png); the shells they drop carry the kind (hat 31 from 14,
44 from 27) and draw coloured loose and worn (-worn-coloured-shells.png);
hatched Chao take the egg's look: monotone, two-tone, Dreamcast shine,
Battle's gold (-chao-mono-twotone-shiny.png, -pan-gold-jewel.png); wool
hats hide the emotion ball (-wool-hat-no-ball.png); a costume takes the
body's monotone or tint (-costume-colours.png); the Strong, Tasty and
Square trees, their crowns framed, drop Strong (22), Tasty (23) and Square
(21) fruit (-battle-trees.png); the worn pan, as metal.

Fixed on the way:
- Every Chao but the first drew black until it next reshaped:
  chao_create's NONMATCHING side built the body (which uploads the palette
  to work->tick's slot) before garden_register_object set tick, so each new
  Chao wrote slot 0 and left its own slot empty (palette RAM read back:
  only banks 0 to 2 held colours). It registers first now, as the image
  does (actor.c); the destructor unregisters on a failed build.
- Coloured eggs drew uncoloured: main.c leaves
  NJD_CONTROL_3D_CONSTANT_TEXTURE_MATERIAL on, under which textured strips
  take the light alone. goods_egg_look_begin clears it (as the Chao body's
  draw does) and _end puts the material bits back.
- Shells dropped plain: the hatching Chao takes the egg's save before the
  shell drops, so the egg keeps its kind (egg_state.shell_kind).
- The worn pan drew flat white: its metal is an environment strip, which
  njCnkEasyDrawObject leaves plain; hats.c draws an object with one by the
  simple drawer (Battle draws every hat by one drawer, fn_8011D20C).

Battle's grapes are a stem and a leaf: their 17 child nodes are hidden
offset points with no model (eval flags 0x1e) and the root's one vertex
chunk holds 16 vertices, so Battle's own draw shows no berries either; the
port matches it. Battle's face tables (fn_59_34C38's 2AE508 and 2AE524,
bands at 45) replace the Dreamcast's on the NONMATCHING side (genes.c);
its traits +0x14a..c are curiosity, kindness, aggression, the Dreamcast's
order. A costume colours as the body for Battle's jewels and monotone
(goods_chao_look_kind); other looks keep the Dreamcast's tint.

### Battle's menu theme pictures (2026-11-29)

Battle's BG_<theme>[_e] (advertiseD data 0x96CD0's 11 records) are eight
tiles laid exactly as the Dreamcast's own backdrop (menu_draw.c
tile_corners: four of 256 at (0,0) (0,256) (256,0) (256,256), four of 128
down x 512), the English ones with Battle's English logo. assets.py ships
the ten character themes' pictures as BT_BG_<THEME>[_E].PRS (2.6 MB);
engine/dc/ultimate/theme_bg.c reads the current theme's on first use, and
menu_draw.c draws it in place of any backdrop drawn with the theme's tint
(MENU_BACKDROP_TINT), untinted; advertise_exit frees it. The default theme
and the two costume themes keep the Dreamcast's backdrop. Seen in Flycast:
the Shadow theme's options (~/Pictures/Screenshots/sa2-ultimate-theme-bg-shadow.png).
The stick secret works on screen: twenty turns in the options set flag 102.
Buying a theme at the market is checked in the code only
(kinder_market.c: the rings, then the theme's flag).

### Step 10: Battle's 2P stages as variants (2026-11-29)

Each new 2P stage plays as a variant of its base stage
(engine/dc/ultimate/battle_stage.c): the versus select names Battle's
number, the stage keeps its base number, its module and its every test,
and only the data change. world_land_start and world_build_land take
Battle's land (BT_LANDnn.PRS, landblob.py from stgNND.rel, read into the
top 2 MB of the stage's model area by ultimate_blob_place, on LANDTXnn),
set.c reads setnnnn (Battle's 2P layouts, or its plain ones where it has
none), the loader reads BT_STGnnCAM.PRS (every word from big-endian; the
Dreamcast's bosses hold STG53CAM to STG55CAM) and music_play_or_defer
plays Battle's btl_ track. The players start from Battle's tables
(BT_STARTS.BIN, BT_INTROS.BIN from main.dol 0x18DCBC and 0x190710, read by
stage.c's stage_find_start and stage_place_player_intro): a variant's
place, and Battle's for any stage the Dreamcast's table lacks (Shadow has
none on Metal Harbor). menus_init clears the variant. In: 46 Dry Lagoon
2P, 47 Pyramid Race, 48 Hidden Base 2P, 49 Pool Quest, 50 Planet Quest,
51 Deck Race, 55 Lost Colony 2P, 56 Eternal Engine 2P (on stage 29's
textures), 57 Metal Harbor 2P, 58 Iron Gate 2P (on stage 11's), 59 Death
Chamber 2P. The versus select's random game of a pair draws its Battle
games beside its three (versus_select.c play_battle_random: races for
Sonic and Shadow, treasure hunts for Knuckles and Rouge, the mechs on a
shared screen). Seen in Flycast through the menu: Metal Harbor 2P
(-metal-harbor-2p-start.png), Death Chamber 2P (-death-chamber-2p.png),
Deck Race (-deck-race.png). Not yet: 53 Cosmic Wall 2P (its land isn't
found), the tasks Battle's modules add (BgExec2, FogExec...),
Battle's 2P menu itself.

The base stage's objects take some textures by name from the land's list
(texture_load_shared: the stage's PVM table names the land's list with no
file, as world_land_start has loaded it). A variant's land has a list of
its own, so texture.c's shared_texture asks battle_stage_texlist for it in
place of the base land's. Battle's lands lack some of the names, which
Battle moved into the stage's objtex_stgnn; assets.py
(BATTLE_LAND_EXTRAS) appends those textures to the variant's LANDTXnn and
their names to its land's list. The names are the base stage's texture
groups read against its PVMs (from the built ELF) less Battle's land's:
46 one from landtx18, 47 and 48 eleven from objtex_stg47, 49 two, 50
seven, 51 six, 55 seventeen from their objtex_stgnn, 59 one from
objtex_stg25. Without them Deck Race's trucks and containers drew black
(the lookup failed, and texture_load_shared publishes nothing on a miss);
now they draw (-deck-race-objects.png).

The land's room (2026-11-30): world_build_land and
world_build_land_at_origin stopped compiling at DEMO_AREA, past the
variant's land below it, so a big enough build would have overwritten the
land. They now stop at battle_stage_build_end: 512 KB below the land, for
the builds a stage runs after its land's (City Escape's background, cars
and objects, which have no bound). An entry left unbuilt draws from its
chunk model (njCnkEasyDrawModel), as before. A variant may take more than
the 2 MB room: 54 Grind Race (land 2.5 MB) takes 2.6 MB on Pyramid Cave,
whose module ends 4.6 MB below DEMO_AREA. Its module lists its objects
otherwise than Pyramid Cave's (73 kinds, the removed ones RING); of the ids
its layouts use only SHIP differs (70, the base's 88), which assets.py
turns (BATTLE_SET_REMAP). 52 Downtown Race's land took 3.4 MB, 2.1 MB of it
vertices written VN with colour and a made-up normal, though Battle's carry
no normals and its strips ignore light. landblob.py --color-only
(gjmodel.COLOR_ONLY) writes such vertices as NJD_CV_D8, the point and the
colour (4 words for 7), which the easy drawer and the compile both take;
every 2P land converts so (assets.py's landcolor kind), and 52's takes 2.4
MB, in a 2.5 MB room on City Escape (whose module ends 3.8 MB below
DEMO_AREA). Its object list is City Escape's.
Lights: of the variants, only 54's and 58's stgnn_light.bin differ from
their base's (the others are the same bytes); assets.py writes those two
as BT_STGnn_LIGHT.BIN (each word from big-endian) and lights_load
(object_light.c) takes them in place of the base's file
(battle_stage_light). Battle's fog files keep the Dreamcast's 528 bytes
(the header's words big-endian, the table's halves byte-swapped), but
some are 16-byte headers alone (49, 25): not ported.

Found on the way:
- SONIC2 outgrew the GD file system's directory: 1866 entries past the
  1800 gdFsInit was given, so every name after TERIOSMDL.PRS was lost and
  a stage failed to open CONSOLE.PRS (failure "OPEN"; seen as a hang in
  decode). sbinit.c's NONMATCHING side gives it 2100, which fills the 14
  KB between 1ST_READ and WORK_AREA (1ST_READ now ends at 0x8c2ffd40):
  past ~2100 files the table has to move to the heap, or the files to a
  directory of their own.
- tools/battle/gvm.py writes square textures of 64 and up as VQ
  (encode_pvr_vq, k-means over 2 x 2 blocks; the gvmvq kind): a land's
  16-bit textures outgrew WORK_AREA (landtx54 5.3 MB, VQ 1.3 MB).

### Battle's 2P stage select (2026-11-30)

The versus select's STAGE SELECT opens Battle's list of stages
(engine/dc/ultimate/battle_versus.c, in advertise; versus_select.c's
STEP_BATTLE_STAGES, under NONMATCHING, where the disc has its art). It is
Battle's table (advertiseD data 0x204EF8, BT_2P_STAGES.PRS: three types,
four tiers, up to three stages each, 30 stages, the Dreamcast's 2P stages
and 1P stages among Battle's own) drawn in Battle's art: the types as tabs
(batadvPlayer's race, hunt and shoot icons and its ring, BT_2P_ICONS.PRS),
each tier's label and its stages' pictures (battleB, BT_BATTLEB.PRS, on
advertiseD's cells at data 0x205B70, BT_2P_CELLS.PRS: an entry's fields
are the stage, its picture's cell, its Japanese and its English name's
cells), the cursor's frame and the ring drawn added, as Battle's, and the
lit stage's name below. L and R change the type, Up and Down the tier,
Left and Right the stage, each pad's Y its team's look (normal, the
other character, the PSO costume, Battle's costume, as open), shown by the
two characters' icons in the bottom corners. The teams step stands for
Battle's character select: a type plays its two characters (Sonic and Shadow, Knuckles and
Rouge, the mechs), the hero's team first; split screen but for the mechs.
Battle's own stages play as variants (battle_stage_choose). Tier 4's first
and second stages need the hero and the dark story cleared
(save_data.awards), as Battle's (fn_90_1FCFC); a locked or unported stage
(53) shows Battle's secret picture and refuses. After the game the menus
come back to it (MENU_RESUME_VERSUS_STAGES); Cancel goes back to the list
of games. Battle's 2P layouts for the Dreamcast's 1P stages in the table
(4, 8, 26, 30, 40, 44: _2P_S beside the _2P_U already in) let those play
in 2P; their modules list their objects as the Dreamcast's do (Egg
Quarters' 92: Big the Cat here, a ring in Battle, turned to a ring).
Seen in Flycast: the select (-2p-stage-select.png, -hunt.png), White
Jungle 2P (-white-jungle-2p.png) and Egg Quarters 2P (-egg-quarters-2p.png)
started from it, a pause's EXIT back to it, Cancel to the list of games.
Its cursor is kept across games in 1st_read (battle_stage_select_cursor:
the menus' module reloads). Battle's options page (BATTLE OPTIONS:
AUTO HANDICAP on/off, its setting MIN/MAX, TIME LIMIT on/off, NUMBER OF
BATTLES 1/3; game_state +0x5F, +0x60 and two_players): NUMBER OF BATTLES
is in, its row of the page's art in the select's corner, X choosing (1
plays TWO_PLAYERS_1_POINT, 3 TWO_PLAYERS_3_POINTS). Not yet:
- TIME LIMIT (main.dol fn_8005DF50): with it on, a 2P stage but the kart
  starts a countdown (fn_8005E604) of 2 minutes in tier 1 (4 on Grind
  Race), 4 in tier 2, 5 in 3, 7 in 4, else 10; at zero the nearer to the
  goal wins a race (within a margin, a draw), the more emerald pieces a
  hunt, the more health a shooting match, and fn_8001C78C(3) ends a draw.
  The Dreamcast has no 2P time up nor a drawn round: both to build.
- AUTO HANDICAP (fn_80063BCC rates how far behind a player is: race
  progress to the goal, pieces found, health; MAX adds 3 or 4): its users
  are the 2P ring gauge (fn_80063584: the levels come at 10, 20 and 30
  rings for a player behind, not 20, 40, 60, and a level up), the power
  ups' lengths (fn_80076480, fn_80091730: +10 or +20 seconds) and one
  more (fn_800AC934). The Dreamcast's ring_add (hud.c) is the gauge to
  extend, once the rating's data are mapped.
Battle's Chao and kart categories are not in either.
Music: the versus select plays Battle's btl_sel.adx, and a 2P game on
White Jungle, Radical Highway, Weapons Bed 2P, Mission Street and Sand
Ocean plays Battle's btl_ track for the stage's own (battle_stage_music);
built, not yet heard.

### Battle's costumes (2026-11-30)

Sonic's and Shadow's Battle costumes (SONIC1, SHADOW1) are a fourth look
in the versus select, after the Dreamcast's PSO costume
(VERSUS_SELECT_LOOK_BATTLE, COSTUME_BATTLE): open as the PSO costume is
(every mission of the character's stages ranked, FLAG_RANKED, which is
Battle's own test too, main.dol fn_80057C4C), where the disc has the
files. tools/battle/mdlfile.py turns Battle's model files into the
Dreamcast's: the same layout and chunk models, every field from
big-endian, in place (checked on EWALK1MDL, on both discs: Battle's parses
whole, its models reworked). sonic.c loads BT_SONIC1MDL/TEX and
BT_SHADOW1MDL/TEX for it (seen in Flycast: both players in Battle's
costumes on White Jungle 2P, -battle-costumes.png); the costumes lack the head's shadow (slots 7 and
72), whose draw now skips a missing one. Eggman's walker's Battle costume (EWALK2) too: Battle loads it alone
(fn_800B5AC4: EWALK2TEX, EWALK2MDL) though it lists no aim, gun or muzzle
(slots 271, 258, 257), which walker.c's draw needs for the shot's origin.
mdlfile.py's graft lists EWALK2's own aim node (the body's (0,0,2,2), at
Battle's EWALK1's place) as 271, and grafts Battle's own walker's gun (its
EWALKMDL's slot 258, with the muzzle 257 inside) onto it, the gun's
textures turned to EWALK2TEX's by name and the five it lacks appended
(ew13, eww05, eww06, eww09, ew_all); walker.c skips the Dreamcast's
cockpit and foot shadows (252, 255), which no Battle walker file has. Seen
in Flycast: Eggman's dark walker on Deck Race, firing from the gun
(-ewalk2-costume.png).
Not ported: DWALK, Battle's Dark Chao Walker. It is Battle's Chao Walker
rebuilt (its slots, 465 to 482 and 461, match Battle's CWALK's 442 to 460
part for part, and those the Dreamcast's CWALK's: 294, 295, 296, 298, 299,
302, 310, 316, 293, 313, 314, 318, 320, 267, 317 (Battle's 283), 322 to
326; the Dreamcast's 297, 300 and 301 are shadows), with motions in
Battle's numbering (its CWALKMTN's 50 in the Dreamcast's order, 139 on;
DWALK drops 91 to 93 and adds 198 to 201). Battle drives it with its own
code for Eggman's side (fn_800B5480), where the Dreamcast's Dark Chao
Walker (BWALK) is Eggman's walker's skeleton and moves: porting it means
its motions converted and Eggman's alt run on the Chao Walker's code.
Abilities: in Battle's main.dol the costume and alt-character bytes
(game_state +0x53 and +0x55, by player) are read by the six character
makers alone (fn_80087258 Sonic, fn_80086BD4 Shadow, fn_800A20F8
Knuckles, fn_800A1C98 Rouge, fn_800B5858 and fn_800B5AC4 the walkers);
the costume branch only picks the files and marks the player, as the
Dreamcast's PSO branch does. Battle's costumes carry no abilities; its
alt characters are the Dreamcast's (Amy, Metal Sonic, Tikal, Chaos, the
Chao Walkers), with their own makers.

### Battle's hidden karts (2026-11-30)

From the handoff spec ~/.local/state/sa2-ultimate/extras/handoff/
HANDOFF_kart_alt_drivers.md (every value Battle's: CartD, advertiseD,
kartExModel, kartRace). Each kart race driver has a hidden kart, open with
the driver's FLAG_RANKED (92 to 97, as Battle's save_award sets them),
chosen with Y on the driver step (owner, 2026-11-30: Battle's key is D-pad
Up; Y is the repo's look key, as in the versus select), Battle's up arrow
over the portrait as the cue. It has its own model and textures
(BT_KART_ALT.PRS, six GJ objects from CartD section 5; BT_KARTEX_TEX.PRS),
handling (CartD's tunings 9 to 14), launch and boost sounds (none for the
Chao kart and the robot craft), preview stats, and HIDE portrait
(kartRace's kartrace_sprx, BT_KARTRACE_SPRX.PRS); the character, its
voices and its record's character byte stay the base one. The menu hands
the race game_state.unk_84[0] (KART_ALT_BITS, bit by player; unread by
the original game), cleared in menus_init; the race swaps each such
player's model slot and tuning after cart_load_model_textures and puts
them back on unload; a hidden slot turns no wheels and draws no lights
(Battle's fn_80_1B58; the robot craft has no wheel nodes). Records:
save_data.unk_2c bytes 9 and 10 hold a bit per kart record (course * 3 +
place) for a time set with a hidden kart, shifting as the times do
(kart_alt_record); the course's times draw its HIDE portrait. Battle's
race voices come with it: goal, holding 1st and holding last (15 passes,
past step 700, 300 since the last), per kart model (fn_80_82C8,
fn_80_5C38). engine/dc/ultimate/kart_alt.[ch], in the advertise and cart
overlays; tests/cart/kart_alt.c. Seen in Flycast: the arrow and the HIDE
portraits, the hidden previews and stats (Sonic's, Tails's Chao kart,
Rouge's robot craft), a Beginner race with Sonic's hidden kart
(-hidden-kart-*.png). Not yet seen: a finish (the goal voice, a record's
HIDE portrait), 2P with both pads, a disc built without BATTLE=. The
hidden Sonic kart draws darker in the race than in the menu's preview
(the course's light on its material, unchecked against Battle).
Not ported (the spec's 3.4, 3.5): Battle's per-model engine and brake
sounds for the hidden karts (past the DC's se_kart list) and its
projected shadow texture; the DC's modifier shadow serves.

## Milestones

Each is done when it builds (dev and release discs), runs in Flycast on two
consoles where it has multiplayer, and the build README lists it.

| # | Milestone | Done when |
|---|-----------|-----------|
| 0 | Online base | lobby, rooms, story, stage pick, Chao World together (2026-11-27: done) |
| 1 | Asset pipeline | `tools/battle/` turns GVM into PVM, GC models into chunk models, unpacks REL modules; round-trip tested on Kindergarten |
| 2 | Battle Chao record | CHAO_PARAM_GC layout in the save and on the VMU; DC saves import; SA1 shares it (adventure-online/DESIGN.md) |
| 3 | Kindergarten remake | Battle's Kindergarten: classroom, Doctor with stats, Fortune Teller naming, Principal |
| 4 | Lobby and entrance remake | Battle's Chao lobby and entrance, transporter (VMU) |
| 5 | Stats in the garden | the stat panel when holding or feeding a Chao |
| 6 | Black Market | ring-paid shop: fruit, seeds, hats, eggs; the DC online shop kept |
| 7 | Stadium and races | Battle's Stadium as the race and Karate entrance; race emblems re-split |
| 8 | Chao Karate | 1P and 2P, online through the lobby; its emblems |
| 9 | Emblems | Battle's 180 split; emblem results screen; Green Hill at 180 |
| 10 | 2P additions | each Battle/PC 2P stage, kart and mode the DC lacks, found by comparing the PC SET/stage files with the DC disc |
| 11 | Online everywhere | Karate, races, 2P battle, kart through rooms; slots 2-7 |
| 12 | Polish | camera and model fixes Battle made, bug fixes, memory budget on hardware |

## Status

- 0: done (see adventure-online/builds/).
- 1 (pipeline) and step 1 (pairing): done. Step 2 (models): converter done; land tables and motions as needed. Step 3 (save data): done. Step 4 (Kindergarten): next.

## Memory: the Ultimate area (2026-11-30)

Owner's direction: "stop using first read for everything, proper memory
management". The Ultimate Edition's engine code (every `1st_read:` source
under engine/dc/ultimate/ and engine/dc/online/) no longer grows
1ST_READ.BIN. config/1st_read/startup.mk links it as its own partial
(MAIN_ULTIMATE); storage.ld and image.ld place it at ULTIMATE_AREA
(src/system/areas.h), 0x8cc40000..0x8cc80000, past the network SDK's BSS.
tools/dc_publish.py writes that segment to SONIC2/ULTIMATE.BIN rather than
1ST_READ.BIN, and engine/dc/ultimate_load.c (in 1st_read proper) reads it at
the end of sbInitSystem, once the GD-ROM file system is up, and clears the
area's BSS. A disc without the file, or with one of the wrong size, leaves
for the boot ROM. image.ld asserts the area's end.

| range | what |
|---|---|
| 0x8c010000 | 1ST_READ.BIN and its BSS, to WORK_AREA |
| 0x8c300000 | WORK_AREA, 2 MB scratch |
| 0x8c500000 | the game overlay (STAGE_SLOT), then its models |
| 0x8cb00000 | DEMO_AREA, then the message and camera areas |
| 0x8cc00000 | the network SDK's BSS, 256 KB |
| 0x8cc40000 | the Ultimate area, 256 KB (first build: 19.6 KB code and data, 10.9 KB BSS) |
| 0x8cc80000 | the heap (sbinit.c HEAP_SIZE 0x380000), to 0x8d000000 |

The GD-ROM directory table (GD_ENTRIES 2100, 92 KB) also left 1ST_READ's
BSS: the port allocates it from the heap at boot, for good (sbinit.c).

Seen in Flycast: the PORT_DEV disc boots from ULTIMATE.BIN to the main menu.

## Overlays and toggles

The Ultimate framework uses the existing resident ULTIMATE.BIN area,
0x8cc40000..0x8cc80000 (256 KB). Its core, page state, text, room sync and
lifecycle code are `1st_read:` additions under engine/dc/ultimate. There is
no second resident image or stub table. The advertise overlay supplies the
page's rendering with the DC options atlas, row frames, arrows and game
font; its wheel uses the existing rotation, fades and sounds. The page
shows six rows at a time to leave room for the help line. All added calls
and the options enum addition are NONMATCHING-only; no shared struct grew.

`engine/dc/ultimate/toggles.h` owns stable ids 0..11 (simple then hunt/Chao).
Feature implementations remain separate work. Values/defaults/classes are
those in their handoff tables; the radar defaults to ALL_PIECES (1).
The last-story unlock uses the saved Last Story award, which save.c sets
when that story clears. Chao rows require SAVE_CHAO_ENTERED; costumes
require a ranked character. English text is the fallback in all five
languages until translations are supplied.

The hunt and Chao toggles read their effective bytes in the code they
change. TREASURE RADAR is latched as each hunt is placed
(src/player/knuckles.c); ORIGINAL keeps the radar to the current piece.
The radar is GAMEPLAY: a best set with it off its default (ALL_PIECES)
never reaches the leaderboards (owner's decision, 2026-11-30).
The Chao toggles (class LOCAL; each console runs its own Chao) live in the
chao overlay: CHAO LIFE in cocoon.c's can_reincarnate (ALWAYS REBORN, NEVER
DIE: every death reincarnates), intention.c's score_death and life.c's
chao_age (NEVER DIE: no lifespan fall, no death chosen; it also ends the
rebirth path to Chaos Chao); CHAO GROWTH (x1/x2/x4) in life.c's
chao_add_skill (gains only), chao_add_evolution (a child's maturing) and
chao_growth.c's grow (Battle's exp, several levels a call); CHAO LIFESPAN
divides the adult's per-tick lifespan fall (at least 1). Saved values are
never rescaled.

VMU bytes save_data.unk_1f4c[0..0xdf] hold UTG1/version 1, the encoded
choices at 0x08, mirrored room bytes at 0x48, record taint at 0x88/0x8e,
run taint at 0x8f, reserved story total at 0x90 and effective values at
0xa0. Zero choice means the default; otherwise it is value+1. Invalid
choices read as defaults. Bytes 0xe0 onward are untouched. Room validity
is resident state, never trusted from a VMU. Stage entry and menu entry
latch effective values; changing a choice does not change an active run.
The options wheel's existing save flow writes the changes.

Event 0x0009 has `u8 count, count * u8 encoded choices`. Only an event from
the current host is accepted; only GAMEPLAY ids override a guest. The host
sends on entering a room, roster changes and choice changes. Unknown ids
(up to 64) are ignored; missing ids use defaults. Guests cannot edit host
rows, including while waiting for the first packet. The existing event
relay needs no server logic change. AO/PROTOCOL.md must mirror this entry
(the AO tree is outside this task's writable workspace).

`ultimate_toggles_tainted()` exposes the current run's off-default GAMEPLAY
state for the leaderboard owner. `ultimate_tainted(kind,index)` additionally
tracks each best record, including unjudged changes. Before a VMU write,
ultimate_toggles_saving() judges and snapshots records without changing the
run latch, so saving before menu entry preserves taint. A new save/load resets
the comparison snapshots without treating the loaded records as this run.
Lifecycle hooks run after overlay init and before exit. Up to eight overlay
callbacks can register started/stopping functions; stopping runs in reverse
order before the overlay is discarded. The old advertise exit preserves a
pending stage start. Resident callbacks can be added before registered ones
in toggles_stage.c. ULTSTAGE and on-demand blob loading remain deferred.

### The simple toggles (ids 0..7, 2026-11-30)

HANDOFF_toggles_simple.md, on the framework. Resident helpers are
engine/dc/ultimate/toggles_simple.c (`1st_read:`, so in ULTIMATE.BIN); the
game's sites call them under NONMATCHING. No ULTSTAGE.

| toggle | where | what |
|---|---|---|
| TOGGLE_OMOCHAO | modules/shared/messenger.c | OFF: messenger_init kills a placed Omochao (placement_kill, until the set resets); messenger_create returns NULL for MESSENGER_SUMMON. Talk/say windows and the hint box stay |
| TOGGLE_TEXT_SPEED | src/draw/text_sprite.c | FAST: a timed page's count is halved (both opens and each page turn); press-to-turn pages unchanged |
| TOGGLE_ALL_UPGRADES | src/player/player.c player_register | 1P, not a demo: ORs ultimate_character_upgrades (the stands' bits by character; not UNK_15/UNK_29) |
| TOGGLE_ALL_STAGES | modules/advertise/stage_map.c | every stage/kart cell lit, missions 2..5 open and drawn unlocked; reads the live choice (menu) |
| TOGGLE_LIVES | src/hud/hud.c | INFINITE/HIDDEN: lives_add ignores a loss; HIDDEN: hud_draw_lives(_of) draw nothing |
| TOGGLE_STORY_TIMER | stage.c stage_clear, hud.c hud_draw_clock, advertise menu_util.c | a 1P clear in a story (1..3) or boss course (12..14) adds the clock less the relay's kept clock to the Uint32 at toggles block 0x90 (counted even while hidden); ON draws total + current play at 0.35 scale under the clock; a run started from step 0 resets it |
| TOGGLE_QUICK_RESTART | stage.c STAGE_PLAY | ON: Start with L+R held (1P, lives > 0, not Chao World, not a room game) ends play with STAGE_END_RETRY, the in-play restart arm (same relay handling as the pause's restart); the pause menu is untouched |
| TOGGLE_COSTUME | stage.c stage_start latch; sonic.c, knuckles.c, walker.c makers | 1P: costume[] cleared, then costume[0] = PSO (ALT) or BATTLE (Sonic, Shadow, Eggman's walker with BT_ files) where the character's group is ranked; 2P untouched. Online rooms don't carry it yet |

Host test: tests/test_toggles.py test_simple_toggles
(tests/ultimate/toggles_simple.c).

### Super form (id 12, 2026-11-30)

HANDOFF_super_form.md, on the framework. TOGGLE_SUPER_FORM: OFF / ON
(Final Hazard's boss_07.adx while super) / STAGE MUSIC; GAMEPLAY (the room
host's value; taints the run); shown once Last Story is cleared. With it on,
Sonic or Shadow (not Amy or Metal Sonic) presses D-pad Up at 50 rings in an
action stage below STAGE_BOSS_BIGFOOT, not a versus stage, 1P, not a demo:
super. Up again, 0 rings, a miss or the stage's end turns him back. One ring
drains every 60 steps of STAGE_PLAY (not paused, not after the clear);
PLAYER_INVINCIBLE is set every step; top_speed x1.5, full_speed x1.4,
ground/air accel x1.5, jump_speed x1.15 (super_form_table.c super_tuning,
a first guess), restored bit-exact on the way back.

No ULTSTAGE: the code is resident, `1st_read:` engine/dc/ultimate/
super_form.c (engine glue) and super_form_table.c (pure, host-tested),
~2.8 KB code and ~6 KB BSS in the Ultimate area. toggles_stage.c calls
ultimate_super_started after the stage overlay's init (players and their
files are in) and ultimate_super_stopping before its exit. Started makes a
manager task at PLAYER_LEVEL (a miss's task_destroy_levels_2_to_5 keeps it)
that wraps the Sonic/Shadow player task's step, draw and destructor in
slots 0 (local) and 1 (online remote). The draw swaps, for one call, the
record's action table (body 0/65 -> 328/355, the ball -> the spin on the
super body), the texlist, and the motion callback's node slots (so unk_230
and the hand/foot points follow the super body); upgrades and costume
parts are hidden for that call; Shadow's run parts are skipped. In events
(PLAYER_MODE_EVENT with an event) he draws normally.

Files and memory: SSONICMDL.PRS (81,456 B decoded) or SSHADOWMDL.PRS
(95,144 B) through loader_read_prs_alloc into the heap, and SSONICTEX
(84,576 B PVM) or SSHADOWTEX (39,344 B) into VRAM with a small heap texlist,
loaded when the player is wrapped (stage start; an online remote when it
appears) and freed when it is unwrapped or destroyed. Shared per character
(an online pair of Sonics loads one copy). The heap is the only place that
does not collide with the stage overlay (0x8c500000 to the stage's models
build area, to 0x8cb00000) or the boss overlays. Guard: the load runs only
where syMallocStat's biggest block is at least the model file + 160 KB
(SUPER_HEAP_RESERVE); a failed read, a failed PVM, super slots already taken
or a short heap turn the form off for that character until the next stage
(no retry, no crash). The file's copies of the character's own slots (0-24,
65-99) that filled empty slots are taken back out, so a costume's table is
unchanged. Heap in a stage is not yet measured (see ULTIMATE_TODO.md).

Online: struct online_state's spare Uint16 (`unused`) carries bit 0 =
this console's player super (ultimate_super_bits); the remote's comes back
in ultimate_super_remote, which the remote slot follows without ring checks
or drain. Buttons: Up is read only in STAGE_PLAY from player_pad_records;
the port chord masks the d-pad while latched; the hidden kart's Up is on
the kart select (advertise/cart), never in a stage; light dash (X) and
character select (Y on the mission list) don't use Up.

Host test: tests/test_super_form.py (tests/ultimate/super_form.c: tables
against the game's sonic/shadow_animations.inc, tuning round trip, stage
test, and the manager's life with engine stubs).

### The player toggles (ids 13..16, 2026-11-30)

HANDOFF_toggles_player.md, on the framework. No ULTRES table and no
ULTSTAGE: the helpers are resident, `1st_read:` engine/dc/ultimate/
player_toggles.c (in ULTIMATE.BIN); the game's sites call them directly
under NONMATCHING.

| toggle | values, class, unlock | where | what |
|---|---|---|---|
| TOGGLE_CHARACTER_SELECT | OFF/ON, GAMEPLAY, always | advertise stage_map.c, stage_map_menu.c; sonic.c, knuckles.c, walker.c makers; stg28 cave_util.c, stg18 lagoon_util.c; shared wood/iron box, stg22 floating box | Y on the mission list (stage cells only, not Green Hill, Cannon's Core, kart or Chao World) cycles the cell type's open characters: speed Sonic, Shadow, Amy, Metal Sonic; hunt Knuckles, Rouge, Tikal, Chaos 0; mech Tails's, Eggman's, Chao Walker, Dark Chao Walker. An other look opens by its base's top award (awards[0..5]) and never under the X/H costume themes. Reopening the missions resets the choice to the cell's character. The choice's icon draws left of the mission icons (other looks: the base icon tinted). stage_map_start sets stage_character(0) and the resident play-as state (stage, owner, character, alt); the six makers' 2P-only gates also open for slot 0 where ultimate_play_as_alt (1P, not a demo, that stage). game_state.alt_character is never written. Shadow standing in on a Sonic stage gets the bounce bracelet bit for the boxes' tests (ultimate_break_upgrades); Pyramid Cave's combo tests accept Shadow and Dry Lagoon's attack test accepts Knuckles. The menus' entry clears it |
| TOGGLE_LIGHT_DASH_BUTTON | OFF/ON, COSMETIC, always | sonic.c sonic_test_action | ON: X light-dashes whenever the dash is offered; B never dashes (the other offer, or none, so the step's somersault or bounce runs); X with no dash does the chosen action. Per slot |
| TOGGLE_FAST_MECHS | NORMAL/GROUND/FULL, GAMEPLAY, always | stage.c stage_start (before the players are made); advertise.c menu entry | rows PLAYER_TAILS_MECH and PLAYER_EGGMAN_MECH of character_constants take SA1 E-102 Gamma's values (handoff 4.5): GROUND top/trot/run/sprint/crash/full speeds, ground and brake drag, resist x/y; FULL also jump hold/speed/lift, ground accel, still grip, gravity. Sizes never change. player_register's space overrides still apply after. Restored at each stage start (then re-applied) and at the menus' entry |
| TOGGLE_FULL_STORY | OFF/ON, COSMETIC, always | advertise story_select.c; sequence.c apply_step STEP_TABLE_END | a Hero or Dark story played from the story select (its progress) is armed; at its table end the other story starts (at its saved progress, 0 where that is at its end) where its ending isn't seen (award or this run's game_bits), else Last where both are. Last's end goes to the menus. A chapter replay and the menus' entry disarm |

Unlock is UNLOCK_ALWAYS for Full Story too (the handoff's "a story
cleared" would hide it on exactly the fresh save where Hero runs into
Dark: a cleared story opens as a chapter list, which never arms).

Buttons: Y on the stage map's mission list (character select) vs the
hidden kart's Y/Up on the kart race's driver step (another menu, another
mode); X light dash in STAGE_PLAY vs the leaderboard screen's X (Change
Filter), which runs from the pause while the stage is held (stage_run_held:
no player step) or from the menus; Up is super form's in STAGE_PLAY and
used by none of these. The options' toggles page uses Up/Down/Left/Right/
A/B only.

Host test: tests/test_toggles.py test_player_toggles
(tests/ultimate/player_toggles.c, with sequence.c for the chaining).

## Leaderboards (2026-11-30)

The PC/360 leaderboards on the Dreamcast, against the adventure-online
server (AO/PROTOCOL.md: LB_SUBMIT 12, LB_QUERY 13, LB_STORED 75, LB_PAGE 76,
FEATURES 77). The Dreamcast's own world-ranking screen stays in the code,
unused.

- Art (owner's decision): the 360 package's leaderboard art, taken at build
  time from the owner's copy (`make dc-disc X360=...`, tools/x360/assets.py),
  never committed. The button prompts are the Dreamcast's: B from
  CONSOLE.PRS, and X composed from the 360 font and recoloured to the pad's
  yellow. The NAME header is composed from the English RANK and TIME letters.
  Files: LB_UI.PRS, LB_TEXT_[JEFSG].PRS, LB_CELLS.BIN (57 cells).
- The text archives are 512 x 512 VQ pages, never one 1024 x 1024 texture:
  in Flycast the 1024 x 1024 one (258 KB of VRAM in one block) failed to
  load in the main menu while the UI archive loaded. The cells table names
  each cell's page, and the screen sizes its texlist from it.
- Code: engine/dc/ultimate/lboard/ (lboard.c entry points, upload.c,
  screen.c) in the Ultimate area. Archives decode in a heap buffer and the
  screen takes no scratch area, so it also opens over a paused stage.
- Entry: WORLD RANKING in EXTRA (enabled where the disc holds the art), and a
  LEADERBOARDS row in the pause menu before QUIT. The main menu arms the
  upload (the PC's batch at the menu); the session's poll sends each board's
  best that differs from what the server last stored.
- Taint: a best set with any GAMEPLAY toggle off its default is never sent
  (`ultimate_tainted(kind, index)` per board).
- Names: "SA2-" and the console id, as the server makes them. Tabs: Overall
  and My Score (X), no friends.

Seen in Flycast: the screen opens from EXTRA and draws the 360 layout and
prompts (City Escape's board). Host test: tests/test_lboard.py (entries,
taint, submit frame, resend after a drop).
