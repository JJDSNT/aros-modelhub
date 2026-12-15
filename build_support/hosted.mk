OUT := .passarela-build/hosted-x86_64
STAGE := $(OUT)/stage
INC := $(STAGE)/Developer/include
GEN := $(OUT)/generated
ENGINE := $(OUT)/engine-include
OBJ := $(OUT)/objects
PAIR := $(realpath $(AROS_SDK))
DEV := $(PAIR)/guest/Developer
AROS_CC := $(PAIR)/bin/x86_64-aros-gcc
AROS_AR := $(PAIR)/bin/x86_64-aros-ar
AROS_FLAGS := -std=gnu11 -O2 -fno-pic -fno-pie -Wa,-mrelax-relocations=no -Wall -Wextra -Werror -Wno-pointer-sign
AROS_CPP := -I$(INC) -I$(DEV)/include
CLIENT_FLAGS := --sysroot=$(DEV) $(AROS_FLAGS) -Wno-missing-field-initializers $(AROS_CPP) -L$(DEV)/lib
LIB_OBJECTS := $(addprefix $(OBJ)/,core/text.o core/manifest.o core/index.o aros/sha256_mbedtls.o aros/library.o aros/engine.o)
PASSARELA_CONF ?= src/passarela.conf
PASSARELA_EXTRA_OBJECTS ?=
PASSARELA_EXTRA_LIBS ?=
LIB := $(STAGE)/Libs/passarela.library
HELPER := $(STAGE)/Developer/lib/libpasinference.a
GENMODULE := $(OUT)/genmodule-path
PAIR_STAMP := $(OUT)/pair
PASS_HEADERS := $(foreach kind,proto clib defines inline,$(INC)/$(kind)/passarela.h) $(INC)/defines/passarela_LVO.h
# clib headers use the AROS _protos suffix.
PASS_HEADERS := $(subst /clib/passarela.h,/clib/passarela_protos.h,$(PASS_HEADERS))
ENGINE_HEADERS := $(subst $(INC)/,$(ENGINE)/,$(subst /passarela,/inference,$(PASS_HEADERS)))
GEN_SOURCES := $(addprefix $(GEN)/,passarela_start.c passarela_end.c passarela_libdefs.h)
ARTIFACTS := $(LIB) $(HELPER) $(STAGE)/C/Passarela $(STAGE)/Tools/Passarela $(STAGE)/C/pascheck $(STAGE)/C/pasinfer

.DELETE_ON_ERROR:
.PHONY: hosted-pair hosted-manifest
hosted-x86_64: hosted-manifest

hosted-manifest: $(ARTIFACTS)
	@{ printf 'pair %s\n' '$(PAIR)'; \
	    printf 'pair.json %s\n' "$$(sha256sum '$(PAIR)/pair.json' | cut -d' ' -f1)"; \
	    printf 'genmodule %s\n' "$$(awk -F '\t' '$$1 == "aros" {print $$4}' ports/sources.tsv)"; \
	    printf 'inference-interface %s\n' "$$(cat ports/inference/SOURCE)"; \
	    printf 'source %s\n' "$$(git describe --always --dirty)"; \
	    cd $(STAGE) && find . -type f | sort | xargs sha256sum; \
	} > $(OUT)/build-manifest.txt.tmp
	@cmp -s $(OUT)/build-manifest.txt.tmp $(OUT)/build-manifest.txt || cp $(OUT)/build-manifest.txt.tmp $(OUT)/build-manifest.txt
	@rm $(OUT)/build-manifest.txt.tmp
	@echo "Artifacts: $(STAGE)"

$(PAIR_STAMP): hosted-pair
	@test -x "$(AROS_CC)" && test -f "$(PAIR)/pair.json"
	@mkdir -p $(@D)
	@{ printf '%s\n' '$(PAIR)'; sha256sum '$(PAIR)/pair.json'; } > $@.tmp
	@cmp -s $@.tmp $@ || cp $@.tmp $@
	@rm $@.tmp

$(GENMODULE): ports/sources.tsv build_support/build.sh $(PAIR_STAMP)
	@mkdir -p $(@D)
	+@sh build_support/build.sh > $@.tmp
	@mv $@.tmp $@

$(GEN_SOURCES) $(PASS_HEADERS) &: $(PASSARELA_CONF) $(GENMODULE)
	@mkdir -p $(GEN) $(foreach header,$(PASS_HEADERS),$(dir $(header)))
	"$$(cat $(GENMODULE))" -c $< -d $(GEN) writefiles passarela library
	"$$(cat $(GENMODULE))" -c $< -d $(GEN) writelibdefs passarela library
	"$$(cat $(GENMODULE))" -c $< -d $(INC) writeincludes passarela library

