"""The Battle assets the Ultimate Edition adds to the Dreamcast disc, made
from the owner's own GameCube disc (ULTIMATE.md). Only what is new in
Battle comes over: the Dreamcast's own art stays (owner's rule).

    python3 -I tools/battle/assets.py BATTLE_DISC OUT_DIR

writes each asset to OUT_DIR/SONIC2/NAME and OUT_DIR/files.txt, one
"SONIC2/NAME=path" a line, which tools/disc_add.py takes.
"""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gcdisc  # noqa: E402
import gvm  # noqa: E402

PRSKIT = Path(__file__).resolve().parents[2] / 'build' / 'prskit'

# (the Battle disc's file, how it converts, the Dreamcast disc's new file)
ASSETS = []
LANGUAGES = 'efgjs'
# Battle's Kindergarten, a remade map (ULTIMATE.md, step 4): each room's
# land as a blob (tools/battle/landblob.py) and its textures under an
# AL_BT_ name, beside the Dreamcast's own. (room, its land in .data, its
# Battle texture archive)
KINDER_ROOMS = [('HO', 'B5E30', 'ho'), ('CO', 'B5250', 'co'), ('BL', 'B4C90', 'bl'),
                ('CL', 'B4F90', 'cl'), ('HE', 'B56F0', 'he'), ('PR', 'B6070', 'pr'),
                ('FO', 'B5490', 'fo')]
for room, land, tex in KINDER_ROOMS:
    ASSETS.append((f'al_stg_kinder_{tex}_tex.prs', 'gvm', f'AL_BT_KINDER_{room}_TEX.PRS'))
    ASSETS.append(('ChaoStgKinder.prs', f'land:5:{land}:al_bt_kinder_{tex}_tex',
                   f'BT_KINDER_{room}_LAND.PRS'))
# Battle's corridor doors with their motions, from its door table
# (lbl_73_rodata_3668, by room: 0 house, 1 corridor, 2 black market,
# 3 classroom, 4 health center, 6 principal, 8 fortune house), drawn from
# Battle's object textures (100 to the Dreamcast's 42: its doors' faces,
# the Black Market's goods)
ASSETS.append(('ChaoStgKinder.prs', 'objects:' + ','.join((
    '5:20AF4:5:34D18', '5:1CEE4:5:30AB0', '5:1AD94:5:308C8', '5:1BB64:5:30974',
    '5:1DCA4:5:30B5C', '5:1EA24:5:30C08', '5:1F864:5:30CB4',
    # then the rooms' figures: the fortune teller's candelabra (fn_73_AE70)
    '5:2F110')), 'BT_KINDER_DOORS.PRS'))
ASSETS.append(('al_stg_kinder_obj_tex.prs', 'gvm', 'AL_BT_KINDER_OBJ_TEX.PRS'))
# the Kindergarten's 2D art: window frames, the name entry's keys, the
# medical chart, the Chao medals (20 to the Dreamcast's 7)
ASSETS.append(('al_stg_kinder_ad_tex.prs', 'gvm', 'AL_BT_KINDER_AD_TEX.PRS'))
# the name entry's layout (fn_73_95E8, fn_73_9B88): the Chao alphabet's
# 15 x 16 grid (u8, lbl_73_rodata_14C8, padded to 0x100), then its sprite
# lists to lbl_73_rodata_1B68 (each sprite x0, x1, y0, y1, u0, u1, v0, v1 as
# s16, the uvs in 4096ths)
ASSETS.append(('ChaoStgKinder.prs', 'rodata:4:14C8:1B68:100', 'BT_KINDER_NAMING.PRS'))
# Battle's Chao growth tables (ULTIMATE.md, step 5): ChaoMain's animals and
# drives (lbl_59_rodata_6890, 25 rows) then fruit (lbl_59_rodata_6A84, 24
# rows), each row mood, belly, exp[8] as s16
ASSETS.append(('ChaoMain.prs', 'rodata:4:6890:6C64:0', 'BT_CHAO_GROW.PRS'))
# Battle's common Chao UI art (AL_TEX_COMMON, which the Dreamcast lacks):
# the stats balloon, its digits and gauges (step 5)
ASSETS.append(('al_tex_common.prs', 'gvm', 'AL_BT_TEX_COMMON.PRS'))
# the balloon's sprites (lbl_59_data_2ABB20, 22 of 0x24 bytes: uv mode,
# width, height, u0, v0, u1, v1, a texlist pointer, texture number), drawn
# from AL_TEX_COMMON: digits 0 to 9, plus, LV, LEVEL UP, five skill names,
# then the balloon's top, neck, body row and bottom
ASSETS.append(('ChaoMain.prs', 'words:5:2ABB20:2ABE38', 'BT_CHAO_BALLOON.PRS'))
# the Black Market (step 6). its catalogue, Battle's BlackMarketItemAttributes
# by category (ChaoMain's lbl_59_rodata_2070 eggs, 2530 fruit, 24C0 seeds,
# 26B0 hats, 2C00 menu themes): a byte count of each, padded to 8, then each
# item's buy and sell prices (s32), emblems needed, name and description
# (MsgAlItem lines) and a pad (s16)
MARKET_CATEGORIES = ((0x2070, 69), (0x2530, 24), (0x24C0, 7), (0x26B0, 85),
                     (0x2C00, 3))
