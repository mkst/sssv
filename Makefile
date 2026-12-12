SHELL     = /bin/bash -e -o pipefail

BASENAME := sssv
VERSION  := us

COMPILER ?= ido

PROFILE      ?= 0
PROFILE_DEMO ?= 0
PROFILE_AUDIO_DETAIL ?= 1
PROFILE_AUDIO_TIMING ?= 0
DEMO_LEVEL   ?= europe
OPTIMIZE     ?= 0
NON_MATCHING ?= 0
CRASH_SCREEN ?= 0

# Colors

NO_COL  := \033[0m
RED     := \033[0;31m
RED2    := \033[1;31m
GREEN   := \033[0;32m
YELLOW  := \033[0;33m
BLUE    := \033[0;34m
PINK    := \033[0;35m
CYAN    := \033[0;36m

# Directories

ifneq ($(filter 1,$(PROFILE) $(PROFILE_DEMO)),)
  ifneq ($(VERSION),us)
    $(error Profiling is supported for VERSION=us)
  endif
  ifeq ($(PROFILE_DEMO),1)
    BUILD_DIR := build/profile-demo-$(COMPILER)
    PROFILE_SRC := src.us/debug/demo.c
    ifeq ($(DEMO_LEVEL),arctic)
      BUILD_DIR := $(BUILD_DIR)-arctic
    else ifeq ($(DEMO_LEVEL),fishy)
      BUILD_DIR := $(BUILD_DIR)-fishy
    else ifneq ($(DEMO_LEVEL),europe)
      $(error DEMO_LEVEL must be europe, arctic, or fishy)
    endif
    ifneq ($(PROFILE_AUDIO_DETAIL):$(OPTIMIZE),1:0)
      BUILD_DIR := $(BUILD_DIR)-audio-coarse
    endif
  else
    BUILD_DIR := build/profile-$(COMPILER)
    PROFILE_SRC := src.us/debug/debug.c
  endif
else ifeq ($(PROFILE_AUDIO_TIMING),1)
  ifneq ($(VERSION):$(COMPILER),us:gcc)
    $(error PROFILE_AUDIO_TIMING=1 requires VERSION=us COMPILER=gcc)
  endif
  BUILD_DIR := build/profile-audio-timing-gcc
else
  BUILD_DIR := build
endif
ifeq ($(PROFILE_AUDIO_TIMING),1)
  ifneq ($(filter 1,$(PROFILE) $(PROFILE_DEMO) $(OPTIMIZE)),)
    $(error PROFILE_AUDIO_TIMING=1 runs independently of PROFILE, PROFILE_DEMO, and OPTIMIZE)
  endif
endif
ifeq ($(OPTIMIZE),1)
  ifneq ($(VERSION),us)
    $(error OPTIMIZE=1 is supported for VERSION=us)
  endif
  BUILD_DIR := $(if $(PROFILE_SRC),$(BUILD_DIR)-opt,build/opt-$(COMPILER))
endif
SRC_DIR   := src.$(VERSION)

TOOLS_DIR := tools

# Files

TARGET     = $(BUILD_DIR)/$(BASENAME).$(VERSION)
LD_SCRIPT  = $(BASENAME).$(VERSION).ld

LIBULTRA   = lib/libultra_rom.a

# Scrape linker script to determine what we need
ld_objs = $(shell sed -nE 's#.*build/(.*\.$(1)\.o).*#$(BUILD_DIR)/\1#p' $(LD_SCRIPT) 2>/dev/null)

# Source
ASM_OBJS        := $(call ld_objs,s)
C_OBJS          := $(call ld_objs,c)

# Binaries
BIN_OBJS        := $(call ld_objs,bin)
RNC_OBJS        := $(call ld_objs,rnc)

# Images
RGBA16_OBJS     := $(call ld_objs,rgba16.png)
I4_OBJS         := $(call ld_objs,i4.png)
I8_OBJS         := $(call ld_objs,i8.png)
IA16_OBJS       := $(call ld_objs,ia16.png)
CI4_OBJS        := $(call ld_objs,ci4.png)
CI8_OBJS        := $(call ld_objs,ci8.png)
CI_PAL_OBJS     := $(call ld_objs,pal)
CI_PAL_OBJS     += $(CI4_OBJS:.ci4.png.o=.pal.o) $(CI8_OBJS:.ci8.png.o=.pal.o)

ALL_IMAGE_OBJS  := $(RGBA16_OBJS) $(I4_OBJS) $(I8_OBJS) $(IA16_OBJS) $(CI4_OBJS) $(CI8_OBJS) $(CI_PAL_OBJS)

# Generic RNC compressed files
ALL_RNC_FILES      := $(wildcard assets/rnc*.bin) $(wildcard assets/levels/*.bin)
ALL_RNC_EXTRACTED  := $(foreach file,$(ALL_RNC_FILES),rnc/$(file))
ALL_RNC_REPACKED   := $(foreach file,$(ALL_RNC_FILES),repack/$(file))

TEXTURE_BANK_DIR   := assets/img/levels
MIPMAP_BANKS       := $(wildcard $(TEXTURE_BANK_DIR)/*.mipmap)
REGULAR_BANKS      := $(wildcard $(TEXTURE_BANK_DIR)/*.regular)


# Compiler tooling

find-command = $(shell which $(1) 2>/dev/null)

IDO      = $(TOOLS_DIR)/ido5.3_recomp/cc

CROSS    = mips-linux-gnu-

AS       = $(CROSS)as
CPP      = cpp
LD       = $(CROSS)ld
OBJCOPY  = $(CROSS)objcopy
PYTHON   = python3
GCC      = gcc

XGCC     = $(CROSS)gcc

# Prefer clang as CC_CHECK
ifneq (,$(call find-command,clang))
  HOSTCC = clang
  HOSTCC_CHECK_FLAGS = --target=i686-linux-gnu
else
  HOSTCC = gcc
  HOSTCC_CHECK_FLAGS = -m32
endif

# Prefer modern gcc for data, but fall back to IDO if not available
ifneq (,$(call find-command,$(CROSS)gcc))
  DCC        = $(XGCC)
  DCC_CFLAGS = $(GCC_FLAGS)
else
  DCC        = $(CC)
  DCC_CFLAGS = $(CFLAGS)
endif

IDO_CFLAGS  = $(INCLUDE_CFLAGS) $(DEFINES)
IDO_CFLAGS += -G0 -mips2 -32 -Xfullwarn -Xcpluscomm -signed -nostdinc -non_shared -Wab,-r4300_mul -woff 649,838,807
# IDO_CFLAGS += -Wo,-l,trace.lst -Wo,-zdbug:7

ifeq ($(COMPILER),ido)
  CC = $(IDO)
  CFLAGS = $(IDO_CFLAGS)
else
  CC = $(XGCC)
  CFLAGS = $(GCC_FLAGS)
  NON_MATCHING = 1
endif

LD_FLAGS_EXTRA =
ifeq ($(COMPILER),gcc)
  OPT_FLAGS = -Os
  LIBGCC = $(BUILD_DIR)/lib/libgcc.a
  LD_FLAGS_EXTRA += $(LIBGCC)
endif

# Tools

GREP     = grep
RNC64    = $(TOOLS_DIR)/rnc_propack_source/rnc64
RNCU     = $(PYTHON) $(TOOLS_DIR)/rncu.py
N64CRC   = $(TOOLS_DIR)/n64crc.py

IMG_CONVERT = $(PYTHON) $(TOOLS_DIR)/image_converter.py

LIBRNCU  = $(TOOLS_DIR)/librncu.so

# Flags

OPT_FLAGS     ?= -O2
LOOP_UNROLL    =

INCLUDE_CFLAGS = -I . -I include -I include/2.0 -I include/2.0/PR -I include/libc -I assets \
                 -I src.$(VERSION) -I src.$(VERSION)/libultra/audio

ASFLAGS        = -EB -mtune=vr4300 -march=vr4300 -mabi=32 -I include
OBJCOPYFLAGS   = -O binary

# Files requiring pre/post-processing
GLOBAL_ASM_C_FILES := $(shell $(GREP) -Rl GLOBAL_ASM $(SRC_DIR) </dev/null 2>/dev/null)
GLOBAL_ASM_OBJS := $(foreach file,$(GLOBAL_ASM_C_FILES),$(BUILD_DIR)/$(file).o)


DEFINES := -D_LANGUAGE_C -D_FINALROM -DF3DEX_GBI -DWIN32 -DSSSV -DNDEBUG

ifeq ($(VERSION),us)
  DEFINES += -DVERSION_US
endif
ifeq ($(VERSION),eu)
  DEFINES += -DVERSION_EU
endif

VERIFY = verify

ifeq ($(NON_MATCHING),1)
  $(info Building NON_MATCHING ROM...)
  DEFINES += -DNON_MATCHING
  DEFINES += -DAVOID_UB
  # DEFINES += -DBUGFIX -DENABLE_CHEATS
  VERIFY = no_verify
endif

ifneq ($(PROFILE_SRC),)
  PROFILE_OBJ = $(BUILD_DIR)/$(PROFILE_SRC).o
  C_OBJS += $(PROFILE_OBJ)
  VERIFY = no_verify
endif
ifeq ($(OPTIMIZE),1)
  DEFINES += -DOPTIMIZE
  VERIFY = no_verify
endif
ifeq ($(PROFILE_AUDIO_TIMING),1)
  DEFINES += -DPROFILE_AUDIO_TIMING
endif
ifeq ($(PROFILE_DEMO),1)
  DEFINES += -DPROFILE_DEMO
  ifeq ($(PROFILE_AUDIO_DETAIL):$(OPTIMIZE),1:0)
    DEFINES += -DPROFILE_AUDIO_DETAIL
  endif
  ifeq ($(DEMO_LEVEL),arctic)
    DEFINES += -DPROFILE_DEMO_ARCTIC
  else ifeq ($(DEMO_LEVEL),fishy)
    DEFINES += -DPROFILE_DEMO_FISHY
  endif
  $(BUILD_DIR)/src.us/overlay1_6384F0.c.o: src.us/debug/demo.h
  $(PROFILE_OBJ) $(BUILD_DIR)/src.us/buffers/unused.c.o $(BUILD_DIR)/src.us/core/audiomgr.c.o $(BUILD_DIR)/src.us/core/thread6.c.o $(BUILD_DIR)/src.us/overlay2_6A6500.c.o $(BUILD_DIR)/src.us/overlay2_6D9AF0.c.o $(BUILD_DIR)/src.us/overlay2_716900.c.o $(BUILD_DIR)/src.us/overlay2_78E9F0.c.o $(BUILD_DIR)/src.us/sssv/collision.c.o $(BUILD_DIR)/src.us/sssv/animals/dog.c.o: src.us/debug/demo.h
else ifeq ($(PROFILE),1)
  DEFINES += -DPROFILE
endif
ifneq ($(PROFILE_SRC),)
  ASM_OBJS += $(BUILD_DIR)/src.us/debug/profile_dispatch.s.o
  PROFILE_PATCH = $(TOOLS_DIR)/patch_profile_dispatch.py
endif

ifeq ($(CRASH_SCREEN),1)
  C_OBJS += build/src.us/debug/crash_screen.c.o
endif


CHECK_WARNINGS := -Wall -Wextra -Wno-format-security -Wno-unknown-pragmas -Wno-unused-parameter -Wno-unused-variable -Wno-missing-braces -Wno-int-conversion
# CHECK_WARNINGS += -Wdouble-promotion
CC_CHECK   = $(HOSTCC) $(HOSTCC_CHECK_FLAGS) -fsyntax-only -fno-builtin -fsigned-char -std=gnu90 $(CHECK_WARNINGS) $(INCLUDE_CFLAGS) $(DEFINES)

GCC_FLAGS  = $(INCLUDE_CFLAGS) $(DEFINES)
GCC_FLAGS += -G0 -mips3 -std=gnu90
GCC_FLAGS += -mno-shared -march=vr4300 -mfix4300 -mabi=32 -mhard-float -mdivide-breaks -mno-abicalls
GCC_FLAGS += -fno-builtin -fsigned-char -fno-stack-protector -fno-common -fno-zero-initialized-in-bss -fno-PIC -fno-inline-functions -ffreestanding -fno-strict-aliasing -fwrapv
GCC_FLAGS += $(CHECK_WARNINGS)

ifeq ($(COMPILER),gcc)
  # Preserve declaration order
  GCC_FLAGS += -fno-toplevel-reorder
endif

LINK_SCRIPT = $(LD_SCRIPT)
ifeq ($(VERSION):$(COMPILER),us:gcc)
  LINK_SCRIPT = $(TARGET).libgcc.ld
endif

ifneq ($(PROFILE_SRC),)
  LINK_SCRIPT = $(TARGET).profile.ld
else ifeq ($(OPTIMIZE),1)
  LINK_SCRIPT = $(TARGET).opt.ld
endif

LD_FLAGS   = -T $(LINK_SCRIPT) -Map $(TARGET).map --no-check-sections
ifeq ($(PROFILE_AUDIO_TIMING),1)
  LD_FLAGS += --wrap=osSpTaskStartGo --wrap=osRecvMesg --wrap=osSendMesg
endif
ifeq ($(PROFILE_DEMO),1)
  LD_FLAGS += --wrap=classify_object_visibility --wrap=resolve_movement_and_collision \
              --wrap=func_80309F38_71B5E8 --wrap=func_802A935C_6BAA0C --wrap=func_802AA0A0_6BB750 \
              --wrap=func_802A78CC_6B8F7C --wrap=func_802AAAB0_6BC160 --wrap=alSavePull
  ifeq ($(PROFILE_AUDIO_DETAIL):$(OPTIMIZE),1:0)
    LD_FLAGS += --wrap=alEnvmixerPull --wrap=alAuxBusPull --wrap=alFxPull
  endif
endif
ifeq ($(COMPILER):$(OPTIMIZE),gcc:1)
  LD_FLAGS += --wrap=alEnvmixerPull
endif
ifeq ($(PROFILE):$(PROFILE_DEMO),1:0)
  LD_FLAGS += --wrap=osRecvMesg --wrap=osSpTaskStartGo --wrap=osSpTaskYield --wrap=osSpTaskYielded
  $(BUILD_DIR)/src.us/core/thread6.c.o $(BUILD_DIR)/src.us/core/audiomgr.c.o $(BUILD_DIR)/src.us/debug/debug.c.o: src.us/debug/debug.h
endif

ifeq ($(VERSION),eu)
  LD_FLAGS  +=  -T undefined_syms.$(VERSION).txt -T undefined_syms_auto.txt
endif

ifeq ($(VERSION),us)
  LD_FLAGS_EXTRA += -L$(BUILD_DIR)/lib -lultra_rom
  # NOTE: this function is not included unless explicitly undefined
  LD_FLAGS_EXTRA += -u osViGetCurrentLine
endif

ASM_PROCESSOR_DIR := $(TOOLS_DIR)/asm-processor
ASM_PROCESSOR      = $(PYTHON) $(ASM_PROCESSOR_DIR)/asm_processor.py

### Optimisation Overrides
ifeq ($(NON_MATCHING),0)
ifeq ($(COMPILER),ido)
  $(BUILD_DIR)/$(SRC_DIR)/main_1050.c.o: OPT_FLAGS := -O1
  $(BUILD_DIR)/src.eu/overlay1%.c.o: OPT_FLAGS := -g
  $(BUILD_DIR)/src.us/overlay2_6AB090.c.o: LOOP_UNROLL := -Wo,-loopunroll,0
endif
endif

### Targets

all: $(VERIFY)

tools: $(RNC64) $(LIBRNCU)

verify: $(TARGET).z64
	@sha1sum --check $(BASENAME).$(VERSION).sha1

no_verify: $(TARGET).z64
	@echo "Skipping SHA1SUM check, updating CRC"
	@$(PYTHON) $(N64CRC) $(TARGET).z64

progress: $(VERIFY) progress.csv

extract: tools
	@$(PYTHON) -m splat split $(BASENAME).$(VERSION).yaml
	@$(PYTHON) $(TOOLS_DIR)/fixup_tlut.py

decompress: $(ALL_RNC_EXTRACTED)

compress: $(ALL_RNC_REPACKED)

unpack-mipmaps:
	@for bank in $(MIPMAP_BANKS); do \
		fmt=rgba16; \
		case "$$bank" in *.ia16.mipmap) fmt=ia16 ;; esac; \
		$(PYTHON) $(TOOLS_DIR)/mipmap_bank.py unpack "$$bank" --format "$$fmt"; \
		printf "[$(GREEN) mipmap $(NO_COL)]  $$bank\n"; \
	done

repack-mipmaps:
	@for manifest in $(TEXTURE_BANK_DIR)/*.mipmap.yaml; do \
		bank="$${manifest%.yaml}"; \
		$(PYTHON) $(TOOLS_DIR)/mipmap_bank.py pack "$$manifest" "$$bank"; \
		printf "[$(YELLOW) mipmap $(NO_COL)]  $$bank\n"; \
	done

unpack-regular:
	@for bank in $(REGULAR_BANKS); do \
		$(PYTHON) $(TOOLS_DIR)/regular_bank.py unpack "$$bank"; \
		printf "[$(GREEN) regular$(NO_COL)]  $$bank\n"; \
	done

repack-regular:
	@for manifest in $(TEXTURE_BANK_DIR)/*.regular.yaml; do \
		bank="$${manifest%.yaml}"; \
		$(PYTHON) $(TOOLS_DIR)/regular_bank.py pack "$$manifest" "$$bank"; \
		printf "[$(YELLOW) regular$(NO_COL)]  $$bank\n"; \
	done

clean:
	rm -rf build

distclean: clean
	rm -rf asm
	rm -rf assets
	rm -f *auto.txt
	rm -f src.us/data/inc/*


### Recipes

ifeq ($(LINK_SCRIPT),$(TARGET).libgcc.ld)
$(LINK_SCRIPT): $(LD_SCRIPT) Makefile
	@mkdir -p $(@D)
	@sed 's#build/#$(BUILD_DIR)/#g' $< | awk '/^[[:space:]]*_mainSegmentTextEnd[[:space:]]*=/ { \
	    print "        $(LIBGCC):*(.text .text.* .rodata .rodata.*)"; count++ \
	} { print } END { if (count != 1) { \
	    print "Expected one _mainSegmentTextEnd in $<" > "/dev/stderr"; exit 1 \
	} }' > $@.tmp
	@mv $@.tmp $@
endif

ifneq ($(PROFILE_SRC)$(filter 1,$(OPTIMIZE)),)
$(LINK_SCRIPT): $(LD_SCRIPT) Makefile
	@mkdir -p $(@D)
	@sed -e 's#build/#$(BUILD_DIR)/#g' \
	    $(if $(PROFILE_OBJ),-e '/^[[:space:]]*_mainSegmentTextEnd =/i\        $(PROFILE_OBJ)(.text*); $(if $(PROFILE_PATCH),$(BUILD_DIR)/src.us/debug/profile_dispatch.s.o(.text*);)') \
	    $(if $(PROFILE_OBJ),-e '/^[[:space:]]*_mainSegmentRoDataEnd =/i\        $(PROFILE_OBJ)(.data* .rodata*);') \
	    $(if $(PROFILE_OBJ),-e '/^[[:space:]]*_mainSegmentBssEnd =/i\        $(PROFILE_OBJ)(.bss*);') \
	    $(if $(LIBGCC),-e '/^[[:space:]]*_mainSegmentTextEnd =/i\        $(LIBGCC):*(.text .text.* .rodata .rodata.*)') \
	    $< > $@.tmp
	@printf '%s\n' \
	    'ASSERT(_mainSegmentBssEnd <= _overlay1SegmentTextStart, "Resident code and data overlap the overlays")' \
	    'ASSERT(func_80294E50_6384F0 == _overlay1SegmentTextStart, "Menu overlay entry moved")' \
	    'ASSERT(func_80294E50_6A6500 == _overlay2SegmentTextStart, "Gameplay overlay entry moved")' >> $@.tmp
	@mv $@.tmp $@
endif

$(TARGET).elf: $(LINK_SCRIPT) $(BUILD_DIR)/$(LIBULTRA) $(ASM_OBJS) $(BIN_OBJS) $(C_OBJS) $(ALL_IMAGE_OBJS) $(RNC_OBJS) $(LIBGCC) $(PROFILE_PATCH)
	@mkdir -p $$(dirname $@)
ifneq ($(PROFILE_PATCH),)
	@$(LD) $(LD_FLAGS) $(LD_FLAGS_EXTRA) -o $@.tmp
	@$(PYTHON) $(PROFILE_PATCH) --cross=$(CROSS) $@.tmp
	@mv $@.tmp $@
else
	@$(LD) $(LD_FLAGS) $(LD_FLAGS_EXTRA) -o $@
endif
	@printf "[$(PINK) linker $(NO_COL)]  $<\n"

ifneq ($(filter us:gcc,$(VERSION):$(COMPILER))$(PROFILE_SRC)$(filter 1,$(OPTIMIZE)),)
GLOBAL_ASM_OBJS := $(filter-out $(BUILD_DIR)/src.us/entrypoint.c.o,$(GLOBAL_ASM_OBJS))
$(BUILD_DIR)/src.us/entrypoint.c.o: src.us/entrypoint.s $(ASM_PROCESSOR_DIR)/prelude.inc Makefile
	@mkdir -p $(@D)
	@cat $(ASM_PROCESSOR_DIR)/prelude.inc $< | $(AS) $(ASFLAGS) -o $@ -
	@printf "[$(GREEN)   as   $(NO_COL)]  $<\n"
endif

ifndef PERMUTER
# GLOBAL_ASM functionality requires IDO compiler
$(GLOBAL_ASM_OBJS): $(BUILD_DIR)/%.c.o: %.c include/functions.$(VERSION).h include/variables.$(VERSION).h include/structs.h
	@mkdir -p $$(dirname $@)
	@$(CC_CHECK) $<
	@printf "[$(YELLOW) syntax $(NO_COL)] $<\n"
	@$(ASM_PROCESSOR) $(OPT_FLAGS) $< > $(BUILD_DIR)/$<
	@$(IDO) -c $(IDO_CFLAGS) $(OPT_FLAGS) $(LOOP_UNROLL) -o $@ $(BUILD_DIR)/$<
	@$(ASM_PROCESSOR) $(OPT_FLAGS) $< --post-process $@ \
		--assembler "$(AS) $(ASFLAGS)" --asm-prelude $(ASM_PROCESSOR_DIR)/prelude.inc
	@printf "[$(GREEN) ido5.3 $(NO_COL)]  $<\n"
endif

# non asm-processor recipe
$(BUILD_DIR)/%.c.o: %.c
	@mkdir -p $$(dirname $@)
	@$(CC_CHECK) $<
	@printf "[$(YELLOW) syntax $(NO_COL)]  $<\n"
	@$(CC) -c $(CFLAGS) $(OPT_FLAGS) $(LOOP_UNROLL) -o $@ $<
	@printf "[$(GREEN)   cc   $(NO_COL)]  $<\n"

# Use modern gcc or IDO for data
$(BUILD_DIR)/$(SRC_DIR)/data/%.c.o: $(SRC_DIR)/data/%.c
	@mkdir -p $$(dirname $@)
	@$(DCC) -c $(DCC_CFLAGS) -o $@ $<
	@printf "[$(GREEN)  data  $(NO_COL)]  $<\n"

$(BUILD_DIR)/%.s.o: %.s
	@mkdir -p $$(dirname $@)
	@$(AS) $(ASFLAGS) -o $@ $<
	@printf "[$(GREEN)   as   $(NO_COL)]  $<\n"

$(BUILD_DIR)/%.bin.o: %.bin
	@mkdir -p $$(dirname $@)
	@$(LD) -r -b binary -o $@ $<
	@printf "[$(PINK) linker $(NO_COL)]  $<\n"

$(TARGET).bin: $(TARGET).elf
	@mkdir -p $$(dirname $@)
	@$(OBJCOPY) $(OBJCOPYFLAGS) $< $@
	@printf "[$(CYAN) objcpy $(NO_COL)]  $<\n"

$(TARGET).z64: $(TARGET).bin
	@cp $< $@

$(BUILD_DIR)/$(LIBULTRA): $(LIBULTRA)
	@mkdir -p $$(dirname $@)
	@cp $< $@
	@$(PYTHON) $(TOOLS_DIR)/set_o32abi_bit.py --quiet $@

$(BUILD_DIR)/%.a: %.a
	@mkdir -p $$(dirname $@)
	@cp $< $@

rnc/%.bin: %.bin
	@mkdir -p rnc/assets/levels
	@$(RNCU) $< $@
	@printf "[$(RED) rnc u. $(NO_COL)]  $<\n"

# Tooling
$(RNC64): $(TOOLS_DIR)/rnc_propack_source/main.c
	make -C $(TOOLS_DIR)/rnc_propack_source rnc64

$(LIBRNCU): $(TOOLS_DIR)/rncu.c
	$(HOSTCC) -o $@ $< --shared -O3 -fPIC

# Language files
%.dat.rnc.json: %.dat.rnc
	@mkdir -p $$(dirname $@)
	@$(PYTHON) $(TOOLS_DIR)/lang2json.py $< $@
	@printf "[$(YELLOW)  lang  $(NO_COL)]  $<\n"

$(BUILD_DIR)/%.dat: %.dat.rnc.json
	@mkdir -p $$(dirname $@)
	@$(PYTHON) $(TOOLS_DIR)/lang2json.py $< $@ --encode
	@printf "[$(RED2)  lang  $(NO_COL)]  $<\n"

# Compressed images
$(BUILD_DIR)/%.rgba16: %.rgba16.rnc.png
	@mkdir -p $$(dirname $@)
	@$(IMG_CONVERT) rgba16 $< $@
	@printf "[$(GREEN) rgba16 $(NO_COL)]  $<\n"

$(BUILD_DIR)/%.i4: %.i4.rnc.png
	@mkdir -p $$(dirname $@)
	@$(IMG_CONVERT) i4 $< $@
	@printf "[$(GREEN)   i4   $(NO_COL)]  $<\n"

# Raw mipmap texture banks
$(BUILD_DIR)/%.mipmap.rnc: %.mipmap
	@mkdir -p $$(dirname $@)
	@$(RNC64) p $< $@ /f >/dev/null
	@$(PYTHON) $(TOOLS_DIR)/pad.py $@ $@.pad
	@mv $@.pad $@
	@printf "[$(RED) rnc p. $(NO_COL)]  $<\n"

# Raw regular texture banks
$(BUILD_DIR)/%.regular.rnc: %.regular
	@mkdir -p $$(dirname $@)
	@$(RNC64) p $< $@ /f >/dev/null
	@$(PYTHON) $(TOOLS_DIR)/pad.py $@ $@.pad
	@mv $@.pad $@
	@printf "[$(RED) rnc p. $(NO_COL)]  $<\n"

# Uncompressed images
$(BUILD_DIR)/%.rgba16.png: %.rgba16.png
	@mkdir -p $$(dirname $@)
	@$(IMG_CONVERT) rgba16 $< $@
	@printf "[$(GREEN) rgba16 $(NO_COL)]  $<\n"

$(BUILD_DIR)/%.i4.png: %.i4.png
	@mkdir -p $$(dirname $@)
	@$(IMG_CONVERT) i4 $< $@
	@printf "[$(GREEN)   i4   $(NO_COL)]  $<\n"

$(BUILD_DIR)/%.i8.png: %.i8.png
	@mkdir -p $$(dirname $@)
	@$(IMG_CONVERT) i8 $< $@
	@printf "[$(GREEN)   i8   $(NO_COL)]  $<\n"

$(BUILD_DIR)/%.ia16.png: %.ia16.png
	@mkdir -p $$(dirname $@)
	@$(IMG_CONVERT) ia16 $< $@
	@printf "[$(GREEN)  ia16  $(NO_COL)]  $<\n"

$(BUILD_DIR)/%.ci4.png: %.ci4.png
	@mkdir -p $$(dirname $@)
	@$(IMG_CONVERT) ci4 $< $@
	@printf "[$(GREEN)  ci4   $(NO_COL)]  $<\n"

$(BUILD_DIR)/%.ci8.png: %.ci8.png
	@mkdir -p $$(dirname $@)
	@$(IMG_CONVERT) ci8 $< $@
	@printf "[$(GREEN)  ci8   $(NO_COL)]  $<\n"

$(BUILD_DIR)/%.pal: %.ci4.png
	@mkdir -p $$(dirname $@)
	@$(IMG_CONVERT) palette $< $@
	@printf "[$(GREEN)  pal   $(NO_COL)]  $<\n"

$(BUILD_DIR)/%.pal: %.ci8.png
	@mkdir -p $$(dirname $@)
	@$(IMG_CONVERT) palette $< $@
	@printf "[$(GREEN)  pal   $(NO_COL)]  $<\n"

# BUILD_DIR prefix to suppress circular dependency
$(BUILD_DIR)/%.png.o: $(BUILD_DIR)/%.png
	@$(LD) -r -b binary -o $@ $<
	@printf "[$(PINK) linker $(NO_COL)]  $<\n"

$(BUILD_DIR)/%.pal.o: $(BUILD_DIR)/%.pal
	@$(LD) -r -b binary -o $@ $<
	@printf "[$(PINK) linker $(NO_COL)]  $<\n"

# rnc compress
repack/%: rnc/% $(RNC64) FORCE
	@$(RNC64) p $< $* /f >/dev/null
	@$(PYTHON) $(TOOLS_DIR)/pad.py $* $*.pad
	@mv $*.pad $*
	@printf "[$(RED) rnc p. $(NO_COL)]  $<\n"

%.rnc: %
	@$(RNC64) p $< $@ /f >/dev/null
	@$(PYTHON) $(TOOLS_DIR)/pad.py $@ $@.pad
	@mv $@.pad $@
	@printf "[$(RED) rnc p. $(NO_COL)]  $<\n"

$(BUILD_DIR)/%.collision.rnc: %.collision.rnc
	@$(RNC64) p $< $@ /f >/dev/null
	@$(PYTHON) $(TOOLS_DIR)/pad.py $@ $@.pad
	@mv $@.pad $@
	@printf "[$(RED) rnc p. $(NO_COL)]  $<\n"

%.rnc.o: %.rnc
	@$(LD) -r -b binary -o $@ $<
	@printf "[$(PINK) linker $(NO_COL)]  $<\n"

# progress
progress.csv: progress.main.csv progress.lib.csv progress.overlay1.csv progress.overlay2.csv
	@awk "(NR == 1) || (FNR > 1)" $^ > $@

progress.main.csv: $(TARGET).elf
	$(PYTHON) $(TOOLS_DIR)/progress.py $(TARGET).map _mainSegmentTextStart main_libultra_start_OFFSET main --version $(VERSION) > $@
progress.lib.csv: $(TARGET).elf
	$(PYTHON) $(TOOLS_DIR)/progress.py $(TARGET).map main_libultra_start_OFFSET _mainSegmentTextEnd lib --version $(VERSION) > $@
progress.overlay1.csv: $(TARGET).elf
	$(PYTHON) $(TOOLS_DIR)/progress.py $(TARGET).map _overlay1SegmentTextStart _overlay1SegmentTextEnd overlay1 --version $(VERSION) > $@
progress.overlay2.csv: $(TARGET).elf
	$(PYTHON) $(TOOLS_DIR)/progress.py $(TARGET).map _overlay2SegmentTextStart _overlay2SegmentTextEnd overlay2 --version $(VERSION) > $@

# fake targets for better error handling
baserom.$(VERSION).z64:
	$(error Place the SSSV ROM, named '$@', in the root of this repo and try again.)

### Settings
.SECONDARY:
.PHONY: all clean extract progress verify compress decompress unpack-mipmaps repack-mipmaps unpack-regular repack-regular FORCE
.INTERMEDIATE: progress.main.csv progress.lib.csv progress.overlay1.csv progress.overlay2.csv
.DEFAULT_GOAL := all