$(ENGINE_HEADERS) $(ENGINE)/libraries/inference.h &: ports/inference/inference.conf ports/inference/libraries/inference.h ports/inference/SHA256SUMS $(GENMODULE)
	cd ports/inference && sha256sum -c --quiet SHA256SUMS
	@mkdir -p $(ENGINE)/libraries $(foreach header,$(ENGINE_HEADERS),$(dir $(header)))
	cp ports/inference/libraries/inference.h $(ENGINE)/libraries/
	"$$(cat $(GENMODULE))" -c $< -d $(ENGINE) writeincludes inference library

$(INC)/libraries/passarela.h: include/libraries/passarela.h
	@mkdir -p $(@D)
	cp $< $@

$(INC)/passarela/inference.h: include/passarela/inference.h
	@mkdir -p $(@D)
	cp $< $@

$(OBJ)/%.o: src/%.c $(GEN)/passarela_libdefs.h $(PASS_HEADERS) $(INC)/libraries/passarela.h $(PAIR_STAMP) build_support/hosted.mk
	@mkdir -p $(@D)
	$(AROS_CC) $(AROS_FLAGS) $(AROS_CPP) -I$(ENGINE) -I$(GEN) -include passarela_libdefs.h -MMD -MP -c $< -o $@

$(OBJ)/aros/engine.o: $(ENGINE_HEADERS) $(ENGINE)/libraries/inference.h

$(OBJ)/%.o: $(GEN)/passarela_%.c $(GEN)/passarela_libdefs.h $(PAIR_STAMP) build_support/hosted.mk
	@mkdir -p $(@D)
	$(AROS_CC) $(filter-out -Wall -Wextra -Werror -Wno-pointer-sign,$(AROS_FLAGS)) $(AROS_CPP) -I$(GEN) -include passarela_libdefs.h -MMD -MP -c $< -o $@

$(LIB): $(OBJ)/start.o $(LIB_OBJECTS) $(PASSARELA_EXTRA_OBJECTS) $(OBJ)/end.o $(PAIR_STAMP) build_support/hosted.mk
	@mkdir -p $(@D)
	$(AROS_CC) -nostartfiles -L$(DEV)/lib $(filter %.o,$^) $(DEV)/lib/libmbedcrypto.a -ldos64 -lutility $(PASSARELA_EXTRA_LIBS) $(DEV)/lib/libautoinit.a -Wl,-Map,$(OUT)/passarela.map -o $@

$(OBJ)/client/%.o: src/client/%.c $(PASS_HEADERS) $(INC)/libraries/passarela.h $(INC)/passarela/inference.h $(ENGINE_HEADERS) $(ENGINE)/libraries/inference.h $(PAIR_STAMP) build_support/hosted.mk
	@mkdir -p $(@D)
	$(AROS_CC) $(CLIENT_FLAGS) -I$(ENGINE) -MMD -MP -c $< -o $@

$(HELPER): $(OBJ)/client/inference.o
	@mkdir -p $(@D)
	$(AROS_AR) rcs $@ $<

$(STAGE)/C/Passarela: CLIENT_SOURCE := src/cli/passarela.c
$(STAGE)/Tools/Passarela: CLIENT_SOURCE := src/gui/passarela_gui.c
$(STAGE)/C/Passarela: src/cli/passarela.c
$(STAGE)/Tools/Passarela: src/gui/passarela_gui.c
$(STAGE)/C/Passarela $(STAGE)/Tools/Passarela: $(PASS_HEADERS) $(INC)/libraries/passarela.h $(PAIR_STAMP) build_support/hosted.mk
	@mkdir -p $(@D)
	$(AROS_CC) $(CLIENT_FLAGS) -MMD -MP -MF $(OBJ)/$(notdir $(@D))-Passarela.d $(CLIENT_SOURCE) -o $@

$(STAGE)/C/pasinfer: tests/aros/pasinfer.c $(PASS_HEADERS) $(INC)/libraries/passarela.h $(INC)/passarela/inference.h $(ENGINE_HEADERS) $(ENGINE)/libraries/inference.h $(HELPER) $(PAIR_STAMP) build_support/hosted.mk
	@mkdir -p $(@D)
	$(AROS_CC) $(CLIENT_FLAGS) -I$(ENGINE) $< -L$(STAGE)/Developer/lib -lpasinference -o $@

$(STAGE)/C/pascheck: tests/aros/pascheck.c src/core/text.c src/core/index.c src/aros/sha256_mbedtls.c src/core/core.h src/core/textio.h tests/common/sha256_vectors.h $(PASS_HEADERS) $(INC)/libraries/passarela.h $(PAIR_STAMP) build_support/hosted.mk
	@mkdir -p $(@D)
	$(AROS_CC) $(CLIENT_FLAGS) $(filter %.c,$^) -lmbedcrypto -o $@

-include $(LIB_OBJECTS:.o=.d) $(OBJ)/start.d $(OBJ)/end.d $(OBJ)/client/inference.d
-include $(OBJ)/C-Passarela.d $(OBJ)/Tools-Passarela.d
