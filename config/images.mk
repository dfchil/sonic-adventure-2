# Final SH-4 programs use the compiled exports of the resident actually
# loaded beside them. The separate relocatable censuses also work with
# partially recovered images.
ifeq ($(MAIN_LAYOUT),)
$(error dc-images needs the resident startup objects and layout)
endif

DC_EXEC := build/dc/images
DC_RESIDENT := $(DC_EXEC)/$(DC_MAIN).elf
DC_OVERLAYS := $(filter-out $(DC_MAIN),$(DC_IMAGES))
DC_OVERLAY_TOOLS := tools/dc_overlay.py tools/census.py tools/sh_elf.py tools/chao_banks.py tools/config.py tools/tool_process.py

$(DC_RESIDENT): $(call dc_terminal,$(DC_MAIN)) $(MAIN_CENSUS).txt config/1st_read/image.ld config/images.mk $(LD_ID)
	@$(call status,ld,$@)
	$(Q)if ! cmp -s /dev/null $(MAIN_CENSUS).txt; then cat $(MAIN_CENSUS).txt >&2; exit 1; fi
	$(Q)mkdir -p $(@D)
	$(Q)$(SH_ELF)/bin/sh-elf-ld -EL --no-undefined --no-warn-rwx-segments -z max-page-size=4096 \
		-T config/1st_read/image.ld -o $@ $<

# an overlay's link takes from the resident only the addresses of the names
# it imports: build/dc/imports/IMAGE.txt lists them, and is rewritten only
# where one moved, so a resident change relinks just the overlays it moves a
# name of (an edit in the Ultimate area moves the area's names alone)
define dc_overlay
build/dc/imports/$1.stamp: $(call dc_terminal,$1) $(DC_RESIDENT) tools/dc_overlay.py \
		$(if $(filter $1,$(CHAO_AREAS)),$(DC_EXEC)/chao.elf)
	$$(Q)python3 tools/dc_overlay.py --imports $1 $$< $(DC_RESIDENT) build/dc/imports/$1.txt \
		--toolchain $(SH_ELF) $(if $(filter $1,$(CHAO_AREAS)),--chao $(DC_EXEC)/chao.elf)
	$$(Q)touch $$@
build/dc/imports/$1.txt: build/dc/imports/$1.stamp ;
$(DC_EXEC)/$1.elf: $(call dc_terminal,$1) build/dc/imports/$1.txt $(DC_OVERLAY_TOOLS) config/images.mk \
		$(if $(filter chao,$1),config/chao/image.ld,config/overlay.ld) \
		$(if $(filter $1,$(CHAO_AREAS)),$(DC_EXEC)/chao.elf config/chao/symbols.txt config/$1/symbols.txt) $(LD_ID) \
		| $(DC_RESIDENT)
	@$$(call status,ld,$$@)
	$$(Q)python3 tools/dc_overlay.py $1 $$< $(DC_RESIDENT) $$@ --toolchain $(SH_ELF) \
		$(if $(filter $1,$(CHAO_AREAS)),--chao $(DC_EXEC)/chao.elf)
endef
$(foreach image,$(DC_OVERLAYS),$(eval $(call dc_overlay,$(image))))

# njCnkSetMaterial reads a material chunk's colors from its polygon list as
# a word, which faults on the SH-4 off one, and SHC's image puts every
# chunk's colors on one. make dc compiles each datum of a body source that
# holds a polygon list on a word (dc.mk's dc_body). tools/chunk_colors.py
# holds each linked image to that: it reads every polygon list of the
# image's content and of its bodies, fails on a material chunk whose colors
# lie off a word, and names it. An image that passes gets its count of the
# chunks read, and its pack waits on that
DC_COLORS := $(DC_IMAGES:%=$(DC_EXEC)/%.colors.txt)
$(DC_COLORS): $(DC_EXEC)/%.colors.txt: $(DC_EXEC)/%.elf tools/chunk_colors.py tools/polygon_lists.py tools/sh_elf.py \
		$(CONTENT_TOOLS)
	@$(call status,colors,$@)
	$(Q)python3 tools/chunk_colors.py $* $< $@

# tools/dc_memory.py holds each image to the memory contract, and writes the
# owners of RAM live beside it to the image's report. A Chao area's state
# holds CHAO as well
DC_MEMORY := $(DC_IMAGES:%=build/dc/memory/%.txt)
DC_MEMORY_SOURCES := src/system/areas.h sdk/shinobi/strt2.c src/system/sbinit.c modules/chao/garden.c
# each report holds the resident by its extent alone (tools/dc_memory.py
# extent): its entry and LOAD segments below the network and Ultimate
# areas, at 0x8cc00000. The stamp lists those, rewritten only where they
# changed, so an edit in the Ultimate area checks no overlay again
DC_RESIDENT_EXTENT := build/dc/memory/resident.extent
$(DC_RESIDENT_EXTENT): $(DC_RESIDENT)
	$(Q)mkdir -p $(@D) && $(SH_ELF)/bin/sh-elf-readelf -lW $< | \
		awk '/^Entry point/ { print } $$1 == "LOAD" && strtonum($$3) < 0x8cc00000 { print $$3, $$5, $$6 }' > $@.new && \
		{ cmp -s $@.new $@ || cp $@.new $@; }
$(DC_MEMORY): build/dc/memory/%.txt: $(DC_EXEC)/%.elf $(DC_RESIDENT_EXTENT) $(DC_MEMORY_SOURCES) tools/dc_memory.py \
		$(DC_OVERLAY_TOOLS) tools/csource.py tools/inline.py tools/layout.py config/images.mk
	@$(call status,memory,$@)
	$(Q)python3 tools/dc_memory.py $* build/dc
