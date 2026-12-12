# One resident link combines the resident members (using LTO where enabled),
# retaining the startup head and matrix stack in named sections for
# startup.ld to place.
MAIN_CENSUS := $(call dc_base,1st_read)
MAIN_LAYOUT := $(MAIN_CENSUS)-layout.o
# The resident links depend on MAIN_RULES, which holds this file's text but
# its comments (dc.mk's dc_rules), so a comment here links neither again.
MAIN_RULES := $(call dc_rules,config/1st_read/startup.mk)

$(MAIN_CENSUS).o: private override DC_RELOCATABLE += -Xlinker -T -Xlinker config/1st_read/storage.ld
$(MAIN_CENSUS).o: config/1st_read/storage.ld $(MAIN_RULES)
$(MAIN_LAYOUT): $(MAIN_CENSUS).o config/1st_read/startup.ld $(LD_ID) $(MAIN_RULES)
	@$(call status,ld,$@)
	$(Q)$(SH_ELF)/bin/sh-elf-ld -EL -r -T config/1st_read/startup.ld -o $@ $<
area_bound.$(MAIN_CENSUS) := $(MAIN_LAYOUT)
