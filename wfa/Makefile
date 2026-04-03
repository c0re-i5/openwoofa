# WFA - Weapons Factory Arena
# Game module Makefile for building native shared libraries (.so / .dll)
# These load into the Quake3e engine at runtime.
#
# Usage:
#   make          - build all three modules (qagame, cgame, ui)
#   make game     - build qagame only
#   make cgame    - build cgame only
#   make ui       - build ui only
#   make clean    - remove build artifacts
#   make install  - copy .so files to Q3 mod directory
#
# Requires: gcc (or cc)

CC=gcc
CFLAGS=-Wall -Wno-unused-but-set-variable -Wno-unused-variable \
       -fPIC -O2 -pipe -fno-strict-aliasing
LDFLAGS=-shared -lm

BUILDDIR=build
INSTALLDIR ?= $(HOME)/.q3a/wfa/

# Architecture detection
ARCH=$(shell uname -m)
ifeq ($(ARCH),x86_64)
  ARCHSUFFIX=x86_64
else ifeq ($(ARCH),aarch64)
  ARCHSUFFIX=aarch64
else
  ARCHSUFFIX=$(ARCH)
endif

# Platform detection
PLATFORM=$(shell uname -s | tr '[:upper:]' '[:lower:]')
ifeq ($(PLATFORM),linux)
  SOSUFFIX=so
else ifeq ($(PLATFORM),darwin)
  SOSUFFIX=dylib
else
  SOSUFFIX=so
endif

# Output names (Q3e naming convention)
GAME_SO=qagame$(ARCHSUFFIX).$(SOSUFFIX)
CGAME_SO=cgame$(ARCHSUFFIX).$(SOSUFFIX)
UI_SO=ui$(ARCHSUFFIX).$(SOSUFFIX)

#############################################################################
# Source files
#############################################################################

GAME_SRC = \
	code/game/g_main.c \
	code/game/g_syscalls.c \
	code/game/g_active.c \
	code/game/g_arenas.c \
	code/game/g_bot.c \
	code/game/g_client.c \
	code/game/g_cmds.c \
	code/game/g_combat.c \
	code/game/g_items.c \
	code/game/g_mem.c \
	code/game/g_misc.c \
	code/game/g_missile.c \
	code/game/g_mover.c \
	code/game/g_session.c \
	code/game/g_spawn.c \
	code/game/g_svcmds.c \
	code/game/g_target.c \
	code/game/g_team.c \
	code/game/g_trigger.c \
	code/game/g_utils.c \
	code/game/g_weapon.c \
	code/game/ai_chat.c \
	code/game/ai_cmd.c \
	code/game/ai_dmnet.c \
	code/game/ai_dmq3.c \
	code/game/ai_main.c \
	code/game/ai_team.c \
	code/game/ai_vcmd.c \
	code/game/bg_misc.c \
	code/game/bg_pmove.c \
	code/game/bg_slidemove.c \
	code/game/q_math.c \
	code/game/q_shared.c \
	code/game/g_wfa_class.c \
	code/game/g_wfa_abilities.c \
	code/game/g_wfa_match.c

CGAME_SRC = \
	code/cgame/cg_main.c \
	code/cgame/cg_syscalls.c \
	code/cgame/cg_consolecmds.c \
	code/cgame/cg_draw.c \
	code/cgame/cg_drawtools.c \
	code/cgame/cg_effects.c \
	code/cgame/cg_ents.c \
	code/cgame/cg_event.c \
	code/cgame/cg_info.c \
	code/cgame/cg_localents.c \
	code/cgame/cg_marks.c \
	code/cgame/cg_players.c \
	code/cgame/cg_playerstate.c \
	code/cgame/cg_predict.c \
	code/cgame/cg_scoreboard.c \
	code/cgame/cg_servercmds.c \
	code/cgame/cg_snapshot.c \
	code/cgame/cg_view.c \
	code/cgame/cg_weapons.c \
	code/cgame/cg_wfamenu.c \
	code/cgame/cg_newdraw.c \
	code/ui/ui_shared.c \
	code/game/bg_misc.c \
	code/game/bg_pmove.c \
	code/game/bg_slidemove.c \
	code/game/q_math.c \
	code/game/q_shared.c

