# Builds AICAflow's SH4 library and its Shinobi layer with the port's flags,
# from the tree's root:
#
#   make -f engine/dc/aicaflow/aicaflow.mk AICAFLOW=/path/to/AICAflow
#
# make dc doesn't read this file: dc.mk runs it in an AICAFLOW build, links
# the library into each image and RESIDENT into the main executable. The
# check goal runs the layer on the PC, against a stand-in for the SDK over
# AICAflow's software sound chip (test/fake_shinobi.c)
AICAFLOW ?= $(error set AICAFLOW to an AICAflow checkout)
SH_ELF ?= tools/sh-elf
OUT := build/aicaflow

# config/gcc.mk, whose GCCFLAGS the port's objects take, needs this
quoted = '$(subst ','\'',$1)'
include config/gcc.mk

LAYER := engine/dc/aicaflow
AF := $(AICAFLOW)/driver
AF_INCLUDES := -I$(AF)/host/shim -I$(AF)/sh4/include -I$(AF)/include -I$(AF)/format/include \
	-I$(AF)/splash/src -I$(AF)/splash/generated
# the SH4 library's sources, less dsp_prefabs.c, which only the splash calls
AF_SOURCES := $(addprefix $(AF)/sh4/src/,allocator.c bank.c dma.c dsp.c dsp_scene.c flow.c instance.c \
	ipc.c scene.c seek.c stream.c) $(AF)/format/src/codec.c $(AF)/common/firmware.c
# the layer, and AICAflow in place of the SDK's sound library, which embeds
# AICAflow's firmware (aicaflow_sound.h)
SOURCES := $(AF_SOURCES) $(LAYER)/aicaflow_shinobi.c $(LAYER)/aicaflow_sound.c $(LAYER)/mw_afx.c \
	$(LAYER)/sfx.c $(LAYER)/sequences.c
# AICAflow's splash at the end of the logos (splash.h): the layer's picture,
# and AICAflow's DSP prefabs and the bank and flow of its sound, which work
# their coefficients out with the layer's math.h (include/math.h)
SOURCES += $(AF)/sh4/src/dsp_prefabs.c $(AF)/splash/generated/splash_assets.c $(LAYER)/splash.c
# the splash's sound and the game's effect programs (fx_program.h), which the
# main executable links whole, outside the library (dc.mk's
# DC_AICAFLOW_RESIDENT says why)
RESIDENT_SOURCES := $(AF)/splash/src/splash_audio.c $(LAYER)/fx_program.c
# realloc: see afx_shinobi_realloc in aicaflow_shinobi.c
DEFINES := -DAFX_HOST_THREADS=0 -DAFX_HOST_G2_LOCK=1 -DAFX_HOST_STREAM_CLOCK_MS=64 -DAFX_NO_FILE_IO -Drealloc=afx_shinobi_realloc
FLAGS = $(GCCFLAGS) -Os $(GCC_LTO) $(DEFINES) -I$(LAYER)/include -Isdk/include -I. $(AF_INCLUDES) \
	--embed-dir=$(AICAFLOW)/firmware
# AICAflow's decoding of ADX's blocks in SH-4 assembly, which
# sdk/sofdec/adx_dcd3.c's port calls. GNU as assembles it, outside the
# link-time compile, as dc.mk assembles engine/dc/divide.s
ASSEMBLY := $(AF)/sh4/src/adx_sh4.s
OBJECTS := $(addprefix $(OUT)/,$(notdir $(SOURCES:.c=.o) $(ASSEMBLY:.s=.o)))
RESIDENT := $(addprefix $(OUT)/,$(notdir $(RESIDENT_SOURCES:.c=.o)))

all: $(OUT)/libaicaflow.a $(RESIDENT)

