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
        deck-module deck-sync deck-run deck-bench deck-savestate dolrecomp-patched fpcheck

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

# Tarball para probar en Linux / Steam Deck: dist/GatchaForce-<versión>-Linux-x64.tar.xz
VERSION ?= 0.0.4
TARBALL := dist/GatchaForce-$(VERSION)-Linux-x64.tar.xz

tarball: dist
	tar -C dist -cf - gatcha-force | xz -T0 -6 > $(TARBALL)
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

# --- Prueba bit a bit de los parches de coma flotante de GXRuntime (tools/fpcheck) --------
# Compara GXRuntime con todos los parches de patches/DolRecomp/GXRuntime (build/fpcheck/new)
# contra el mismo sin FPCHECK_PATCH (build/fpcheck/base, lo que hay hoy), con el clang de la
# toolchain y las opciones del módulo. Las fuentes .c son las de "new".
FPCHECK_DIR   := build/fpcheck
FPCHECK_CC    ?= $(TOOLCHAIN_DIR)/bin/clang
FPCHECK_N     ?= 3000000
FPCHECK_PATCH ?= patches/DolRecomp/GXRuntime/0002-paired-single-fast-path.patch
FPCHECK_FLAGS := -O2 -std=gnu11 -ffp-contract=off -fno-fast-math -DNDEBUG \
	-DDOLRECOMP_NO_MEM_WRITE_JOURNAL -DDOLRECOMP_CPU_GEKKO

fpcheck:
	rm -rf $(FPCHECK_DIR)
	@for t in base new; do \
		d=$(FPCHECK_DIR)/$$t/GXRuntime; \
		mkdir -p $$d/include/core $$d/src/core || exit 1; \
		cp $(MG_VENDOR)/GXRuntime/include/core/cpu.h $(MG_VENDOR)/GXRuntime/include/core/types.h \
			$$d/include/core/ || exit 1; \
		cp $(MG_VENDOR)/GXRuntime/src/core/cpu.c $(MG_VENDOR)/GXRuntime/src/core/cpu_exception.c \
			$(MG_VENDOR)/GXRuntime/src/core/cpu_interpreter.c \
			$(MG_VENDOR)/GXRuntime/src/core/cpu_interpreter_float.c \
			$(MG_VENDOR)/GXRuntime/src/core/cpu_interpreter_integer.c \
			$(MG_VENDOR)/GXRuntime/src/core/cpu_interpreter_table.c \
			$(MG_VENDOR)/GXRuntime/src/core/cpu_interpreter_private.h $$d/src/core/ || exit 1; \
		for p in $(sort $(wildcard patches/DolRecomp/GXRuntime/*.patch)); do \
			if [ $$t = base ] && [ "$$p" = "$(FPCHECK_PATCH)" ]; then continue; fi; \
			patch -s -p1 --forward --no-backup-if-mismatch -d $$d < "$$p" || exit 1; \
		done; \
	done
	$(FPCHECK_CC) $(FPCHECK_FLAGS) -I$(FPCHECK_DIR)/base/GXRuntime/include \
		-c tools/fpcheck/ref.c -o $(FPCHECK_DIR)/ref.o
	$(FPCHECK_CC) $(FPCHECK_FLAGS) -Wno-comment -I$(FPCHECK_DIR)/new/GXRuntime/include \
		-I$(FPCHECK_DIR)/new/GXRuntime/src -o $(FPCHECK_DIR)/ps_equiv tools/fpcheck/ps_equiv.c \
		$(FPCHECK_DIR)/ref.o $(FPCHECK_DIR)/new/GXRuntime/src/core/*.c -lm
	$(FPCHECK_DIR)/ps_equiv $(FPCHECK_N)

# --- cleanup -------------------------------------------------------------------

clean-extracted:
	rm -rf $(EXTRACTED_ROOT) generated $(MODULES_DIR)

clean-tools:
	rm -rf $(DOLRECOMP_BUILD) $(MODERNGEKKO_BUILD)

clean: clean-extracted clean-tools
	rm -rf dist build/gatcha-force