ASSETS.append(('ChaoMain.prs', 'market', 'BT_MARKET_ITEMS.PRS'))
# its stock rules (fn_73_2D14), raw big-endian: lbl_73_rodata_990, ten egg
# tiers of emblems, emblems for a shiny one (s16) and three kinds (s8, and
# a pad), to lbl_73_rodata_B58's fruit, seed and mushroom lists
ASSETS.append(('ChaoStgKinder.prs', 'rodata:4:990:B70:1E0', 'BT_MARKET_STOCK.PRS'))
# the Stadium (step 7), Battle's ChaoStgStadium: its cave map (fn_70_191C's
# land, lbl_70_data_11D84) on its textures, the cave menu's art (frames in
# textures 0 and 1, the labels in 2, by language), the menu's sprites
# (lbl_70_data_80, 31 of 0x24 bytes, as the stats balloon's) and its music
ASSETS.append(('al_stg_stadium_tex.prs', 'gvm', 'AL_BT_STADIUM_TEX.PRS'))
ASSETS.append(('ChaoStgStadium.prs', 'land:5:11D84:al_bt_stadium_tex', 'BT_STADIUM_LAND.PRS'))
ASSETS.append(('al_tex_cave_menu_en.prs', 'gvm', 'AL_BT_CAVE_MENU_E.PRS'))
ASSETS.append(('al_tex_cave_menu_jp.prs', 'gvm', 'AL_BT_CAVE_MENU_J.PRS'))
ASSETS.append(('ChaoStgStadium.prs', 'words:5:80:4DC', 'BT_STADIUM_MENU.PRS'))
# the Stadium's Omochao (fn_70_1CC4, CaveOmochaoExec): its object
# (lbl_70_data_2570) and motion (lbl_70_data_2E30's, at 2DB0: frames 0 to
# 8 at 0.05 a frame) on AL_TEX_STADIUM_OBJ
ASSETS.append(('ChaoStgStadium.prs', 'objects:5:2570:5:2DB0', 'BT_STADIUM_OMOCHAO.PRS'))
ASSETS.append(('al_tex_stadium_obj.prs', 'gvm', 'AL_BT_STADIUM_OBJ_TEX.PRS'))
# Chao Karate (step 8), Battle's ChaoStgKarate: its stage's and objects'
# textures, its menus' art by language, its text and its opponents' names,
# and its music (Battle's own: c_btl_sl select, gm the match, dr the drum
# roll, wn and ls win and lose, ch the championship, cv the final)
for name in ('al_stg_karate_tex', 'al_karate_obj_tex', 'al_stg_karate_adv_tex'):
    ASSETS.append((name + '.prs', 'gvm', 'AL_BT_' + name[3:].upper() + '.PRS'))
ASSETS.append(('al_karate_adv_tex_e.prs', 'gvm', 'AL_BT_KARATE_ADV_E.PRS'))
ASSETS.append(('al_karate_adv_tex_j.prs', 'gvm', 'AL_BT_KARATE_ADV_J.PRS'))
for language in LANGUAGES:
    ASSETS.append((f'msgChaoKarate_{language}.prs', 'msg', f'MSGCHAOKARATE_{language.upper()}.PRS'))
for language in 'ej':
    ASSETS.append((f'MsgChaoKarateName_{language}.bin', 'msgbin', f'MSGCHAOKARATENAME_{language.upper()}.PRS'))
# Karate's opponents, raw big-endian (ChaoStgKarate .data 0x1008 to
# 0x1888): lbl_71_data_1008's 10-byte rows, lbl_71_data_1118's points (8
# u16 a row) and lbl_71_data_12D8's looks (0x34 bytes a row); the stage
ASSETS.append(('ChaoStgKarate.prs', 'rodata:5:1008:1888:880', 'BT_KARATE_RIVALS.PRS'))
# Karate's moves (lbl_71_data_168A0, 53 of 0x2c bytes, raw big-endian):
# link frames (u16, a pad), the Chao motion (s32, Battle's 622-entry table),
# eye and mouth (s32, -1 the Chao's own), a mark and the speed (f32), and up
# to four hit frames (f32, -1 none)
ASSETS.append(('ChaoStgKarate.prs', 'rodata:5:168A0:171BC:91C', 'BT_KARATE_MOVES.PRS'))
ASSETS.append(('ChaoStgKarate.prs', 'land:5:67D34:al_bt_stg_karate_tex', 'BT_KARATE_LAND.PRS'))
# Battle's 2P layouts of stages the Dreamcast has but plays alone in 2P
# (step 10). their objects' ids are the Dreamcast's: an id past a stage's
# list is skipped (set_entry_kind). Battle's _2P_S halves too, where it has
# them (not for 10 and 25, whose _2P_U are leftovers: battle_2p_map.md, 2.3).
# Egg Quarters' 92 is Big the Cat on the Dreamcast, a ring in Battle
for stage in (4, 8, 10, 25, 26, 30, 40, 44):
    for kind in ('u',) if stage in (10, 25) else ('s', 'u'):
        ASSETS.append((f'set{stage:04d}_2p_{kind}.bin', 'set:92=0' if stage == 26 else 'set',
                       f'SET{stage:04d}_2P_{kind.upper()}.BIN'))