# the objects' commands and the checkout they compile, kept as dc.mk keeps a
# .cmd file: a change to either compiles the objects again, and so does a
# change to the toolchain, whose stamp make dc keeps (dc.mk's GCC_ID)
COMMAND := $(OUT)/command.txt
DEPFLAGS := -MMD -MP
COMMAND_TEXT = $(SH_ELF) $(FLAGS) $(DEPFLAGS) $(GAS_CHECKS) $(abspath $(AICAFLOW))
ifneq ($(file <$(COMMAND)),$(COMMAND_TEXT))
$(shell mkdir -p $(OUT))
$(file >$(COMMAND),$(COMMAND_TEXT))
endif
REBUILD := $(COMMAND) $(wildcard build/tools/gcc.id)

define compile
$(OUT)/$(notdir $(1:.c=.o)): $1 $(REBUILD)
	$(SH_ELF)/bin/sh-elf-gcc $$(FLAGS) $(DEPFLAGS) -frandom-seed=$(notdir $1) -c $$< -o $$@
endef
-include $(foreach source,$(SOURCES) $(RESIDENT_SOURCES),$(OUT)/$(notdir $(source:.c=.d)))
$(foreach source,$(SOURCES) $(RESIDENT_SOURCES),$(eval $(call compile,$(source))))
$(OUT)/adx_sh4.o: $(ASSEMBLY) $(REBUILD)
	$(SH_ELF)/bin/sh-elf-as $(GAS_CHECKS) --little -o $@ $<
$(OUT)/aicaflow_sound.o: $(AICAFLOW)/firmware/aicaflow.drv

$(OUT)/libaicaflow.a: $(OBJECTS)
	rm -f $@
	$(SH_ELF)/bin/sh-elf-gcc-ar rcsD $@ $(OBJECTS)

# The same sources and the layer on the PC, running AICAflow's console checks.
# The software chip is AICAflow's PC backend with its platform calls renamed,
# so that the layer's own take their place, and its clock_gettime, so that
# it keeps the fake Shinobi's time
HOSTCC ?= cc
CHECKS := check_commands check_banks check_scenes check_song check_timer check_stream
PLATFORM_CALLS := g2_read_32 g2_write_32 spu_disable spu_enable spu_memload spu_memset spu_dma_transfer \
	asic_request_threaded_handler asic_remove_handler asic_enable asic_disable thd_pass thd_sleep \
	timer_ms_gettime64
HOST := $(OUT)/host
HOSTFLAGS := -std=gnu2x -O1 -g -Wall -Werror -D_GNU_SOURCE -fno-strict-aliasing -pthread
CHIP_FLAGS := $(HOSTFLAGS) $(foreach call,$(PLATFORM_CALLS),-Dafx_host_$(call)=chip_$(call)) \
	-Dclock_gettime=chip_clock_gettime -I$(AF)/host/emu -I$(AF)/host/include -I$(AF)/host/src $(AF_INCLUDES)
CHIP_OBJ := $(HOST)/aica.o $(HOST)/firmware.o $(HOST)/platform.o
# the layer on the PC, over the fake Shinobi's headers
LAYER_CC = $(HOSTCC) $(HOSTFLAGS) -Wno-unused-parameter -DAFX_HOST_THREADS=0 -I$(LAYER)/test/include $(AF_INCLUDES) -I.
# a check of the layer's own, with AICAflow's firmware and the software chip's
# header, whose assets AICAflow validates as it takes them
CHECK_CC = $(LAYER_CC) -DAFX_VALIDATE_ASSETS=1 -Drealloc=afx_shinobi_realloc -Dmain=check_main -I$(AF)/host/emu \
	--embed-dir=$(AICAFLOW)/firmware

$(HOST):
	mkdir -p $@

# Only the renderer paths exercised here need the rest of the SDK.
comma := ,
BRIDGE_LD := $(if $(filter Darwin,$(shell uname)),-Wl$(comma)-dead_strip,-Wl$(comma)--gc-sections)
check_bridge: | $(HOST)
	$(HOSTCC) $(HOSTFLAGS) -ffunction-sections -fdata-sections -DNONMATCHING -DAICAFLOW_SOUND \
		-Wno-pointer-to-int-cast -Wno-int-to-pointer-cast -I. $(AF_INCLUDES) -idirafter sdk/include \
		$(LAYER)/test/check_bridge.c $(BRIDGE_LD) -o $(HOST)/check_bridge
	$(HOST)/check_bridge

