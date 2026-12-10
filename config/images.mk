# Final SH-4 programs use the compiled exports of the resident actually
# loaded beside them. The separate relocatable censuses also work with
# partially recovered images.
ifeq ($(MAIN_LAYOUT),)
$(error dc-images needs the resident startup objects and layout)
endif

DC_EXEC := build/dc/images
# Each rule here whose recipe this file gives depends on DC_IMAGE_RULES,
# which holds this file's text but its comments (dc.mk's dc_rules): a
# change to one of their commands builds each again, and a comment none
DC_IMAGE_RULES := $(call dc_rules,config/images.mk)
DC_RESIDENT := $(DC_EXEC)/$(DC_MAIN).elf
DC_OVERLAYS := $(filter-out $(DC_MAIN),$(DC_IMAGES))
DC_OVERLAY_TOOLS := tools/dc_overlay.py tools/census.py tools/sh_elf.py tools/chao_banks.py tools/config.py tools/tool_process.py

$(DC_RESIDENT): $(call dc_terminal,$(DC_MAIN)) $(MAIN_CENSUS).txt config/1st_read/image.ld $(DC_IMAGE_RULES) $(LD_ID)
	@$(call status,ld,$@)
	$(Q)if ! cmp -s /dev/null $(MAIN_CENSUS).txt; then cat $(MAIN_CENSUS).txt >&2; exit 1; fi
	$(Q)mkdir -p $(@D)
	$(Q)$(SH_ELF)/bin/sh-elf-ld -EL --no-undefined --no-warn-rwx-segments -z max-page-size=4096 \
		-T config/1st_read/image.ld -o $@ $<

define dc_overlay
$(DC_EXEC)/$1.elf: $(call dc_terminal,$1) $(DC_RESIDENT) $(DC_OVERLAY_TOOLS) $(DC_IMAGE_RULES) \
		$(if $(filter chao,$1),config/chao/image.ld,config/overlay.ld) \
		$(if $(filter $1,$(CHAO_AREAS)),$(DC_EXEC)/chao.elf config/chao/symbols.txt config/$1/symbols.txt) $(LD_ID)
	@$$(call status,ld,$$@)
	$$(Q)$$(python_cmd) tools/dc_overlay.py $1 $$< $(DC_RESIDENT) $$@ --toolchain $(SH_ELF) \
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
		$(CONTENT_TOOLS) $(DC_IMAGE_RULES)
	@$(call status,colors,$@)
	$(Q)$(python_cmd) tools/chunk_colors.py $* $< $@ --recorded \
		$(patsubst build/dc/%.o,%.c,$(filter $(DC_BODY_OBJ),$(call dc_members,$*)))

# tools/dc_memory.py holds each image to the memory contract, and writes the
# owners of RAM live beside it to the image's report. A Chao area's state
# holds CHAO as well
DC_MEMORY := $(DC_IMAGES:%=build/dc/memory/%.txt)
DC_MEMORY_SOURCES := src/system/areas.h sdk/shinobi/strt2.c src/system/sbinit.c modules/chao/garden.c
$(DC_MEMORY): build/dc/memory/%.txt: $(DC_EXEC)/%.elf $(DC_RESIDENT) $(DC_MEMORY_SOURCES) tools/dc_memory.py \
		$(DC_OVERLAY_TOOLS) tools/csource.py tools/inline.py tools/layout.py $(DC_IMAGE_RULES)
	@$(call status,memory,$@)
	$(Q)$(python_cmd) tools/dc_memory.py $* build/dc
$(CHAO_AREAS:%=build/dc/memory/%.txt): $(DC_EXEC)/chao.elf

dc-images: $(DC_RESIDENT) $(addprefix $(DC_EXEC)/,$(addsuffix .elf,$(DC_OVERLAYS))) $(DC_COLORS) $(DC_MEMORY)
	@printf '  %-6s 0 of %s material chunks with colors off a word, in %s images\n' \
		colors "$$(cat $(DC_COLORS) | awk '{ n += $$1 } END { print n + 0 }')" $(words $(DC_IMAGES))

# Emit each program at its optical path. Its receipt binds those bytes to
# the exact ELF and to the decoded bytes, including an overlay's BSS. A pack
# waits on its image's colors, and on the report of each state that holds
# its image. Every state holds the main executable, and each Chao area's
# holds CHAO. A PRS's pack reads WORK_AREA's room from areas.h, which the
# report waits on, as on dc_memory.py
DC_STATES.$(DC_MAIN) := $(DC_MEMORY)
DC_STATES.chao := $(CHAO_AREAS:%=build/dc/memory/%.txt)
define dc_program
build/dc/$2 build/dc/receipts/$1.txt &: $(DC_EXEC)/$1.elf $(DC_EXEC)/$1.colors.txt build/dc/memory/$1.txt \
		$(DC_STATES.$1) tools/dc_publish.py $(DC_OVERLAY_TOOLS) config/$1/splits.txt $(DC_IMAGE_RULES) build/prskit
	@$$(call status,pack,$2)
	$$(Q)$$(python_cmd) tools/dc_publish.py $1 build/dc
endef
$(foreach i,$(IMAGES),$(eval $(call dc_program,$(firstword $(subst :, ,$i)),$(lastword $(subst :, ,$i)))))