# Battle's new 2P stages, each a variant of a Dreamcast stage
# (engine/dc/ultimate/battle_stage.c): its land (from its stgNND module) on
# its LANDTXnn, its cameras (STGnnCAM, every word from big-endian) and its
# 2P layouts. 57 Metal Harbor 2P plays on stg10 (battle_2p_map.md, 3.2)
# Battle's 2P intro places (main.dol 0x80193710, file 0x190710: the
# Dreamcast's sonic_intros and the rest, src/stage/stage.c, with Battle's
# stages): six tables in the Dreamcast's order, Sonic, Shadow, Knuckles,
# Rouge, Eggman's and Tails's mechs, each ending at stage 91; 32-byte
# records (s16 stage, s16 two turns, a pad, six floats), little-endian
ASSETS.append(('main.dol', 'intros:190710:190FF0', 'BT_INTROS.BIN'))
# and its start places (main.dol file 0x18DCBC: the Dreamcast's sonic_starts
# and the rest): nine tables in the Dreamcast's order (Sonic, Shadow,
# Knuckles, Rouge, Tails, Eggman's and Tails's mechs, Super Sonic and Super
# Shadow), each ending at stage 91; 44-byte records (s16 stage, s16 three
# turns: one player, player 0, player 1; nine floats), little-endian
ASSETS.append(('main.dol', 'starts:18DCBC:18F20C', 'BT_STARTS.BIN'))
# each: its land in stgNND (section 5), the PVM it textures from (its own
# LANDTXnn, or a Dreamcast one: 56 has stage 29's, 58 stage 11's) and how
# that converts (VQ where 16-bit would outgrow WORK_AREA); 53's land isn't
# found yet, and 52's and 54's (5:176AE8, 5:106704) take 3.4 and 2.5 MB,
# past battle_stage.c's room (battle_2p_map.md)
BATTLE_STAGES = {
    46: ('435AC', 'landtx46', 'gvmvq'), 47: ('82314', 'landtx47', 'gvmvq'),
    48: ('7BF0C', 'landtx48', 'gvmvq'), 49: ('27B1C', 'landtx49', 'gvm'),
    50: ('1BED4', 'landtx50', 'gvm'), 51: ('2DDF4', 'landtx51', 'gvm'),
    55: ('17FE0', 'landtx55', 'gvmvq'), 56: ('21F8C', 'landtx29', None),
    57: ('136FDC', 'landtx57', 'gvm'), 58: ('1E348', 'landtx11', None),
    59: ('9FCBC', 'landtx59', 'gvmvq'), 54: ('106704', 'landtx54', 'gvmvq'),
    52: ('176AE8', 'landtx52', 'gvmvq')}
# the textures each one's land list gains: the Dreamcast stage's objects take
# these by name from its land's list (texture_load_shared), and Battle's land
# lacks them, as Battle moved them to the stage's objtex_stgnn (the archive
# each comes from here). Read from the base stages' texture groups against
# the Battle lands (ULTIMATE.md, "Battle's 2P stages as variants")
HIDDEN_BASE = ('objtex_stg47', 'kd_hb_ami2 kd_hb_hasira3 kd_hb_hasira4 kd_hb_hasira5 kd_hb_kabe1 '
               'kd_hb_kabe2 kd_hb_kage1 kd_hb_saku1 kd_hb_sekihi1 kd_hb_sekihi3 kd_hb_sekihi5')
BATTLE_LAND_EXTRAS = {
    46: ('landtx18', 'kd_dl_kao1_vq'),
    47: HIDDEN_BASE, 48: HIDDEN_BASE,
    49: ('objtex_stg49', 'pum128_10 pum128_20'),
    50: ('objtex_stg50', 'mad128_1 meteo128_10 meteo128_5 meteo256_7 meteo32_1 space128_5 '
         'space256_5'),
    51: ('objtex_stg51', 'pr128_5 pr128_7 pr64_15 pr64_17 pr64_19 pr64_21'),
    55: ('objtex_stg55', 'miu128_cg005 miu128_cg007 miu128_cg009 miu128_cg010 miu128_cg011 '
         'miu128_cg016 miu128_cg017 miu128_cg022 miu256_cg004 miu512_cg001 miu512_cg003 '
         'miu64_cg004 miu64_cg005 miu64_cg008 miu64_cg009 miu64_cg010 miu64_cg012'),
    59: ('objtex_stg25', 'kd_dc_sekizo1'),
    52: ('objtex_stg52', 'scity32_14'),
    54: ('objtex_stg54', 'kd_pc_ami2 kd_pc_door1 kd_pc_eggentotu1 kd_pc_hasira1 kd_pc_hasira3 '
         'kd_pc_hasira5 kd_pc_hebi2 kd_pc_kabe4 kd_pc_mon1 kd_pc_mon2 kd_pc_slope1 kd_pc_yuka1')}
# a layout's object ids where Battle's module lists its objects otherwise
# than the base's: 54 Grind Race's list (73, its removed kinds RING) puts
# SHIP at 70, Pyramid Cave's at 88; every other id its layouts use agrees
BATTLE_SET_REMAP = {54: {70: 88}}
# the ones whose lights differ from their base's (the rest are the same
# bytes), as BT_STGnn_LIGHT.BIN (battle_stage.c battle_stage_light)
BATTLE_OWN_LIGHTS = (54, 58)
# their layouts as the disc has them: the Dreamcast reads a 2P stage's
# plain layout where it has no 2P one (src/object/set.c)
BATTLE_SETS = {52: ('s', 'u'), 54: ('s', 'u'), 55: ('s', 'u'), 56: ('s', 'u'),
               57: ('2p_s', '2p_u'), 59: ('s', 'u')}
