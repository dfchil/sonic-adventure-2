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
OUT ?= build/aicaflow

# config/gcc.mk, whose GCCFLAGS the port's objects take, needs this
quoted = '$(subst ','\'',$1)'
include config/gcc.mk

LAYER := engine/dc/aicaflow
AF := $(AICAFLOW)/driver
AF_INCLUDES := -I$(AF)/host/shim -I$(AF)/sh4/include -I$(AF)/include -I$(AF)/format/include \
	-I$(AF)/splash/src -I$(AF)/splash/generated
# the SH4 library's sources, less dsp_prefabs.c, which only the splash calls
AF_SOURCES := $(addprefix $(AF)/sh4/src/,allocator.c bank.c dma.c dsp.c dsp_scene.c flow.c instance.c \
	ipc.c scene.c stream.c) $(AF)/format/src/codec.c $(AF)/common/firmware.c
# the layer, and AICAflow in place of the SDK's sound library, which embeds
# AICAflow's firmware (aicaflow_sound.h)
SOURCES := $(AF_SOURCES) $(LAYER)/aicaflow_shinobi.c $(LAYER)/aicaflow_sound.c $(LAYER)/mw_afx.c \
	$(LAYER)/sfx.c $(LAYER)/sequences.c
# AICAflow's splash at the end of the logos (splash.h): the layer's picture,
# and AICAflow's DSP prefabs and the bank and flow of its sound, which work
# their coefficients out with the layer's math.h (include/math.h)
SOURCES += $(AF)/sh4/src/dsp_prefabs.c $(AF)/splash/generated/splash_assets.c $(LAYER)/splash.c
# the splash's sound, which the main executable links whole, outside the
# library, so that the logos' overlay calls it there, on the main
# executable's AICAflow, and takes none of its own (dc.mk's
# DC_AICAFLOW_RESIDENT)
RESIDENT_SOURCES := $(AF)/splash/src/splash_audio.c
# the game's effect programs on AICAflow's DSP (fx_program.h), whole in the
# main executable too: the splash's overlay puts the game's effect back as
# the splash's sound gives the DSP up, and finds the main executable's state
RESIDENT_SOURCES += $(LAYER)/fx_program.c
# realloc: see afx_shinobi_realloc in aicaflow_shinobi.c
DEFINES := -DAFX_HOST_THREADS=0 -DAFX_NO_FILE_IO -Drealloc=afx_shinobi_realloc
FLAGS = $(GCCFLAGS) -Os $(GCC_LTO) $(DEFINES) -I$(LAYER)/include -Isdk/include -I. $(AF_INCLUDES) \
	--embed-dir=$(AICAFLOW)/firmware
# SELFTEST=1 adds the layer's hardware self-test, which embeds a bank of
# AICAflow's too (dc.mk's AICAFLOW_SELFTEST)
ifeq ($(SELFTEST),1)
SOURCES += $(LAYER)/selftest.c
FLAGS += -DAICAFLOW_SELFTEST --embed-dir=$(AICAFLOW)/driver/build
endif
# AICAflow's decoding of ADX's blocks in SH-4 assembly, which
# sdk/sofdec/adx_dcd3.c's port calls. GNU as assembles it, outside the
# link-time compile, as dc.mk has it assemble engine/dc's
ASSEMBLY := $(AF)/sh4/src/adx_sh4.s
OBJECTS := $(addprefix $(OUT)/,$(notdir $(SOURCES:.c=.o) $(ASSEMBLY:.s=.o)))
RESIDENT := $(addprefix $(OUT)/,$(notdir $(RESIDENT_SOURCES:.c=.o)))

all: $(OUT)/libaicaflow.a $(RESIDENT)

$(OUT):
	mkdir -p $@

# the objects' commands and the checkout they compile, kept as dc.mk keeps a
# .cmd file: a change to either compiles the objects again, and so does a
# change to the toolchain, whose stamp make dc keeps (dc.mk's GCC_ID)
COMMAND := $(OUT)/command.txt
COMMAND_TEXT = $(SH_ELF) $(FLAGS) $(GAS_CHECKS) $(abspath $(AICAFLOW))
ifneq ($(file <$(COMMAND)),$(COMMAND_TEXT))
$(shell mkdir -p $(OUT))
$(file >$(COMMAND),$(COMMAND_TEXT))
endif
REBUILD := $(COMMAND) $(wildcard build/tools/gcc.id)

