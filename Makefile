DOLRECOMP_DIR    := lib/DolRecomp
MODERNGEKKO_DIR  := lib/ModernGekko
DOLRECOMP_BUILD  := $(DOLRECOMP_DIR)/build
MODERNGEKKO_BUILD:= $(MODERNGEKKO_DIR)/build

DOLRECOMP_BIN      := $(DOLRECOMP_BUILD)/dolrecomp
MODERNGEKKO_PORT_BIN := $(MODERNGEKKO_BUILD)/moderngekko-port

# One game per slug directory, so multiple extracted discs (GameCube or
# Wii, any title) can coexist. The slug is derived from ISO's filename the
# first time a game is set up; pass GAME=<slug> on later invocations to
# select it without ISO. There is no default game -- ISO= or GAME= must be
# given.
EXTRACTED_ROOT := extracted
GAME_SLUG := $(if $(ISO),$(strip $(shell basename "$(ISO)" | sed -E 's/\.[Ii][Ss][Oo]$$//; s/[^A-Za-z0-9]+/-/g; s/^-+//; s/-+$$//')),$(GAME))
EXTRACTED_DIR := $(EXTRACTED_ROOT)/$(GAME_SLUG)
MODULES_DIR   := build/modules

JOBS ?= $(shell sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)
CMAKE_BUILD_TYPE ?= Release
BUILD_TESTING ?= OFF

# Generated-code backend: portable C or native LLVM objects.
BACKEND ?= c
LLVM_DIR ?=
ifneq ($(filter $(BACKEND),c llvm),$(BACKEND))
$(error BACKEND must be c or llvm)
endif
DOLRECOMP_ENABLE_LLVM = $(if $(filter llvm,$(BACKEND)),ON,OFF)
LLVM_CMAKE_ARG = $(if $(and $(filter llvm,$(BACKEND)),$(LLVM_DIR)),-DLLVM_DIR="$(LLVM_DIR)")

# Toolchain used to compile the per-game module: auto, clang, gcc, or msvc.
# Auto follows the compiler used to build moderngekko-port. This keeps the
# generated module compatible with MSVC, MinGW GCC, and MinGW Clang builds.
TOOLCHAIN ?= auto

# Extra arguments forwarded after `--` to `moderngekko-run` via `make run`,
# e.g. RUN_ARGS="--headless" or RUN_ARGS="--graphics Vulkan".
RUN_ARGS ?=

WIT_STAMP := .git/.recomp-wit-stamp

.DEFAULT_GOAL := help

.PHONY: help all check tools dolrecomp moderngekko moderngekko-patches submodules wit extract recompile run \
        llvm llvm-run clean clean-extracted clean-tools launcher dist tarball \
        deck-module deck-sync deck-run deck-bench deck-savestate dolrecomp-patched

# Ajustes locales sin versionar (por ejemplo DECK=deck@<ip>).
-include local.mk

help:
	@echo "GCWIIRecomp-template"
	@echo ""
	@echo "Works with any GameCube or Wii ISO -- there is no default game."
	@echo "ISO= or GAME= is required the first time you run a target that"
	@echo "needs an extracted game."
	@echo ""
	@echo "  make tools                       Build DolRecomp and ModernGekko"
	@echo "  make check                       Check tools, compiler, architecture, and sources"
	@echo "  make extract ISO=path/to.iso     Extract a GameCube/Wii ISO"
	@echo "  make recompile ISO=path/to.iso   Recompile + compile a runnable module"
	@echo "  make run ISO=path/to.iso         Recompile (if needed) and launch the game"
	@echo "  make llvm ISO=path/to.iso        Build an optimized LLVM object module"
	@echo "  make llvm-run ISO=path/to.iso    Build LLVM objects and launch the game"
	@echo "  make clean                       Remove all build output"
	@echo ""
	@echo "  make release                     Release con el runtime nativo, en dist/nativo"
	@echo "  make tarball                     Lo mismo y el .tar.xz para publicar"
	@echo ""
	@echo "  make deck-sync / deck-run / deck-bench   Steam Deck por SSH (DECK= en local.mk)"
	@echo ""
	@echo "  make run ISO=iso/Your\\ Game.iso   # first time for a new game"
	@echo "  make run GAME=Your-Game-Slug     # afterwards, once extracted"
	@echo ""
	@echo "TOOLCHAIN selects the compiler for the per-game module: auto, clang,"
	@echo "gcc, or msvc. The default, auto, follows the compiler used to"
	@echo "build ModernGekko. e.g. make run GAME=<slug> TOOLCHAIN=clang"
	@echo "BACKEND selects c or llvm. The llvm and llvm-run targets select llvm"
	@echo "automatically. Set LLVM_DIR if CMake cannot find LLVM 19 or 20."
	@echo ""
	@echo "ISO only needs to be passed once per game. It also picks the slug"
	@echo "used under extracted/<slug>/ -- pass GAME=<slug> on later invocations"
	@echo "instead of ISO to run a different already-extracted game."
	@echo ""
	@echo "Drop ISOs under iso/ (gitignored) if you want a fixed local path."
	@echo ""
	@echo "Bring your own legally-owned game dumps. No game data is included"
	@echo "in or downloaded by this repository."