for stage, (land, pvm, textures) in BATTLE_STAGES.items():
    archive, extras = BATTLE_LAND_EXTRAS.get(stage, (None, ''))
    extras = '+'.join(extras.split())
    # their vertices as colours alone (landblob.py --color-only), as Battle
    # draws them: 52's land takes 2.4 MB so, 3.4 MB with made-up normals
    ASSETS.append((f'stg{stage}D.rel', f'landcolor:5:{land}:{pvm}:{extras}', f'BT_LAND{stage}.PRS'))
    if textures:
        ASSETS.append((f'{pvm}.prs', f'{textures}:{archive}:{extras}' if archive else textures,
                       f'{pvm.upper()}.PRS'))
    # the cameras as BT_STGnnCAM: the Dreamcast's bosses hold STG53CAM to
    # STG55CAM
    ASSETS.append((f'stg{stage}cam.prs', 'swap32prs', f'BT_STG{stage}CAM.PRS'))
    if stage in BATTLE_OWN_LIGHTS:
        ASSETS.append((f'stg{stage}_light.bin', 'swap32', f'BT_STG{stage}_LIGHT.BIN'))
    remap = '+'.join(f'{a}={b}' for a, b in BATTLE_SET_REMAP.get(stage, {}).items())
    for kind in BATTLE_SETS.get(stage, ('2p_s', '2p_u', 's', 'u')):
        ASSETS.append((f'set{stage:04d}_{kind}.bin', f'set:{remap}' if remap else 'set',
                       f'SET{stage:04d}_{kind.upper()}.BIN'))
# Battle's 2P stage select (engine/dc/ultimate/battle_versus.c, in the
# versus select's list of stages): battleB's art (each stage's picture,
# 128 x 128; its name, a 255 x 50 strip, five to a texture, Japanese and
# English; the tier labels and the lock), advertiseD's 117 cells on it (data
# 0x205B70, NJS_TEXANIMs of s16) and its stage table (data 0x204EF8:
# int32 [type 3][tier 4][slot 3][stage, picture cell, Japanese name cell,
# English name cell], a stage of -1 empty; battle_2p_map.md, 2.3)
ASSETS.append(('battleB.prs', 'gvmvq', 'BT_BATTLEB.PRS'))
# the types' tabs: batadvPlayer's race, hunt and shoot icons and its ring
ASSETS.append(('batadvPlayer.prs', 'gvmsome:15+12+17+11', 'BT_2P_ICONS.PRS'))
ASSETS.append(('advertiseD.rel', 'rodata:5:205B70:206494:0', 'BT_2P_CELLS.PRS'))
ASSETS.append(('advertiseD.rel', 'words:5:204EF8:205138', 'BT_2P_STAGES.PRS'))
# Battle's costumes for Sonic and Shadow (COSTUME_BATTLE, player/sonic.c):
# its SONIC1 and SHADOW1 model files (the Dreamcast's chunk models and
# layout, each field from big-endian: mdlfile.py) and their textures
for name in ('sonic1', 'shadow1'):
    ASSETS.append((f'{name}mdl.prs', 'mdl', f'BT_{name.upper()}MDL.PRS'))
    ASSETS.append((f'{name}tex.prs', 'gvm', f'BT_{name.upper()}TEX.PRS'))
# and Eggman's walker's (EWALK2), which lacks the gun, its muzzle and the
# aim's slot that walker.c's draw reads (Battle loads it alone): the gun
# of Battle's own walker (EWALKMDL slot 258, the muzzle 257 inside it) is
# grafted on, its textures EWALK2TEX lacks appended by name, and EWALK2's
# own aim node listed as 271 (mdlfile.py graft)
EWALK2_EXTRA_TEXTURES = 'ew13+eww05+eww06+eww09+ew_all'
ASSETS.append(('ewalk2mdl.prs', 'mdl:ewalk2', 'BT_EWALK2MDL.PRS'))
ASSETS.append(('ewalk2tex.prs', 'gvm:ewalktex:' + EWALK2_EXTRA_TEXTURES, 'BT_EWALK2TEX.PRS'))
# Battle's hidden karts (engine/dc/ultimate/kart_alt.c; handoff
# kart_alt_drivers): its kart textures, the six karts from CartD (by slot,
# Sonic, Knuckles, Tails, Eggman, Shadow, Rouge; CART_MODEL_SONIC on), and
# the kart menu's HIDE portraits
ASSETS.append(('kartExModel.prs', 'gvm', 'BT_KARTEX_TEX.PRS'))
ASSETS.append(('CartD.rel', 'objects:5:2C92D0,5:2B6EEC,5:2D0200,5:2AD3DC,5:2C0444,5:2A39D0',
               'BT_KART_ALT.PRS'))