$(CHAO_AREAS:%=build/dc/memory/%.txt): $(DC_EXEC)/chao.elf

dc-images: $(DC_RESIDENT) $(addprefix $(DC_EXEC)/,$(addsuffix .elf,$(DC_OVERLAYS))) $(DC_COLORS) $(DC_MEMORY)
	@printf '  %-6s 0 of %s material chunks with colors off a word, in %s images\n' \
		colors "$$(cat $(DC_COLORS) | awk '{ n += $$1 } END { print n + 0 }')" $(words $(DC_IMAGES))

# Emit each program at its optical path. Its receipt binds those bytes to
# the exact ELF and to the decoded bytes, including an overlay's BSS. A pack
# waits on its image's colors, and on the report of each state that holds
# its image. Every state holds the main executable, and each Chao area's
# holds CHAO
DC_STATES.$(DC_MAIN) := $(DC_MEMORY)
DC_STATES.chao := $(CHAO_AREAS:%=build/dc/memory/%.txt)
define dc_program
build/dc/$2 build/dc/receipts/$1.txt &: $(DC_EXEC)/$1.elf $(DC_EXEC)/$1.colors.txt build/dc/memory/$1.txt \
		$(DC_STATES.$1) tools/dc_publish.py $(DC_OVERLAY_TOOLS) config/$1/splits.txt config/images.mk build/prskit
	@$$(call status,pack,$2)
	$$(Q)python3 tools/dc_publish.py $1 build/dc
endef
$(foreach i,$(IMAGES),$(eval $(call dc_program,$(firstword $(subst :, ,$i)),$(lastword $(subst :, ,$i)))))

DC_MANIFEST := build/dc/manifest.txt
$(DC_MANIFEST): $(addprefix build/dc/,$(FILES)) $(DC_IMAGES:%=build/dc/receipts/%.txt) tools/dc_manifest.py tools/config.py tools/tool_process.py config/images.mk
	$(Q)python3 tools/dc_manifest.py $@

dc-files: $(DC_MANIFEST)

# The disc is built only when something on it changed: DC_DISC_STAMP is
# touched once a build ends, and its inputs are the manifest, the added
# files' lists and their files, the tools, and DC_DISC_INPUTS, which names
# the source disc and the settings and is rewritten only where they changed
DC_DISC_STAMP := build/dc/disc.stamp
DC_DISC_INPUTS := build/dc/disc.inputs
DC_DISC_ADDED := build/dc/ultimate_core/files.txt $(if $(strip $(BATTLE)),build/dc/ultimate/files.txt) \
	$(if $(strip $(X360)),build/dc/x360/files.txt)
$(DC_DISC_INPUTS): FORCE
	$(Q)mkdir -p $(@D) && printf '%s\n' $(call quoted,$(DISC_FILES)) $(call quoted,$(or $(GDI),orig)) \
		$(call quoted,$(BATTLE)) $(call quoted,$(X360)) > $@.new && { cmp -s $@.new $@ || cp $@.new $@; }

dc-disc: $(DC_DISC_STAMP)

$(DC_DISC_STAMP): $(DC_MANIFEST) $(DC_DISC_INPUTS) $(DC_DISC_ADDED) build/dc/ultimate_core/SONIC2/ULTIMATE.BIN \
		build/gdi tools/disc.py tools/disc_add.py tools/tool_process.py \
		$(if $(DISC_FILES),tools/dc_extracted.py tools/dc_iso.py config/jp-disc.sha256)
	@$(call status,gdi,build/dc/disc)
ifneq ($(strip $(DISC_FILES)),)
	$(Q)python3 tools/dc_extracted.py $(DC_MANIFEST) $(call quoted,$(DISC_FILES)) build/dc/disc
else
	$(Q)python3 tools/disc.py $(DC_MANIFEST) $(call quoted,$(or $(GDI),orig)) build/dc/disc
endif
	$(Q)added="$$(cat $(DC_DISC_ADDED))"; if [ -n "$$added" ]; then \
		python3 -I tools/disc_add.py build/dc/disc $$added; fi
	$(Q)touch $@

# ULTIMATE.BIN comes with 1ST_READ.BIN's pack (tools/dc_publish.py)
build/dc/ultimate_core/files.txt build/dc/ultimate_core/SONIC2/ULTIMATE.BIN: build/dc/receipts/$(DC_MAIN).txt

# The Battle and Xbox 360 conversions run only when their tools or their
# input change. An input's stamp lists each of its files' path, size and
# time, and is copied over only where that list changed, so an unchanged
# disc or package converts once
input_stamp = mkdir -p $(dir $2) && find $(call quoted,$1) -type f -printf '%p %s %T@\n' | sort > $2.new && \
	{ cmp -s $2.new $2 || cp $2.new $2; }

build/dc/ultimate/input.txt build/dc/x360/input.txt: FORCE
	$(Q)$(call input_stamp,$(if $(findstring x360,$@),$(X360),$(BATTLE)),$@)

build/dc/ultimate/files.txt: build/dc/ultimate/input.txt $(wildcard tools/battle/*.py)
	@$(call status,battle,build/dc/ultimate)
	$(Q)python3 -I tools/battle/assets.py $(call quoted,$(BATTLE)) build/dc/ultimate

# the HUD's B glyph comes from the directory of the Dreamcast disc GDI
# names, which no build changes; without GDI, from the built disc
build/dc/x360/files.txt: build/dc/x360/input.txt $(wildcard tools/x360/*.py) build/prskit build/gdi
	@$(call status,x360,build/dc/x360)
	$(Q)python3 -I tools/x360/assets.py $(call quoted,$(X360)) \
		"$$(dirname $(call quoted,$(or $(GDI),build/dc/disc/x)))" build/dc/x360