all: tools

# --- build requirements -----------------------------------------------------

check:
	@sh scripts/check-build.sh $(if $(filter 1 yes true,$(FETCH)),--fetch) \
		$(if $(filter llvm,$(BACKEND)),--llvm)

# --- submodules -------------------------------------------------------------

submodules:
	@if [ -f "$(DOLRECOMP_DIR)/CMakeLists.txt" ] && \
	    [ -f "$(MODERNGEKKO_DIR)/CMakeLists.txt" ]; then \
		echo "ModernGekko and DolRecomp sources already present."; \
	else \
		git submodule sync --recursive; \
		git submodule update --init --recursive; \
	fi

# --- tools -------------------------------------------------------------------

dolrecomp: submodules
	cmake -S $(DOLRECOMP_DIR) -B $(DOLRECOMP_BUILD) -G Ninja -DCMAKE_BUILD_TYPE=$(CMAKE_BUILD_TYPE) \
		-DBUILD_TESTING=$(BUILD_TESTING) \
		-DDOLRECOMP_ENABLE_LLVM=$(DOLRECOMP_ENABLE_LLVM) $(LLVM_CMAKE_ARG)
	cmake --build $(DOLRECOMP_BUILD) --target dolrecomp -j$(JOBS)

# Parches propios sobre ModernGekko (patches/ModernGekko, ver patches/README.md).
# Se aplican sobre el submódulo si aún no lo están; si no encajan, falla.
moderngekko-patches: submodules
	@for p in $(sort $(wildcard patches/ModernGekko/*.patch)); do \
		if git -C $(MODERNGEKKO_DIR) apply --reverse --check "$(CURDIR)/$$p" 2>/dev/null; then \
			echo "parche ya aplicado: $$p"; \
		else \
			git -C $(MODERNGEKKO_DIR) apply "$(CURDIR)/$$p" && echo "parche aplicado: $$p" || exit 1; \
		fi; \
	done

# MODERNGEKKO_GAMECUBE_CONTROLLERS: el generador de perfiles de ModernGekko escribe
# GCPadNew.ini (mando de GameCube) en vez de WiimoteNew.ini.
moderngekko: submodules moderngekko-patches
	cmake -S $(MODERNGEKKO_DIR) -B $(MODERNGEKKO_BUILD) -G Ninja -DCMAKE_BUILD_TYPE=$(CMAKE_BUILD_TYPE) \
		-DBUILD_TESTING=$(BUILD_TESTING) -DMODERNGEKKO_GAMECUBE_CONTROLLERS=ON \
		-DDOLRECOMP_ENABLE_LLVM=$(DOLRECOMP_ENABLE_LLVM) $(LLVM_CMAKE_ARG)
	cmake --build $(MODERNGEKKO_BUILD) --target moderngekko-port -j$(JOBS)

tools: dolrecomp moderngekko

# DolRecomp con los parches propios (patches/DolRecomp, ver patches/README.md). No toca
# lib/: copia los fuentes del DolRecomp que compila ModernGekko (vendor/dolphin/DolRecomp)
# a build/dolrecomp-src, aplica los parches y compila ahí. Es el dolrecomp de la release.
DOLRECOMP_PATCHED_SRC   := build/dolrecomp-src
DOLRECOMP_PATCHED_BUILD := build/dolrecomp-patched

dolrecomp-patched: submodules
	rm -rf $(DOLRECOMP_PATCHED_SRC)
	mkdir -p $(DOLRECOMP_PATCHED_SRC)
	cd $(MODERNGEKKO_DIR)/vendor/dolphin/DolRecomp && git ls-files -z | tar --null -T - -cf - | \
		tar -C $(CURDIR)/$(DOLRECOMP_PATCHED_SRC) -xf -
	@for p in $(sort $(wildcard patches/DolRecomp/*.patch)); do \
		patch -s -p1 --forward --no-backup-if-mismatch -d $(DOLRECOMP_PATCHED_SRC) < "$$p" && \
		echo "parche aplicado: $$p" || exit 1; \
	done
	cmake -S $(DOLRECOMP_PATCHED_SRC) -B $(DOLRECOMP_PATCHED_BUILD) -G Ninja -DCMAKE_BUILD_TYPE=$(CMAKE_BUILD_TYPE) \
		-DBUILD_TESTING=OFF -DDOLRECOMP_ENABLE_LLVM=OFF
	cmake --build $(DOLRECOMP_PATCHED_BUILD) --target dolrecomp -j$(JOBS)

# Wii ISO extraction needs Wiimms ISO Tools; DolRecomp downloads its own
# copy into extern/wit on first use. GameCube extraction doesn't need this,
# but running it unconditionally keeps the pipeline simple.
$(WIT_STAMP): | dolrecomp
	echo y | $(DOLRECOMP_BIN) --setup
	@if [ "$$(uname)" = "Darwin" ] && [ -d extern/wit/bin ]; then \
		codesign --force --deep --sign - extern/wit/bin/* 2>/dev/null || true; \
	fi
	@mkdir -p "$$(dirname "$(WIT_STAMP)")"
	@touch "$(WIT_STAMP)"

wit: $(WIT_STAMP)

# --- recompile pipeline -------------------------------------------------------

# Real file target: skipped automatically once this game has already been
# extracted, so ISO is only required the first time per game. dolrecomp/wit
# are order-only prerequisites (`|`) since they're phony/always "run" --
# normal prerequisites would force re-extraction on every invocation.
# There is no default game, so GAME_SLUG must come from ISO or GAME.
$(EXTRACTED_DIR)/sys/main.dol: | dolrecomp wit
	@if [ -z "$(GAME_SLUG)" ]; then \
		echo "error: no ISO= or GAME= given -- see 'make help'" >&2; \
		exit 1; \
	fi
	@if [ -z "$(ISO)" ]; then \
		echo "error: no extracted game at $(EXTRACTED_DIR) yet -- pass ISO=/path/to/game.iso" >&2; \
		exit 1; \
	fi
	@if [ ! -f "$(ISO)" ]; then \
		echo "error: ISO not found: $(ISO)" >&2; \
		exit 1; \
	fi
	$(DOLRECOMP_BIN) extract "$(ISO)" $(EXTRACTED_DIR)
	@# Wii discs have multiple partitions (UPDATE/CHANNEL/DATA); the wit
	@# bridge extracts each into its own subfolder instead of flattening
	@# the game (DATA) partition to the top level like GameCube does.
	@if [ ! -f "$(EXTRACTED_DIR)/sys/main.dol" ] && [ -f "$(EXTRACTED_DIR)/DATA/sys/main.dol" ]; then \
		mv "$(EXTRACTED_DIR)/DATA"/* "$(EXTRACTED_DIR)/"; \
		rmdir "$(EXTRACTED_DIR)/DATA"; \
	fi

extract: $(EXTRACTED_DIR)/sys/main.dol

# moderngekko-port caches compiled modules by DOL hash + toolchain, so
# re-running these is cheap once a module has already been built.
recompile: moderngekko $(EXTRACTED_DIR)/sys/main.dol
	$(MODERNGEKKO_PORT_BIN) build $(EXTRACTED_DIR) --backend $(BACKEND) --toolchain $(TOOLCHAIN) --output $(MODULES_DIR)

run: moderngekko $(EXTRACTED_DIR)/sys/main.dol
	$(MODERNGEKKO_PORT_BIN) run $(EXTRACTED_DIR) --backend $(BACKEND) --toolchain $(TOOLCHAIN) --output $(MODULES_DIR) -- $(RUN_ARGS)

llvm: BACKEND=llvm
llvm: recompile

llvm-run: BACKEND=llvm
llvm-run: run

# --- Gatcha Force: programa único y release (solo herramientas) ---------------

LAUNCHER_BIN := build/gatcha-force/gatcha-force
DIST_DIR     := dist/gatcha-force
MG_VENDOR    := $(MODERNGEKKO_DIR)/vendor/dolphin
TOOLCHAIN_DIR ?= build/deps/toolchain

launcher: $(LAUNCHER_BIN)

# gatcha-force enlaza el generador de perfiles de ModernGekko (frontend_config.cpp)
# y el SDL3 estático que compila ModernGekko (hace falta `make moderngekko` antes).
SDL_SRC  := $(MG_VENDOR)/Externals/SDL/SDL
SDL_LIB  := $(MODERNGEKKO_BUILD)/vendor/dolphin/Externals/SDL/SDL/libSDL3.a
USB_LIB  := $(MODERNGEKKO_BUILD)/vendor/dolphin/Externals/libusb/libusb.a
LAUNCHER_SRCS := src/gatcha-force/main.cpp src/gatcha-force/pad.cpp \
	$(MODERNGEKKO_DIR)/tools/frontend_config.cpp

$(LAUNCHER_BIN): $(LAUNCHER_SRCS) src/gatcha-force/pad.hpp $(SDL_LIB)
	@mkdir -p $(dir $@)
	$(CXX) -std=c++20 -O2 -Wall -Wextra -Wno-missing-field-initializers -DMODERNGEKKO_GAMECUBE_CONTROLLERS=1 \
		-I$(SDL_SRC)/include -I$(MODERNGEKKO_DIR)/tools -o $@ $(LAUNCHER_SRCS) $(SDL_LIB) $(USB_LIB) \
		-ludev -lm -ldl -lpthread

# Monta la release en dist/gatcha-force. Solo lleva herramientas: nada derivado
# del DOL ni datos del juego. Los ficheros de module/ son los que abre la
# compilación del módulo (medido con `ninja -t deps`, ver docs/ANALISIS.md).
$(SDL_LIB):
	@echo "falta $@: ejecuta antes make moderngekko" >&2; exit 1

dist: moderngekko launcher dolrecomp-patched
	rm -rf $(DIST_DIR)
	mkdir -p $(DIST_DIR)/bin $(DIST_DIR)/module/GXRuntime/include/core \
		$(DIST_DIR)/module/GXRuntime/src/core $(DIST_DIR)/module/abi
	cp $(LAUNCHER_BIN) $(DIST_DIR)/
	cp $(MODERNGEKKO_BUILD)/moderngekko-run $(DOLRECOMP_PATCHED_BUILD)/dolrecomp $(DIST_DIR)/bin/
	cp -r $(MODERNGEKKO_BUILD)/Sys $(DIST_DIR)/bin/
	mkdir -p $(DIST_DIR)/bin/Sys/GameSettings
	cp packaging/GameSettings/GG4E08.ini $(DIST_DIR)/bin/Sys/GameSettings/
	cp $(MG_VENDOR)/module-template/module_export.c $(MG_VENDOR)/module-template/module.exports \
		$(DIST_DIR)/module/
	cp src/module/smc_watch.c $(DIST_DIR)/module/
	cp $(MG_VENDOR)/GXRuntime/include/core/cpu.h $(MG_VENDOR)/GXRuntime/include/core/types.h \
		$(DIST_DIR)/module/GXRuntime/include/core/
	cp $(MG_VENDOR)/GXRuntime/src/core/cpu.c $(MG_VENDOR)/GXRuntime/src/core/cpu_exception.c \
		$(MG_VENDOR)/GXRuntime/src/core/cpu_interpreter.c \
		$(MG_VENDOR)/GXRuntime/src/core/cpu_interpreter_float.c \
		$(MG_VENDOR)/GXRuntime/src/core/cpu_interpreter_integer.c \
		$(MG_VENDOR)/GXRuntime/src/core/cpu_interpreter_table.c \
		$(MG_VENDOR)/GXRuntime/src/core/cpu_interpreter_private.h \
		$(DIST_DIR)/module/GXRuntime/src/core/
	@# Parches propios sobre las cabeceras y fuentes de GXRuntime que compila el módulo.
	@for p in $(sort $(wildcard patches/DolRecomp/GXRuntime/*.patch)); do \
		patch -s -p1 --forward --no-backup-if-mismatch -d $(DIST_DIR)/module/GXRuntime < "$$p" && \
		echo "parche aplicado: $$p" || exit 1; \
	done
	cp $(MG_VENDOR)/Source/Core/Core/PowerPC/StaticRecomp/StaticRecompABI.h $(DIST_DIR)/module/abi/
	cp recomplauncher.json packaging/check-system.sh packaging/THIRD-PARTY.md $(DIST_DIR)/
	mkdir -p $(DIST_DIR)/licenses/Dolphin-LICENSES
	cp LICENSE $(DIST_DIR)/licenses/GPL-3.0.txt
	cp $(MODERNGEKKO_DIR)/LICENSE $(DIST_DIR)/licenses/ModernGekko-LICENSE.txt
	cp $(DOLRECOMP_DIR)/LICENSE $(DIST_DIR)/licenses/DolRecomp-LICENSE.txt
	cp $(MG_VENDOR)/COPYING $(DIST_DIR)/licenses/Dolphin-COPYING.txt
	cp $(MG_VENDOR)/LICENSES/*.txt $(DIST_DIR)/licenses/Dolphin-LICENSES/
	cp $(MG_VENDOR)/Externals/licenses.md $(DIST_DIR)/licenses/Dolphin-Externals-licenses.md
	cp $(SDL_SRC)/LICENSE.txt $(DIST_DIR)/licenses/SDL-LICENSE.txt
	cp $(MG_VENDOR)/Externals/libusb/libusb/COPYING $(DIST_DIR)/licenses/libusb-COPYING.txt
	@# Textos que los paquetes precompilados de Dawn y nod no traen (packaging/licenses/FUENTES.md).
	cp packaging/licenses/*.txt $(DIST_DIR)/licenses/
	@# Toolchain recortado: binarios sin símbolos y solo las cabeceras que abre la
	@# build del módulo (tools/toolchain-used.txt, medido con `ninja -t deps`).
	@if [ -d $(TOOLCHAIN_DIR) ]; then \
		mkdir -p $(DIST_DIR)/toolchain/bin && \
		cp -a $(TOOLCHAIN_DIR)/bin/clang $(TOOLCHAIN_DIR)/bin/ld.lld $(DIST_DIR)/toolchain/bin/ && \
		for b in clang-23 lld ninja; do strip --strip-all -o $(DIST_DIR)/toolchain/bin/$$b $(TOOLCHAIN_DIR)/bin/$$b; done && \
		tar -C $(TOOLCHAIN_DIR) -cf - -T tools/toolchain-used.txt | tar -C $(DIST_DIR)/toolchain -xf - && \
		cp $(TOOLCHAIN_DIR)/licenses/llvm.txt $(DIST_DIR)/licenses/LLVM-LICENSE.txt && \
		cp $(TOOLCHAIN_DIR)/licenses/ninja.txt $(DIST_DIR)/licenses/ninja-COPYING.txt && \
		cp $(TOOLCHAIN_DIR)/sysroot/usr/share/doc/libc6-dev/copyright $(DIST_DIR)/licenses/glibc-COPYRIGHT.txt; \
	else echo "aviso: sin toolchain ($(TOOLCHAIN_DIR)); ejecuta tools/fetch-toolchain.py"; fi
	@du -sh $(DIST_DIR)

# --- Release con el runtime nativo -------------------------------------------------
# make release   monta dist/nativo/gatcha-force: gatcha-force, bin/ (runtime, gatcha-dol y dolrecomp ya
#                compilados), module/ (lo que prepare compila junto al código del juego), toolchain y
#                licencias. No necesita la ISO ni ModernGekko.
# make tarball   lo mismo y dist/GatchaForce-$(VERSION)-Linux-x64.tar.xz
# Los símbolos se quedan en build/release, para leer la pila de los informes de fallo.
VERSION ?= 0.4.0
STAGE   ?= beta
TARBALL := dist/GatchaForce-$(VERSION)-Linux-x64.tar.xz
REL     := dist/nativo/gatcha-force
RELB    := build/release
RELDEPS := $(RELB)/_deps
RELEASE_JOBS ?= 14

.PHONY: release
release:
	@test -x $(TOOLCHAIN_DIR)/bin/clang || { echo "Falta el toolchain: python3 tools/fetch-toolchain.py"; exit 1; }
	cmake -S runtime -B $(RELB) -G Ninja -DCMAKE_BUILD_TYPE=Release -DGATCHA_RELEASE=ON \
		"-DGATCHA_RELEASE_VERSION=$(VERSION) ($(STAGE))" -DCMAKE_C_FLAGS=-g1 -DCMAKE_CXX_FLAGS=-g1
	CMAKE_BUILD_PARALLEL_LEVEL=$(RELEASE_JOBS) ninja -C $(RELB) -j$(RELEASE_JOBS) \
		gatcha-runtime gatcha-force gatcha-dol gatcha-texturas gatcha_dolrecomp gatcha_font
	rm -rf $(REL)
	mkdir -p $(REL)/bin $(REL)/module/GXRuntime/include/core $(REL)/module/GXRuntime/src/core \
		$(REL)/toolchain/bin $(REL)/licenses
	strip -o $(REL)/gatcha-force $(RELB)/gatcha-force
	strip -o $(REL)/bin/gatcha-runtime $(RELB)/gatcha-runtime
	strip -o $(REL)/bin/gatcha-dol $(RELB)/gatcha-dol
	strip -o $(REL)/bin/gatcha-texturas $(RELB)/gatcha-texturas
	cp -r runtime/modelos $(REL)/bin/
	strip -o $(REL)/bin/dolrecomp $(RELB)/dolrecomp-build/dolrecomp
	cp $(RELB)/font_ansi.bin $(RELB)/DroidSans.ttf $(RELB)/font_ansi-LICENSE.txt \
		$(RELB)/LilitaOne-Regular.ttf $(RELB)/LilitaOne-OFL.txt $(REL)/bin/
	cp packaging/icono/gatcha-force-512.png $(REL)/bin/gatcha-force.png
	cp runtime/module/module_glue.c runtime/module/gg4e08_module.h runtime/sdk/GG4E08-hooks.txt $(REL)/module/
	cp runtime/third_party/GXRuntime/include/core/*.h $(REL)/module/GXRuntime/include/core/
	cp runtime/third_party/GXRuntime/src/core/cpu*.[ch] $(REL)/module/GXRuntime/src/core/
	cp recomplauncher.json packaging/check-system.sh packaging/THIRD-PARTY.md $(REL)/
	cp -a $(TOOLCHAIN_DIR)/bin/clang $(TOOLCHAIN_DIR)/bin/ld.lld $(REL)/toolchain/bin/
	for b in clang-23 lld ninja; do strip -o $(REL)/toolchain/bin/$$b $(TOOLCHAIN_DIR)/bin/$$b || exit 1; done
	tar -C $(TOOLCHAIN_DIR) -cf - -T tools/toolchain-used.txt | tar -C $(REL)/toolchain -xf -
	cp LICENSE $(REL)/licenses/GPL-3.0.txt
	cp $(DOLRECOMP_DIR)/LICENSE $(REL)/licenses/DolRecomp-LICENSE.txt
	cp packaging/licenses/*.txt $(REL)/licenses/
	cp lib/aurora/LICENSE $(REL)/licenses/aurora-LICENSE.txt
	cp $(RELDEPS)/sdl-src/LICENSE.txt $(REL)/licenses/SDL-LICENSE.txt
	cp $(RELDEPS)/imgui-src/LICENSE.txt $(REL)/licenses/imgui-LICENSE.txt
	cp $(RELDEPS)/abseil-cpp-src/LICENSE $(REL)/licenses/abseil-LICENSE.txt
	cp $(RELDEPS)/xxhash-src/LICENSE $(REL)/licenses/xxHash-LICENSE.txt
	cp $(RELDEPS)/ncnn-src/LICENSE.txt $(REL)/licenses/ncnn-LICENSE.txt
	cp $(RELDEPS)/ncnn-src/glslang/LICENSE.txt $(REL)/licenses/glslang-LICENSE.txt
	cp runtime/third_party/bc7enc/LICENSE $(REL)/licenses/bc7enc-LICENSE.txt
	cp $(RELDEPS)/fmt-src/LICENSE $(REL)/licenses/fmt-LICENSE.txt
	cp $(RELDEPS)/tracy-src/LICENSE $(REL)/licenses/tracy-LICENSE.txt
	cp $(RELDEPS)/nlohmann_json-src/LICENSE.MIT $(REL)/licenses/nlohmann-json-LICENSE.txt
	cp $(TOOLCHAIN_DIR)/licenses/llvm.txt $(REL)/licenses/LLVM-LICENSE.txt
	cp $(TOOLCHAIN_DIR)/licenses/ninja.txt $(REL)/licenses/ninja-COPYING.txt
	cp $(TOOLCHAIN_DIR)/sysroot/usr/share/doc/libc6-dev/copyright $(REL)/licenses/glibc-COPYRIGHT.txt
	@du -sh $(REL)

tarball: release
	tar -C dist/nativo --owner=0 --group=0 --numeric-owner --sort=name -cf - gatcha-force | xz -T0 -6 > $(TARBALL)
	@ls -la $(TARBALL); sha256sum $(TARBALL)

# --- Steam Deck: ciclo de desarrollo por SSH ---------------------------------------
# make deck-sync    compila en el PC (release + módulo con el clang de la release) y lo
#                   copia con rsync a ~/gatcha-force-dev en la Deck, módulo incluido
# make deck-run     arranca en la sesión gráfica de la Deck y trae el log
#                   (DECK_ARGS="--graphics Null", SECONDS_LIMIT=60)
# make deck-bench   tools/bench/bench.py en la Deck; resultados en build/deck/bench-results
#                   (BENCH_ARGS="--graphics Null --speed-limit 0")
# VARIANT da nombre a cada build del módulo ({data} en build/deck/data-$(VARIANT) y en
# ~/gatcha-force-dev/data-$(VARIANT)). No se toca la instalación de RecompLauncher.
DECK ?=
VARIANT ?= base
GAME_ISO ?= iso/Gotcha Force (USA).iso
DECK_DATA := build/deck/data-$(VARIANT)
DECK_ARGS ?=
BENCH_ARGS ?=
export DECK VARIANT SECONDS_LIMIT GATCHA_EXTRA_CFLAGS GATCHA_LTO GATCHA_DIRECT_CALLS GATCHA_MEM_JOURNAL \
       GATCHA_SMC_WATCH

deck-module: dist
	$(DIST_DIR)/gatcha-force --prepare "--game=$(GAME_ISO)" --data $(DECK_DATA)

deck-sync: deck-module
	DATA=$(DECK_DATA) sh tools/deck/deck.sh sync

deck-run:
	sh tools/deck/deck.sh run $(DECK_ARGS)

deck-bench:
	sh tools/deck/deck.sh bench $(BENCH_ARGS)

# Con el juego abierto con deck-run: make deck-savestate NAME=combate1
deck-savestate:
	sh tools/deck/deck.sh savestate $(NAME)

# --- cleanup -------------------------------------------------------------------

clean-extracted:
	rm -rf $(EXTRACTED_ROOT) generated $(MODULES_DIR)

clean-tools:
	rm -rf $(DOLRECOMP_BUILD) $(MODERNGEKKO_BUILD)

clean: clean-extracted clean-tools
	rm -rf dist build/gatcha-force