ASSETS.append(('kartRace.prs', 'gvmsome:14-14', 'BT_KARTRACE_SPRX.PRS'))
# Karate's menu cells (lbl_71_data_1980, 35 NJS_TEXANIMs of s16, on
# al_karate_adv_tex): the title, the headers, the mode and level labels,
# the frames, A Ok and B Cancel
ASSETS.append(('ChaoStgKarate.prs', 'rodata:5:1980:1C3C:0', 'BT_KARATE_MENU.PRS'))
# its match art (lbl_71_data_CA8, 41 NJS_TEXANIMs on al_karate_adv_tex):
# the plates and gauges, Zeal, and the captions ('1' to '3' BATTLE, SEMI
# FINAL, FINAL, FIGHT, MATCH OVER, TIME OUT, WIN, LOSE, DRAW, GRAND CHAMPION)
ASSETS.append(('ChaoStgKarate.prs', 'rodata:5:CA8:FDC:0', 'BT_KARATE_HUD.PRS'))
# Battle's own Chao motions: its motion table's entries 576 to 621 (the
# Dreamcast's table has 576; those match it entry for entry), raw
# big-endian (lbl_59_data_2EB360 + 576 * 28), and their motions, which
# ChaoMotionsD holds (section 4, at these offsets, by entry)
ASSETS.append(('ChaoMain.prs', 'rodata:5:2EF260:2EF768:508', 'BT_CHAO_MOTION_TABLE.PRS'))
CHAO_MOTIONS = ('61300,61744,61EE8,71F54,629BC,63300,63A54,646E8,64E0C,654F8,65E5C,'
                '66820,66E14,67438,67AAC,68E38,69894,6B560,6B560,6A020,6AFCC,6BEF4,'
                '6C390,6CD6C,6D7C8,6E580,6DEA4,6F1EC,6FB20,715A8,70E9C,70980,702B4,'
                '702B4,75554,75554,74738,77910,7892C,7A550,61744,300A4,300A4,10A24,'
                '77910,E58C')
ASSETS.append(('ChaoMotionsD.rel', 'motions:4:' + CHAO_MOTIONS, 'BT_CHAO_MOTIONS.PRS'))
# Battle's 2P music (step 10): its new 2P stages' and menu's tracks, as
# Battle has them (re-encoding with ffmpeg's ADX encoder would drop the
# loop points the game plays them by)
# Battle's hats (ULTIMATE.md, hats): its AL_BODY's hat textures (69 to 95,
# alo_mask_*) at their own ids, and kinds 3 to 15's loose and worn models
# (ChaoMain .data; ~/.local/state/sa2-ultimate/hats_map.md): for each kind
# its loose object then its worn objects (the pan's three)
ASSETS.append(('al_body.prs', 'gvmsome:69-95', 'AL_BT_HAT_TEX.PRS'))
BATTLE_HATS = [  # kind, loose, worn...
    (3, '23E9B0', ['235A98']), (4, '23F17C', ['236560']), (5, '23F80C', ['236CBC']),
    (6, '23FDC8', ['237364']), (7, '240900', ['237E40']), (8, '240BBC', ['23826C']),
    (9, '2418A0', ['238E20', '238FC8', '2390E0']), (10, '2422B8', ['239C90']),
    (11, '2434F4', ['23AA48']), (12, '23B9F0', ['23B9F0']), (13, '23C998', ['23C998']),
    (14, '23D940', ['23D940']), (15, '242A9C', ['23DFBC'])]
ASSETS.append(('ChaoMain.prs', 'objects:--tex-offset=69,' + ','.join(
    f'5:{o}' for _, loose, worn in BATTLE_HATS for o in [loose] + worn), 'BT_HATS.PRS'))
# Battle's new garden goods (ULTIMATE.md, Battle's goods; hats_map.md
# sections 2.1 to 2.3): the fruits the Dreamcast has not (Strong, Tasty,
# Mushroom, Mint candy, Grapes), the seeds of its seven trees, and the five
# trees the Dreamcast has not (Strong, Tasty, Round, Triangle, Square; a
# sapling, grown and dead model each), from ChaoMain; their textures are
# AL_OBJECT's, renumbered 0 on in GOODS_TEXTURES' order
GOODS_TEXTURES = (38, 43, 19, 20, 47, 48, 18, 50, 51, 49, 52, 53, 54,
                  61, 62, 66, 67, 59, 60, 68, 69, 70, 71)
GOODS_OBJECTS = (
    # fruit: Strong, Tasty, Mushroom, Mint candy, Grapes
    '3473B4', '347D94', '34F0EC', '34F914', '34FF28',
    # seeds: Strong, Tasty, Hero, Dark, Round, Triangle, Square
    '3674CC', '367A90', '367FEC', '3685C4', '368A4C', '368EEC', '3694D4',
    # trees, sapling / grown / dead: Strong, Tasty, Round, Triangle, Square
    '3508A8', '351168', '351A1C', '352D14', '35400C', '355304',
    '35A1C8', '35AC74', '35B704', '35C1F4', '35CCE0', '35D7C0',
    '35E538', '35F2D0', '36002C')
ASSETS.append(('ChaoMain.prs', 'objects:--tex-map=' + '-'.join(map(str, GOODS_TEXTURES)) + ',' +
               ','.join(f'5:{o}' for o in GOODS_OBJECTS), 'BT_GOODS.PRS'))
ASSETS.append(('al_object.prs', 'gvmsome:' + '+'.join(map(str, GOODS_TEXTURES)),
               'AL_BT_GOODS_TEX.PRS'))