check: check_bridge | $(HOST)
	$(MAKE) -C $(AICAFLOW)/driver/host $(CHECKS:%=build/test/src/%.c)
	cd $(HOST) && for source in $(abspath $(AF)/host/emu/aica.c $(AF)/host/src/firmware.c \
			$(AF)/host/src/platform.c); do \
		$(HOSTCC) $(subst -I$(AF),-I$(abspath $(AF)),$(CHIP_FLAGS)) -c $$source || exit 1; done
	# the fake Shinobi on its own: its syRealloc calls the C library's realloc,
	# which the others' -Drealloc renames
	$(LAYER_CC) -c $(LAYER)/test/fake_shinobi.c -o $(HOST)/fake_shinobi.o
	# and with a clock of its own, which moves only as it is read, for the
	# check that counts voices
	$(LAYER_CC) -DFAKE_CLOCK_STEPS=1 -c $(LAYER)/test/fake_shinobi.c -o $(HOST)/fake_shinobi_steps.o
	for name in $(CHECKS); do \
		$(LAYER_CC) -Wno-unused-function -DAFX_VALIDATE_ASSETS=0 -Drealloc=afx_shinobi_realloc -Dmain=check_main \
			$(AF)/host/build/test/src/$$name.c $(AF_SOURCES) $(AF)/sh4/src/dsp_prefabs.c $(LAYER)/aicaflow_shinobi.c \
			$(HOST)/fake_shinobi.o $(CHIP_OBJ) -lm -o $(HOST)/$$name && echo "== $$name" && $(HOST)/$$name || exit 1; done
	# the effects (sfx.c) and the sequences' flows (sequences.c), whose check
	# reads the software chip's voices
	$(CHECK_CC) -idirafter sdk/include $(LAYER)/test/check_sfx.c $(AF_SOURCES) $(LAYER)/aicaflow_shinobi.c $(LAYER)/sfx.c \
		$(LAYER)/sequences.c $(LAYER)/aicaflow_sound.c $(LAYER)/mw_afx.c $(LAYER)/fx_program.c \
		$(HOST)/fake_shinobi_steps.o $(CHIP_OBJ) -lm -o $(HOST)/check_sfx
	echo "== check_sfx" && $(HOST)/check_sfx
	# the effect programs (fx_program.c), whose scenes the check reads back
	# from the software chip's DSP registers
	$(CHECK_CC) $(LAYER)/test/check_fx_program.c $(AF_SOURCES) $(LAYER)/aicaflow_shinobi.c $(LAYER)/fx_program.c \
		$(HOST)/fake_shinobi.o $(CHIP_OBJ) -lm -o $(HOST)/check_fx_program
	echo "== check_fx_program" && $(HOST)/check_fx_program
	# AICAflow's splash (splash.c): its sound on the chip, as the main
	# executable plays it, and its strips into a stand-in for Ninja's call,
	# a frame at a time. It runs in real time, about 12 seconds
	$(CHECK_CC) -I$(SH4ZAM_INCLUDE) $(LAYER)/test/check_splash.c $(AF_SOURCES) $(AF)/sh4/src/dsp_prefabs.c \
		$(RESIDENT_SOURCES) $(AF)/splash/generated/splash_assets.c $(LAYER)/aicaflow_shinobi.c $(LAYER)/splash.c \
		$(HOST)/fake_shinobi.o $(CHIP_OBJ) -lm -o $(HOST)/check_splash
	echo "== check_splash" && $(HOST)/check_splash

clean:
	rm -rf $(OUT)

.PHONY: all check check_bridge clean