define compile
$(OUT)/$(notdir $(1:.c=.o)): $1 $(REBUILD) $(wildcard $(LAYER)/*.h $(LAYER)/include/*.h $(AF)/*/include/aicaflow/*.h \
		$(AF)/include/aicaflow/*.h $(AF)/sh4/src/*.h $(AF)/host/shim/*.h $(AF)/splash/src/*.h \
		$(AF)/splash/generated/*.h) | $(OUT)
	$(SH_ELF)/bin/sh-elf-gcc $$(FLAGS) -frandom-seed=$(notdir $1) -c $$< -o $$@
endef
$(foreach source,$(SOURCES) $(RESIDENT_SOURCES),$(eval $(call compile,$(source))))
$(OUT)/adx_sh4.o: $(ASSEMBLY) $(REBUILD) | $(OUT)
	$(SH_ELF)/bin/sh-elf-as $(GAS_CHECKS) --little -o $@ $<
$(OUT)/aicaflow_sound.o: $(AICAFLOW)/firmware/aicaflow.drv
ifeq ($(SELFTEST),1)
$(OUT)/selftest.o: $(AICAFLOW)/firmware/aicaflow.drv $(AICAFLOW)/driver/build/long.afb
endif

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

$(HOST):
	mkdir -p $@

check: | $(HOST)
	$(MAKE) -C $(AICAFLOW)/driver/host $(CHECKS:%=build/test/src/%.c)
	cd $(HOST) && for source in $(abspath $(AF)/host/emu/aica.c $(AF)/host/src/firmware.c \
			$(AF)/host/src/platform.c); do \
		$(HOSTCC) $(subst -I$(AF),-I$(abspath $(AF)),$(CHIP_FLAGS)) -c $$source || exit 1; done
	# the fake Shinobi on its own: its syRealloc calls the C library's realloc,
	# which the others' -Drealloc renames
	$(HOSTCC) $(HOSTFLAGS) -Wno-unused-parameter -DAFX_HOST_THREADS=0 -I$(LAYER)/test/include $(AF_INCLUDES) -I. \
		-c $(LAYER)/test/fake_shinobi.c -o $(HOST)/fake_shinobi.o
	# and with a clock of its own, which moves only as it is read, for the
	# check that counts voices
	$(HOSTCC) $(HOSTFLAGS) -Wno-unused-parameter -DAFX_HOST_THREADS=0 -DFAKE_CLOCK_STEPS=1 -I$(LAYER)/test/include \
		$(AF_INCLUDES) -I. -c $(LAYER)/test/fake_shinobi.c -o $(HOST)/fake_shinobi_steps.o
	for name in $(CHECKS); do \
		$(HOSTCC) $(HOSTFLAGS) -Wno-unused-parameter -Wno-unused-function -DAFX_HOST_THREADS=0 \
			-DAFX_VALIDATE_ASSETS=0 -Drealloc=afx_shinobi_realloc -Dmain=check_main -I$(LAYER)/test/include $(AF_INCLUDES) -I. \
			$(AF)/host/build/test/src/$$name.c $(AF_SOURCES) $(AF)/sh4/src/dsp_prefabs.c $(LAYER)/aicaflow_shinobi.c \
			$(HOST)/fake_shinobi.o $(HOST)/aica.o $(HOST)/firmware.o $(HOST)/platform.o \
			-lm -o $(HOST)/$$name && echo "== $$name" && $(HOST)/$$name || exit 1; done
	# the effects (sfx.c) and the sequences' flows (sequences.c), which
	# AICAflow validates as it takes them, and whose check reads the
	# software chip's voices
	$(HOSTCC) $(HOSTFLAGS) -Wno-unused-parameter -DAFX_HOST_THREADS=0 -DAFX_VALIDATE_ASSETS=1 \
		-Drealloc=afx_shinobi_realloc -Dmain=check_main -I$(LAYER)/test/include $(AF_INCLUDES) -I$(AF)/host/emu \
		-I. --embed-dir=$(AICAFLOW)/firmware $(LAYER)/test/check_sfx.c $(AF_SOURCES) $(LAYER)/aicaflow_shinobi.c \
		$(LAYER)/sfx.c $(LAYER)/sequences.c $(HOST)/fake_shinobi_steps.o $(HOST)/aica.o $(HOST)/firmware.o \
		$(HOST)/platform.o -lm -o $(HOST)/check_sfx
	echo "== check_sfx" && $(HOST)/check_sfx
	# the effect programs (fx_program.c), whose scenes the check reads back
	# from the software chip's DSP registers
	$(HOSTCC) $(HOSTFLAGS) -Wno-unused-parameter -DAFX_HOST_THREADS=0 -DAFX_VALIDATE_ASSETS=1 \
		-Drealloc=afx_shinobi_realloc -Dmain=check_main -I$(LAYER)/test/include $(AF_INCLUDES) -I$(AF)/host/emu \
		-I. --embed-dir=$(AICAFLOW)/firmware $(LAYER)/test/check_fx_program.c $(AF_SOURCES) \
		$(LAYER)/aicaflow_shinobi.c $(LAYER)/fx_program.c $(HOST)/fake_shinobi.o $(HOST)/aica.o \
		$(HOST)/firmware.o $(HOST)/platform.o -lm -o $(HOST)/check_fx_program
	echo "== check_fx_program" && $(HOST)/check_fx_program
	# AICAflow's splash (splash.c): its sound on the chip, as the main
	# executable plays it, and its strips into a stand-in for Ninja's call,
	# a frame at a time. It runs in real time, about 12 seconds
	$(HOSTCC) $(HOSTFLAGS) -Wno-unused-parameter -DAFX_HOST_THREADS=0 -DAFX_VALIDATE_ASSETS=1 \
		-Drealloc=afx_shinobi_realloc -Dmain=check_main -I$(LAYER)/test/include $(AF_INCLUDES) -I$(AF)/host/emu \
		-I$(SH4ZAM_INCLUDE) -I. --embed-dir=$(AICAFLOW)/firmware $(LAYER)/test/check_splash.c $(AF_SOURCES) \
		$(AF)/sh4/src/dsp_prefabs.c $(RESIDENT_SOURCES) $(AF)/splash/generated/splash_assets.c \
		$(LAYER)/aicaflow_shinobi.c $(LAYER)/splash.c $(HOST)/fake_shinobi.o $(HOST)/aica.o $(HOST)/firmware.o \
		$(HOST)/platform.o -lm -o $(HOST)/check_splash
	echo "== check_splash" && $(HOST)/check_splash

clean:
	rm -rf $(OUT)

.PHONY: all check clean