# Battle's jewel and metal environment maps (al_body 18 to 32 for its
# textures 1 to 15, 33 for 16, 34 its shiny map): the Dreamcast tints its
# ten maps for its own fifteen jewels, and has no black, lime, metal or
# glass (ULTIMATE.md, Battle's jewels)
# and after them a plain white texture, on which a monotone Chao's body
# draws its colour (Battle draws it untextured: fn_59_3080 mode 9)
# Battle's shine (34) sits at 9, where the Dreamcast's shiny pass names its
# texture (chao/body.c SHINY_TEXTURE), so the pass shines with it
ASSETS.append(('al_body.prs', 'gvmsome:' + '+'.join(map(str, list(range(18, 27)) + [34] +
                                                       list(range(27, 34)))) + ',white',
               'AL_BT_JEWEL_TEX.PRS'))
# Battle's menu theme pictures (followups_research.md, 2): 8 tiles each as
# the Dreamcast's backdrop lays them (menu_draw.c tile_corners), Japanese
# and English (_e), drawn by engine/dc/ultimate/theme_bg.c in place of the
# tinted backdrop; the default theme keeps the Dreamcast's
for theme in ('amy', 'omochao', 'eggman', 'knuckles', 'maria', 'rouge', 'shadow',
              'secretary', 'sonic', 'tails'):
    for suffix in ('', '_e'):
        ASSETS.append((f'BG_{theme}{suffix}.prs', 'gvm', f'BT_BG_{theme.upper()}{suffix.upper()}.PRS'))
for track in ('ce', 'hb', 'ig', 'mh', 'opng', 'pc', 'rh', 'sel', 'so', 'wb', 'wj'):
    ASSETS.append((f'btl_{track}.adx', 'raw', f'BTL_{track.upper()}.ADX'))
for track in ('sl', 'gm', 'dr', 'wn', 'ls', 'ch', 'cv'):
    ASSETS.append((f'c_btl_{track}.adx', 'raw', f'C_BTL_{track.upper()}.ADX'))
# Battle's Chao text, in the Dreamcast's five languages: the Kindergarten's
# rooms (Fo the Fortune-Telling House, FoName its lucky names, Bl the Black
# Market, He the Health Center's chart, Co the corridor's doors, Pr the
# principal), items and warnings
for base in ('MsgAlKinderFo', 'MsgAlKinderBl', 'MsgAlKinderHe', 'MsgAlKinderCo',
             'MsgAlKinderPr', 'MsgAlItem', 'MsgAlWarn'):
    for language in LANGUAGES:
        ASSETS.append((f'{base}_{language}.prs', 'msg', f'{base.upper()}_{language.upper()}.PRS'))
# the lucky names come in English and Japanese only: the other languages
# take the English list
for language in LANGUAGES:
    ASSETS.append((f'MsgAlKinderFoName_{"j" if language == "j" else "e"}.prs', 'msg',
                   f'MSGALKINDERFONAME_{language.upper()}.PRS'))


def module_name(data):
    """the scratch name for a module's bytes: a raw REL (its header a small
    id, then two zero links) as .rel, else PRS-packed, as .prs"""
    import struct as _struct
    raw = len(data) > 12 and _struct.unpack_from('>I', data, 0)[0] < 0x1000 and data[4:12] == bytes(8)
    return 'module.rel' if raw else 'module.prs'