UI_SRC = \
	code/ui/ui_main.c \
	code/ui/ui_syscalls.c \
	code/ui/ui_atoms.c \
	code/ui/ui_players.c \
	code/ui/ui_gameinfo.c \
	code/ui/ui_shared.c \
	code/ui/ui_util.c \
	code/game/bg_misc.c \
	code/game/q_math.c \
	code/game/q_shared.c

# Object files
GAME_OBJ = $(patsubst %.c,$(BUILDDIR)/game/%.o,$(notdir $(GAME_SRC)))
CGAME_OBJ = $(patsubst %.c,$(BUILDDIR)/cgame/%.o,$(notdir $(CGAME_SRC)))
UI_OBJ = $(patsubst %.c,$(BUILDDIR)/ui/%.o,$(notdir $(UI_SRC)))

#############################################################################
# Include paths
#############################################################################

GAME_INC = -Icode/game -Icode/cgame -Icode/ui
CGAME_INC = -Icode/cgame -Icode/game -Icode/ui
UI_INC = -Icode/ui -Icode/game

#############################################################################
# Targets
#############################################################################

.PHONY: all game cgame ui clean install

all: game cgame ui

game: $(BUILDDIR)/$(GAME_SO)
cgame: $(BUILDDIR)/$(CGAME_SO)
ui: $(BUILDDIR)/$(UI_SO)

# Create build directories
$(BUILDDIR)/game $(BUILDDIR)/cgame $(BUILDDIR)/ui:
	@mkdir -p $@

#############################################################################
# qagame (server-side game module)
#############################################################################

$(BUILDDIR)/$(GAME_SO): $(GAME_OBJ)
	$(CC) -o $@ $^ $(LDFLAGS)
	@echo "Built: $@"

$(BUILDDIR)/game/%.o: code/game/%.c | $(BUILDDIR)/game
	$(CC) $(CFLAGS) -DQAGAME $(GAME_INC) -c -o $@ $<

#############################################################################
# cgame (client-side game module)
#############################################################################

$(BUILDDIR)/$(CGAME_SO): $(CGAME_OBJ)
	$(CC) -o $@ $^ $(LDFLAGS)
	@echo "Built: $@"

$(BUILDDIR)/cgame/%.o: code/cgame/%.c | $(BUILDDIR)/cgame
	$(CC) $(CFLAGS) -DCGAME $(CGAME_INC) -c -o $@ $<

$(BUILDDIR)/cgame/%.o: code/game/%.c | $(BUILDDIR)/cgame
	$(CC) $(CFLAGS) -DCGAME $(CGAME_INC) -c -o $@ $<

$(BUILDDIR)/cgame/%.o: code/ui/%.c | $(BUILDDIR)/cgame
	$(CC) $(CFLAGS) -DCGAME $(CGAME_INC) -c -o $@ $<

#############################################################################
# ui (user interface module)
#############################################################################

$(BUILDDIR)/$(UI_SO): $(UI_OBJ)
	$(CC) -o $@ $^ $(LDFLAGS)
	@echo "Built: $@"

$(BUILDDIR)/ui/%.o: code/ui/%.c | $(BUILDDIR)/ui
	$(CC) $(CFLAGS) -DUI $(UI_INC) -c -o $@ $<

$(BUILDDIR)/ui/%.o: code/game/%.c | $(BUILDDIR)/ui
	$(CC) $(CFLAGS) -DUI $(UI_INC) -c -o $@ $<

#############################################################################
# Utility targets
#############################################################################

clean:
	rm -rf $(BUILDDIR)

install: all
	@mkdir -p $(INSTALLDIR)
	cp $(BUILDDIR)/$(GAME_SO) $(INSTALLDIR)
	cp $(BUILDDIR)/$(CGAME_SO) $(INSTALLDIR)
	cp $(BUILDDIR)/$(UI_SO) $(INSTALLDIR)
	@echo "Installed to $(INSTALLDIR)"