DC_MANIFEST := build/dc/manifest.txt
$(DC_MANIFEST): $(addprefix build/dc/,$(FILES)) $(DC_IMAGES:%=build/dc/receipts/%.txt) tools/dc_manifest.py tools/config.py tools/tool_process.py $(DC_IMAGE_RULES)
	$(Q)$(python_cmd) tools/dc_manifest.py $@

dc-files: $(DC_MANIFEST)

# With AICAFLOW, AICAFORGE, an AICAforge checkout, converts the sequences of
# the disc's MLT files that the game plays as sequences into AICAflow flows,
# which play their notes (engine/dc/aicaflow/sequences.h). AICAforge's
# afx_mlt builds with CC against AICAFLOW's format, the one the linked
# driver reads, and tools/sequence_flows.py unpacks SONIC2's packed MLT
# files with prskit and writes each MLT's flows to a file beside it, its
# name with .SQF in place of .MLT or .PRS. A disc from DISC_FILES takes
# them. The .gdi's rebuild places no file the disc lacks, so that disc,
# like one without AICAFORGE, plays the sequences' controls alone, and make
# dc-disc says so. afx.cmd holds afx_mlt's command, and disc.txt where make
# takes the MLT and PRS files and their checksums, so that one replaced in
# place converts again
DC_FLOWS := build/dc/flows
DC_FLOW_PLACE := SONIC2
ifneq ($(and $(AICAFLOW),$(AICAFORGE)),)
ifneq ($(strip $(DISC_FILES)),)
DC_AFX_MLT := $(DC_FLOWS)/afx_mlt
DC_AFX_MLT_SOURCES := $(addprefix $(AICAFORGE)/src/,afx_mlt.c afx_mlt_c.c afx_compile_c.c) \
	$(AICAFLOW)/driver/format/src/codec.c
afx_mlt_cc := $(CC) -std=c11 -O2 -Wall -Wextra -I$(AICAFLOW)/driver/format/include -I$(AICAFORGE)/src \
	-o $(DC_AFX_MLT) $(DC_AFX_MLT_SOURCES) -lm
ifneq ($(filter dc-disc build/dc/flows/%,$(DC_GOALS)),)
$(shell mkdir -p $(DC_FLOWS))
$(call keep,$(DC_FLOWS)/afx.cmd,$(afx_mlt_cc))
$(call keep,$(DC_FLOWS)/disc.txt,$(strip $(DISC_FILES)) $(shell cd $(call quoted,$(DISC_FILES)/$(DC_FLOW_PLACE)) \
	2> /dev/null && cksum *.[Pp][Rr][Ss] */*.[Mm][Ll][Tt] 2> /dev/null))
endif
$(DC_AFX_MLT): $(DC_FLOWS)/afx.cmd $(DC_AFX_MLT_SOURCES) $(wildcard $(AICAFORGE)/src/afx_mlt_c.h \
		$(AICAFORGE)/src/afx_compile_c.h $(AICAFLOW)/driver/format/include/aicaflow/*.h) $(CC_ID)
	@$(call status,cc,$@)
	$(Q)$(afx_mlt_cc)
$(DC_FLOWS)/flows.txt: $(DC_FLOWS)/disc.txt $(DC_AFX_MLT) build/prskit tools/sequence_flows.py tools/config.py \
		tools/tool_process.py $(DC_IMAGE_RULES)
	@$(call status,flows,$(DC_FLOWS)/disc/$(DC_FLOW_PLACE))
	$(Q)rm -rf $(DC_FLOWS)/disc && mkdir -p $(DC_FLOWS)/disc/$(DC_FLOW_PLACE) && \
		$(python_cmd) tools/sequence_flows.py $(DC_AFX_MLT) build/prskit $(call quoted,$(DISC_FILES)/$(DC_FLOW_PLACE)) \
		$(DC_FLOWS)/disc/$(DC_FLOW_PLACE) $(DC_FLOW_PLACE) > $@.part && mv $@.part $@
DC_DISC_FLOWS := $(DC_FLOWS)/flows.txt
else
DC_FLOWS_SKIPPED := the sequences play their controls alone: a .gdi's disc takes no file it lacks, and DISC_FILES gives \
	their flows a disc
endif
else ifneq ($(AICAFLOW),)
DC_FLOWS_SKIPPED := the sequences play their controls alone: AICAFORGE names no AICAforge checkout to convert them
endif

DC_REGION := $(or $(FOREIGN),jp)
dc-disc: $(DC_MANIFEST) build/gdi tools/disc.py tools/regions.py tools/tool_process.py \
		$(if $(DISC_FILES),tools/dc_extracted.py tools/dc_iso.py config/$(DC_REGION)-disc.sha256) $(DC_DISC_FLOWS)
	@$(call status,gdi,build/dc/disc)
ifneq ($(DC_FLOWS_SKIPPED),)
	@$(call status,flows,$(DC_FLOWS_SKIPPED))
endif
ifneq ($(strip $(DISC_FILES)),)
	$(Q)$(python_cmd) tools/dc_extracted.py $(DC_MANIFEST) $(call quoted,$(DISC_FILES)) build/dc/disc$(if $(FOREIGN), \
		--region $(FOREIGN))$(if $(DC_DISC_FLOWS), --additions $(DC_FLOWS)/disc)
else
	$(Q)$(python_cmd) tools/disc.py $(DC_MANIFEST) $(call quoted,$(or $(GDI),orig)) build/dc/disc$(if $(FOREIGN), --region $(FOREIGN))
endif