def convert(kind, data, scratch, number=0, fetch=None):
    """fetch(name) gives another Battle file's bytes"""
    if kind.startswith('gvmsome:'):
        # a GVM's textures FIRST to LAST alone, as 0 on: Battle's AL_BODY's
        # hat textures (its body textures' palettes this reader can't take)
        spec = kind.split(':')[1]
        # a trailing ,white adds a plain white 8 x 8 texture after them
        spec, _, extra = spec.partition(',')
        if '+' in spec:
            # ids as 18+19+20: those alone, in that order
            ids = [int(v) for v in spec.split('+')]
        else:
            first, last = (int(v) for v in spec.split('-'))
            ids = list(range(first, last + 1))
        source = scratch / 'in.prs'
        source.write_bytes(data)
        every = gvm.read_gvm(gvm.load_prs(source), ids)
        textures = [every[i] for i in ids]
        if extra == 'white':
            textures.append((0, 'white', 0, [[(255, 255, 255, 255)] * 8 for _ in range(8)], 8, 8))
        # numbered 0 on, as the PVM loader takes them
        textures = [(i,) + t[1:] for i, t in enumerate(textures)]
        pvm = scratch / 'out.pvm'
        pvm.write_bytes(gvm.write_pvm(textures, number))
        out = scratch / 'out.prs'
        subprocess.run([str(PRSKIT), 'compress', str(pvm), str(out)], check=True)
        return out.read_bytes()
    if kind.split(':')[0] in ('gvm', 'gvmvq'):
        # gvmvq: square textures of 64 and up as VQ (gvm.encode_pvr_vq), as
        # the Dreamcast's stage textures are, at about an eighth of 16 bits.
        # gvm:ARCHIVE:NAMES appends ARCHIVE's textures NAMES (joined by +)
        kind, _, extra = kind.partition(':')
        source = scratch / 'in.prs'
        source.write_bytes(data)
        textures = gvm.read_gvm(gvm.load_prs(source))
        if extra:
            archive, names = extra.split(':')
            source.write_bytes(fetch(archive + '.prs'))
            other = {t[1].lower(): t for t in gvm.read_gvm(gvm.load_prs(source))}
            for name in names.split('+'):
                textures.append((len(textures),) + other[name.lower()][1:])
        pvm = scratch / 'out.pvm'
        pvm.write_bytes(gvm.write_pvm(textures, number, 64 if kind == 'gvmvq' else 0))
        out = scratch / 'out.prs'
        subprocess.run([str(PRSKIT), 'compress', str(pvm), str(out)], check=True)
        return out.read_bytes()
    if kind.startswith(('land:', 'landcolor:')):
        form, section, offset, pvm, *extras = kind.split(':')
        if form == 'landcolor':
            extras = ['--color-only', *extras]
        module = scratch / module_name(data)
        module.write_bytes(data)
        out = scratch / 'land.prs'
        subprocess.run([sys.executable, '-I', str(Path(__file__).resolve().parent / 'landblob.py'),
                        str(module), f'{section}:{offset}', pvm, str(out), *extras], check=True,
                       stdout=subprocess.DEVNULL)
        return out.read_bytes()
    if kind.startswith('objects:'):
        module = scratch / module_name(data)
        module.write_bytes(data)
        out = scratch / 'objects.prs'
        subprocess.run([sys.executable, '-I', str(Path(__file__).resolve().parent / 'objblob.py'),
                        str(module), str(out), *kind[len('objects:'):].split(',')], check=True,
                       stdout=subprocess.DEVNULL)
        return out.read_bytes()
    if kind.startswith('motions:'):
        _, section, offsets = kind.split(':')
        # ChaoMotionsD comes as a plain .rel, not PRS-packed
        module = scratch / 'module.rel'
        module.write_bytes(data)
        out = scratch / 'motions.prs'
        subprocess.run([sys.executable, '-I', str(Path(__file__).resolve().parent / 'motionblob.py'),
                        str(module), str(out), section, *offsets.split(',')], check=True,
                       stdout=subprocess.DEVNULL)
        return out.read_bytes()
    if kind.split(':')[0] == 'set':
        # a SET layout: a count and 28 bytes, then 32-byte entries (u16 id,
        # three s16 angles, six floats), each field from big-endian. set:A=B
        # (joined by +) turns object id A into B, its high flag bits kept
        remap = dict(tuple(int(v) for v in pair.split('='))
                     for pair in kind.partition(':')[2].split('+') if pair)
        out = bytearray(data)
        count = struct.unpack_from('>I', data, 0)[0]
        struct.pack_into('<I', out, 0, count)
        for i in range(count):
            at = 32 + i * 32
            words = list(struct.unpack_from('>4H', data, at))
            words[0] = words[0] & 0xf000 | remap.get(words[0] & 0xfff, words[0] & 0xfff)
            struct.pack_into('<4H', out, at, *words)
            struct.pack_into('<6f', out, at + 8, *struct.unpack_from('>6f', data, at + 8))
        return bytes(out)
    if kind.split(':')[0] == 'mdl':
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import mdlfile
        packed = scratch / 'in.prs'
        packed.write_bytes(data)
        converted = mdlfile.convert(gvm.load_prs(packed))[0]
        if kind == 'mdl:ewalk2':
            packed.write_bytes(fetch('ewalkmdl.prs'))
            source = mdlfile.convert(gvm.load_prs(packed))[0]
            names = []
            for archive in ('ewalktex.prs', 'ewalk2tex.prs'):
                packed.write_bytes(fetch(archive))
                names.append([t[1] for t in gvm.read_gvm(gvm.load_prs(packed))])
            own = names[1] + EWALK2_EXTRA_TEXTURES.split('+')
            texture_map = {i: own.index(n) for i, n in enumerate(names[0]) if n in own}
            converted = mdlfile.graft(converted, source, 258, [257], [(271, (0, 0, 2, 2))],
                                      texture_map)
        plain = scratch / 'mdl.bin'
        plain.write_bytes(converted)
        out = scratch / 'mdl.prs'
        subprocess.run([str(PRSKIT), 'compress', str(plain), str(out)], check=True)
        return out.read_bytes()
    if kind == 'swap32':
        # a file of 32-bit words (a light file's floats), each from big-endian
        raw = bytearray(data)
        for at in range(0, len(raw) - 3, 4):
            raw[at:at + 4] = raw[at:at + 4][::-1]
        return bytes(raw)
    if kind == 'swap32prs':
        # a PRS'd file of 32-bit words (a camera file's ints and floats):
        # each word from big-endian, packed again
        packed = scratch / 'in.prs'
        packed.write_bytes(data)
        raw = bytearray(gvm.load_prs(packed))
        for at in range(0, len(raw) - 3, 4):
            raw[at:at + 4] = raw[at:at + 4][::-1]
        plain = scratch / 'words.bin'
        plain.write_bytes(bytes(raw))
        out = scratch / 'words.prs'
        subprocess.run([str(PRSKIT), 'compress', str(plain), str(out)], check=True)
        return out.read_bytes()
    if kind.startswith('starts:'):
        _, start, end = kind.split(':')
        out = bytearray()
        for at in range(int(start, 16), int(end, 16), 44):
            out += struct.pack('<4h9f', *struct.unpack_from('>4h', data, at),
                               *struct.unpack_from('>9f', data, at + 8))
        return bytes(out)
    if kind.startswith('intros:'):
        _, start, end = kind.split(':')
        out = bytearray()
        for at in range(int(start, 16), int(end, 16), 32):
            stage, a0, a1 = struct.unpack_from('>3h', data, at)
            out += struct.pack('<3h2x6f', stage, a0, a1, *struct.unpack_from('>6f', data, at + 8))
        return bytes(out)
    if kind == 'raw':
        return data
    if kind == 'market':
        module = scratch / module_name(data)
        module.write_bytes(data)
        rel_data = gvm.load_prs(module)
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import rel as rel_module
        _info, table, _imports = rel_module.parse(rel_data)
        base = next(t['offset'] for t in table if t['index'] == 4)
        out = bytearray(bytes(n for _, n in MARKET_CATEGORIES).ljust(8, b'\0'))
        for start, count in MARKET_CATEGORIES:
            for i in range(count):
                buy, sell, emblems, name, desc, pad = struct.unpack_from(
                    '>iihhhh', rel_data, base + start + i * 16)
                out += struct.pack('<iihhhh', buy, sell, emblems, name, desc, pad)
        raw = scratch / 'market.bin'
        raw.write_bytes(bytes(out))
        packed = scratch / 'market.prs'
        subprocess.run([str(PRSKIT), 'compress', str(raw), str(packed)], check=True)
        return packed.read_bytes()
    if kind.startswith(('rodata:', 'words:')):
        # bytes of a module's section, from START to END. rodata: the first
        # BYTES as they are, the rest as big-endian s16, which become
        # little-endian. words: all as 32-bit words (ints, floats)
        if kind.startswith('words:'):
            _, section, start, end = kind.split(':')
            raw_bytes = 'words'
        else:
            _, section, start, end, raw_bytes = kind.split(':')
        module = scratch / module_name(data)
        module.write_bytes(data)
        rel_data = gvm.load_prs(module)
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import rel as rel_module
        _info, table, _imports = rel_module.parse(rel_data)
        base = next(t['offset'] for t in table if t['index'] == int(section))
        chunk = bytearray(rel_data[base + int(start, 16):base + int(end, 16)])
        if raw_bytes == 'words':
            for at in range(0, len(chunk) - 3, 4):
                chunk[at:at + 4] = chunk[at:at + 4][::-1]
        else:
            for at in range(int(raw_bytes, 16), len(chunk) - 1, 2):
                chunk[at:at + 2] = chunk[at:at + 2][::-1]
        raw = scratch / 'rodata.bin'
        raw.write_bytes(bytes(chunk))
        out = scratch / 'rodata.prs'
        subprocess.run([str(PRSKIT), 'compress', str(raw), str(out)], check=True)
        return out.read_bytes()
    if kind == 'msgbin':
        # a string file as the msg kind's, but not PRS-packed on the disc
        source = scratch / 'in.prs'
        raw_in = scratch / 'in.bin'
        raw_in.write_bytes(data)
        subprocess.run([str(PRSKIT), 'compress', str(raw_in), str(source)], check=True)
        data = source.read_bytes()
        kind = 'msg'
    if kind == 'msg':
        # a string file: a table of each string's offset, then the strings.
        # the Dreamcast reads the table little-endian, Battle wrote it big
        source = scratch / 'in.prs'
        source.write_bytes(data)
        text = bytearray(gvm.load_prs(source))
        first = struct.unpack_from('>I', text, 0)[0]
        for at in range(0, first, 4):
            struct.pack_into('<I', text, at, struct.unpack_from('>I', text, at)[0])
        raw = scratch / 'out.bin'
        raw.write_bytes(bytes(text))
        out = scratch / 'out.prs'
        subprocess.run([str(PRSKIT), 'compress', str(raw), str(out)], check=True)
        return out.read_bytes()
    raise ValueError(kind)


def main(argv):
    disc = gcdisc.Disc(argv[1])
    if disc.game_id() not in ('GSBJ8P', 'GSNE8P', 'GSNP8P'):
        raise SystemExit(f'{argv[1]}: not a Sonic Adventure 2: Battle disc ({disc.game_id()})')
    files = disc.files()
    out = Path(argv[2])
    (out / 'SONIC2').mkdir(parents=True, exist_ok=True)
    lines = []

    def fetch(name):
        match = next((path for path in files if path.lower() == name.lower()), None)
        if match is None:
            raise SystemExit(f'{name}: not on the Battle disc')
        return disc.read(*files[match])
    with tempfile.TemporaryDirectory() as scratch:
        for source, kind, name in ASSETS:
            match = next((path for path in files if path.lower() == source.lower()), None)
            if match is None:
                raise SystemExit(f'{source}: not on the Battle disc')
            offset, size = files[match]
            target = out / 'SONIC2' / name
            target.write_bytes(convert(kind, disc.read(offset, size), Path(scratch), len(lines),
                                       fetch))
            lines.append(f'SONIC2/{name}={target}')
    (out / 'files.txt').write_text('\n'.join(lines) + '\n')
    print(f'{len(lines)} Battle assets in {out}')


if __name__ == '__main__':
    main(sys.argv)
