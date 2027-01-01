# The engine's rules: the C ABI's check, the runtime's core, and a fragment
# for each of play math, the Dreamcast's frame owner, the PC backend and the
# native slice. The Makefile reads this file for ENGINE_GOALS and for
# make pc alone, so make all, check, dc, dc-disc and dc-check read no make
# file under engine/. A run that names one of DC_GOALS beside a goal this
# file is read for reads both sets of rules. So that it builds what make dc
# alone builds, no rule here or in a fragment has a target under build/dc/
# or sets GCCFLAGS, DC_ADDED or DC_REPLACED, as a test holds

# The engine's scripts need Python 3.9: marks.py joins two dicts with |,
# census.py calls str.removeprefix, and boundary.py functools.cache
ifneq ($(shell $(python) -c 'import sys; print(sys.version_info >= (3, 9))'),True)
$(error the engine's goals need Python 3.9 or later, as $(or $(value PYTHON),python3))
endif

# The engine's host code builds with the host's compilers: CC for C, and
# CXX, make's g++ unless the environment names another, for C++, but where a
# rule names one of the native slice's own, as below. The flags hold what a
# compiler can of ENGINE.md#c-abi and of the C++ the runtime may use
ENGINE_CFLAGS   := -std=c17 -Wall -Wextra -Werror -pedantic
ENGINE_CXXFLAGS := -std=c++17 -fno-exceptions -fno-rtti -Wall -Wextra -Werror -pedantic
ENGINE_INCLUDE  := engine/include
$(call check_host,$(firstword $(CC)) $(firstword $(CXX)))
# CC comes from the command line, the environment or make's own name for
# it, and CXX from the environment or make's own: the Makefile's SETTINGS
# take no CXX on the command line. The host gives each its release, so no
# file's date tracks either. A record holds each compiler's command and the version it
# gives, as the Makefile's record of CC holds its command, and each object or
# program a compiler builds depends on that compiler's record
ENGINE_CC  := build/engine/cc.txt
ENGINE_CXX := build/engine/c++.txt
$(call record,$(ENGINE_CC),$(CC) $(shell $(CC) --version 2> /dev/null))
$(call record,$(ENGINE_CXX),$(CXX) $(shell $(CXX) --version 2> /dev/null))
# SH_ELF's GCC, where it is in place, compiles the two checks of SH-4's
# layout, and a record holds it the same way: another SH_ELF, or another
# GCC there, runs each check again
ENGINE_SH4 := $(if $(wildcard $(SH_ELF)/bin/sh-elf-gcc),build/engine/abi/sh4.ok)
ENGINE_SH4_CC := build/engine/sh4-cc.txt
ifneq ($(ENGINE_SH4),)
$(call record,$(ENGINE_SH4_CC),$(SH_ELF)/bin/sh-elf-gcc $(shell $(SH_ELF)/bin/sh-elf-gcc --version 2> /dev/null))
endif

# engine-test compiles engine/tests/abi.c as C and as C++ and runs each.
# Where SH_ELF's GCC is in place, it compiles abi.c for SH-4 as well, and
# the header's asserts hold each record's layout on a 32-bit target. A
# fragment adds its own tests to engine-test
ENGINE_ABI_DEPS := engine/tests/abi.c engine/include/sa_engine.h engine/engine.mk
build/engine/abi/c: $(ENGINE_ABI_DEPS) $(ENGINE_CC)
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(ENGINE_CFLAGS) -I$(ENGINE_INCLUDE) -o $@ $<
build/engine/abi/c++: $(ENGINE_ABI_DEPS) $(ENGINE_CXX)
	$(Q)mkdir -p $(@D)
	$(Q)$(CXX) $(ENGINE_CXXFLAGS) -I$(ENGINE_INCLUDE) -x c++ -o $@ $<
build/engine/abi/sh4.ok: $(ENGINE_ABI_DEPS) $(ENGINE_SH4_CC)
	$(Q)mkdir -p $(@D)
	$(Q)$(SH_ELF)/bin/sh-elf-gcc -ml -m4-single-only -ffreestanding $(ENGINE_CFLAGS) -I$(ENGINE_INCLUDE) \
		-fsyntax-only $<
	$(Q)touch $@
engine-test: build/engine/abi/c build/engine/abi/c++ $(ENGINE_SH4) build/engine/tests/runtime
	$(Q)build/engine/abi/c && build/engine/abi/c++
	@$(call status,abi,C17 and C++17$(if $(ENGINE_SH4),$(comma) and SH-4's layout,$(comma) but no SH-4 GCC at $(SH_ELF)))
	$(Q)build/engine/tests/runtime
	@$(call status,engine,the runtime's core)

# The message window's upload, src/system/util.c, on a host under
# NONMATCHING: engine/tests/bitmap_queue.c links it with stand-ins for Ninja
# and the game, and checks that a draw after a bitmap is queued shows its new
# pixels, which on the Dreamcast the frame's end gave it. The stub fonts come
# from make stub-bodies, and main.h's void main is util.c's warning
BITMAP_QUEUE_TESTED := engine/tests/bitmap_queue.c src/system/util.c
build/engine/tests/bitmap_queue: $(BITMAP_QUEUE_TESTED) src/system/bitmap.h $(NATIVE_PRELUDE) engine/engine.mk \
		$(ENGINE_CLANG)
	$(Q)mkdir -p $(@D)
	$(Q)$(NATIVE_CC) -std=gnu17 -g -Wall -Wextra -Werror -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast \
		-Wno-missing-field-initializers -Wno-unused-variable -Wno-main-return-type -DNONMATCHING $(REGION_CPP) \
		-include engine/native/prelude.h -Isrc -I. -Ibuild/stub/src -idirafter sdk/include -MD -MP -MF $@.d \
		-o $@ $(BITMAP_QUEUE_TESTED)
-include build/engine/tests/bitmap_queue.d
engine-test: engine-bitmap-queue
engine-bitmap-queue: build/engine/tests/bitmap_queue
	$(Q)build/engine/tests/bitmap_queue
	@$(call status,bitmap queue,a queued message window drawn before the frame's end shows its new page)
.PHONY: engine-bitmap-queue

# The port's skip, src/event/skip.c, for the host under NONMATCHING.
# engine/tests/skip_guard.c links it with stand-ins for the game, and checks
# that Start skips only on a fresh press past the event's first second
SKIP_GUARD_TESTED := engine/tests/skip_guard.c src/event/skip.c
build/engine/tests/skip_guard: $(SKIP_GUARD_TESTED) $(NATIVE_PRELUDE) engine/engine.mk $(ENGINE_CLANG)
	$(Q)mkdir -p $(@D)
	$(Q)$(NATIVE_CC) -std=gnu17 -g -Wall -Wextra -Werror -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast \
		-Wno-missing-field-initializers -DNONMATCHING $(REGION_CPP) -include engine/native/prelude.h -Isrc -I. \
		-idirafter sdk/include -MD -MP -MF $@.d -o $@ $(SKIP_GUARD_TESTED) -lm
-include build/engine/tests/skip_guard.d
engine-test: engine-skip-guard
engine-skip-guard: build/engine/tests/skip_guard
	$(Q)build/engine/tests/skip_guard
	@$(call status,skip guard,Start skips an event only on a fresh press past its first second)
.PHONY: engine-skip-guard

# The staff roll's skip, modules/summary/roll_skip.h, which calls nothing of
# the game. engine/tests/roll_skip.c checks that Start skips only on a second
# press, past the first's half second and while the prompt shows
build/engine/tests/roll_skip: engine/tests/roll_skip.c $(NATIVE_PRELUDE) engine/engine.mk $(ENGINE_CLANG)
	$(Q)mkdir -p $(@D)
	$(Q)$(NATIVE_CC) -std=gnu17 -g -Wall -Wextra -Werror -DNONMATCHING $(REGION_CPP) -include engine/native/prelude.h \
		-Isrc -Imodules -I. -idirafter sdk/include -MD -MP -MF $@.d -o $@ $<
-include build/engine/tests/roll_skip.d
engine-test: engine-roll-skip
engine-roll-skip: build/engine/tests/roll_skip
	$(Q)build/engine/tests/roll_skip
	@$(call status,roll skip,Start skips the staff roll only on a second press while the prompt shows)
.PHONY: engine-roll-skip

# The game's side of the ABI's mode. engine-test builds the game's frame end,
# src/system/pace.c, for the host, under NONMATCHING and with the Dreamcast
# engine's sa_dc.h, and links it with engine/tests/pace.c, an engine of the
# test's own, in place of the game and a backend. The host's headers come
# ahead of the SDK's, which holds a C library's own
PACE_TESTED := engine/tests/pace.c src/system/pace.c
build/engine/tests/pace: $(PACE_TESTED) src/system/port.h src/system/frame.h src/progress/demo.h \
		src/progress/recorder.h src/stage/stage.h sdk/include/ninja.h sdk/include/njtypes.h sdk/include/sg_xpt.h \
		engine/dc/dreamcast.h engine/dc/sa_dc.h $(ENGINE_INCLUDE)/sa_engine.h engine/engine.mk $(ENGINE_CC)
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) -std=gnu17 -Wall -Wextra -Werror -DNONMATCHING $(REGION_CPP) -I$(ENGINE_INCLUDE) -Iengine/dc -Isrc \
		-idirafter sdk/include -o $@ $(PACE_TESTED)
engine-test: engine-pace
engine-pace: build/engine/tests/pace
	$(Q)build/engine/tests/pace
	@$(call status,pace,the frame's end under an engine that applies$(comma) holds or refuses the mode)
.PHONY: engine-pace

# What a save keeps of 16:9 and 60 fps. engine-test builds the game's saves,
# src/save/save.c, and the toggles' chord, src/system/port.c, for the host
# as it builds pace.c, and links them with engine/tests/save.c, a game and
# an overlay of the test's own. save.c keeps a table nothing reads, as the
# image does, so the compile takes no warning of an unused variable. save
# builds port.c as the Vita and PC do, and save-dc with PORT_CHORD, which
# gives it the Dreamcast's chord
SAVE_TESTED := engine/tests/save.c src/save/save.c src/system/port.c
SAVE_HEADERS := src/save/save.h src/save/card.h src/save/minigame.h src/system/port.h \
		src/system/chord.h src/system/pad.h src/system/timer.h src/progress/progress.h src/stage/stage.h \
		src/player/player.h src/collision/ground.h src/hud/hud.h sdk/include/ninja.h sdk/include/njtypes.h \
		sdk/include/sg_xpt.h sdk/include/shinobi.h sdk/include/machine.h engine/dc/dreamcast.h engine/engine.mk \
		$(ENGINE_CC)
build/engine/tests/save-dc: SAVE_CHORD := -DPORT_CHORD
build/engine/tests/save build/engine/tests/save-dc: $(SAVE_TESTED) $(SAVE_HEADERS)
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) -std=gnu17 -Wall -Wextra -Werror -Wno-unused-variable -DNONMATCHING $(REGION_CPP) $(SAVE_CHORD) -Isrc \
		-idirafter sdk/include -o $@ $(SAVE_TESTED)
engine-test: engine-save
engine-save: build/engine/tests/save build/engine/tests/save-dc
	$(Q)build/engine/tests/save
	$(Q)build/engine/tests/save-dc
	@$(call status,save,a save's load and store of the toggles$(comma) and the chord on the Dreamcast alone)
.PHONY: engine-save

# Ice Cap's release of the texture lists a load writes over, and the act
# walks' reads of Chaos 7's record. engine-test builds the game's texture
# lists, src/system/texture.c, for the host as it builds save.c, and links
# them with engine/tests/texture.c, which gives the stage a table and
# Chaos 7 a record of its own and keeps each load and release. texture.c
# too keeps a table nothing reads. Its other tables name the lists, pvms
# and calls of every stage, act and character, which the test never
# reaches. The link takes each name it lacks at 0, as owner.mk's link of
# Kamui's frame does, so the test runs where that one does, on x86-64
# Linux. texture.c includes a header for each of those tables, so each
# object's .d file keeps its headers. its text table comes from make's stub,
# written without the disc
ifeq ($(HOST),Linux x86_64)
TEXTURE_TESTED := engine/tests/texture.c src/system/texture.c
TEXTURE_OBJ := $(TEXTURE_TESTED:%.c=build/engine/tests/texture-obj/%.o)
$(TEXTURE_OBJ): build/engine/tests/texture-obj/%.o: %.c engine/engine.mk $(ENGINE_CC) | build/stub/src/system/texture/text.inc
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) -std=gnu17 -Wall -Wextra -Werror -Wno-unused-variable -Wno-sign-compare -fno-pie -DNONMATCHING $(REGION_CPP) -Isrc -Imodules \
		-Ibuild/stub/src \
		-idirafter sdk/include -MD -MP -MF $(@:.o=.d) -c -o $@ $<
-include $(TEXTURE_OBJ:.o=.d)
build/engine/tests/texture: $(TEXTURE_OBJ)
	$(Q)$(CC) -no-pie -Wl,--unresolved-symbols=ignore-all -o $@ $^
engine-test: engine-texture
engine-texture: build/engine/tests/texture
	$(Q)build/engine/tests/texture
	@$(call status,texture,Ice Cap's release of the lists a load writes over$(comma) and the stage's after it$(comma) and the acts' reads of Chaos 7's record)
.PHONY: engine-texture
endif

# The runtime's core, engine/runtime/, which every program of the engine's
# links beside one backend. Its test links it beside a backend of its own
ENGINE_RUNTIME_OBJ := build/engine/runtime/engine.o
build/engine/runtime/%.o: engine/runtime/%.cpp engine/runtime/runtime.h engine/include/sa_engine.h engine/engine.mk \
		$(ENGINE_CXX)
	$(Q)mkdir -p $(@D)
	$(Q)$(CXX) $(ENGINE_CXXFLAGS) -I$(ENGINE_INCLUDE) -c -o $@ $<
build/engine/tests/runtime: engine/tests/runtime.cpp $(ENGINE_RUNTIME_OBJ)
	$(Q)mkdir -p $(@D)
	$(Q)$(CXX) $(ENGINE_CXXFLAGS) -I$(ENGINE_INCLUDE) -Iengine/runtime -o $@ $^

# Play math's fragment: every program that plays on a host links the
# library. Make reads it ahead of the other fragments, whose rules take its
# objects' names as make reads them
include engine/mk/play_math.mk

# The native slice's prelude and the headers it includes, which each host
# compile of the game's C reads ahead of its source
NATIVE_PRELUDE := engine/native/prelude.h engine/native/intrinsics.h engine/native/intrinsics_machine.h
# The slice's compiler, clang, which compiles the C of the engine's tests
# that reads the prelude, as it compiles the slice's. A record holds its
# command and the version it gives, as ENGINE_CC's holds CC's. What a test
# builds with it depends on that record, or on the slice's request, which
# holds the version too, where native.mk builds the test as the slice
NATIVE_CC := clang
ENGINE_CLANG := build/engine/clang.txt
$(call record,$(ENGINE_CLANG),$(NATIVE_CC) $(shell $(NATIVE_CC) --version 2> /dev/null))

# The split frame, src/system/present.c, on a host. engine/tests/present.c
# includes it whole, with a game of the test's own, so the test reads the
# split's statics. It includes src/draw/fade.c whole too, the fade whose steps
# draw it as a layer, with the zero bodies make stub-bodies writes for that
# source's tables from the disc. The slice's prelude gives Uint32 its 32
# bits, which present.c's word copies and its hash take. The four warnings
# turned off are present.c's own on a 64-bit host: its casts between a
# pointer and a word, its positional initializers, and a local only the
# Dreamcast uses. tests/test_present.py compiles the test by the same flags
# for make test, with zero bodies of its own
PRESENT_FADE_STUBS := $(filter build/stub/src/draw/fade/%,$(ZERO_INC_FILES))
build/engine/tests/present: engine/tests/present.c src/system/present.c src/system/port.h src/draw/fade.c \
		$(PRESENT_FADE_STUBS) $(NATIVE_PRELUDE) engine/engine.mk $(ENGINE_CLANG)
	$(Q)mkdir -p $(@D)
	$(Q)$(NATIVE_CC) -std=gnu17 -g -Wall -Wextra -Werror -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast \
		-Wno-missing-field-initializers -Wno-unused-variable -DNONMATCHING $(REGION_CPP) -include engine/native/prelude.h \
		-I$(ENGINE_INCLUDE) -Isrc -I. -Ibuild/stub/src -idirafter sdk/include -MD -MP -MF $@.d -o $@ $<
-include build/engine/tests/present.d
engine-test: engine-present
engine-present: build/engine/tests/present
	$(Q)build/engine/tests/present
	@$(call status,present,the split frame's two pictures of tasks that draw first$(comma) move first or hold)
.PHONY: engine-present

# The animal's barrier, src/animal/animal.c, on a host. engine/tests/animal.c
# includes it whole, as engine/tests/present.c includes present.c, so the
# test reads the animal's record and gives the game animal.c calls. The three
# warnings turned off are animal.c's own on a 64-bit host: its cast of a
# pointer to a word, a local no code reads and the parameters none reads.
# The link takes the host's math library for the sines the test gives.
# tests/test_animal.py compiles the test by the same flags for make test
build/engine/tests/animal: engine/tests/animal.c src/animal/animal.c src/system/port.h $(NATIVE_PRELUDE) \
		engine/engine.mk $(ENGINE_CLANG)
	$(Q)mkdir -p $(@D)
	$(Q)$(NATIVE_CC) -std=gnu17 -g -Wall -Wextra -Werror -Wno-pointer-to-int-cast -Wno-unused-variable \
		-Wno-unused-parameter -DNONMATCHING $(REGION_CPP) -include engine/native/prelude.h -I$(ENGINE_INCLUDE) -Isrc -I. \
		-idirafter sdk/include -MD -MP -MF $@.d -o $@ $< -lm
-include build/engine/tests/animal.d
engine-test: engine-animal
engine-animal: build/engine/tests/animal
	$(Q)build/engine/tests/animal
	@$(call status,animal,the barrier's scale and the animal's halfway place in a split frame's two pictures)
.PHONY: engine-animal

# The chances of a dig a movie list takes away, src/progress/movie.c, on a
# host. engine/tests/movie_dig.c includes it whole, with a game of the test's
# own, and plays each list for each character.
# tests/test_movie_dig.py compiles the test by the same flags for make test
build/engine/tests/movie_dig: engine/tests/movie_dig.c src/progress/movie.c src/player/knuckles.h \
		$(NATIVE_PRELUDE) engine/engine.mk $(ENGINE_CLANG)
	$(Q)mkdir -p $(@D)
	$(Q)$(NATIVE_CC) -std=gnu17 -g -Wall -Wextra -Werror -DNONMATCHING $(REGION_CPP) -include engine/native/prelude.h \
		-I$(ENGINE_INCLUDE) -Isrc -Imodules -I. -idirafter sdk/include -MD -MP -MF $@.d -o $@ $<
-include build/engine/tests/movie_dig.d
engine-test: engine-movie-dig
engine-movie-dig: build/engine/tests/movie_dig
	$(Q)build/engine/tests/movie_dig
	@$(call status,dig,the chances of a dig anywhere list 7 takes away$(comma) for all but Knuckles and Big)
.PHONY: engine-movie-dig

# A sound bank the disc lacks, src/sound/sound.c, on a host.
# engine/tests/sound_bank.c includes it whole, with a disc of the test's own,
# and links by --gc-sections, which drops what the test doesn't call. the
# text table is make's stub, written without the disc.
# tests/test_sound_bank.py compiles the test by the same flags for make test
build/engine/tests/sound_bank: engine/tests/sound_bank.c src/sound/sound.c $(NATIVE_PRELUDE) engine/engine.mk \
		$(ENGINE_CLANG) | build/stub/src/sound/sound/text.inc
	$(Q)mkdir -p $(@D)
	$(Q)$(NATIVE_CC) -std=gnu17 -g -Wall -Wextra -Werror -Wno-unused-function -Wno-unused-parameter \
		-Wno-pointer-to-int-cast -DNONMATCHING $(REGION_CPP) -ffunction-sections -fdata-sections \
		-include engine/native/prelude.h -I$(ENGINE_INCLUDE) -Isrc -Ibuild/stub/src -Imodules -I. -idirafter sdk/include \
		-MD -MP -MF $@.d -o $@ $< -Wl,--gc-sections
-include build/engine/tests/sound_bank.d
engine-test: engine-sound-bank
engine-sound-bank: build/engine/tests/sound_bank
	$(Q)build/engine/tests/sound_bank
	@$(call status,bank,a sound bank the disc lacks leaves the sound memory as it is)
.PHONY: engine-sound-bank

# Knuckles' full charge let go by a jump, src/player/knuckles.c, on a host.
# engine/tests/knuckles_heat.c includes it whole, with a game of the test's
# own, and links by --gc-sections, which drops what the test doesn't call.
# the values and the bodies are make's stubs, written without the disc.
# tests/test_knuckles_heat.py compiles the test by the same flags for make test
KNUCKLES_HEAT_STUBS := $(addprefix build/stub/src/player/knuckles/,$(addsuffix .inc,values knuckles_elbow_vertices \
	knuckles_wrist_vertices knuckles_leg_vertices knuckles_toe_vertices knuckles_finger_vertices knuckles_claw_vertices \
	knuckles_piece_line_colors knuckles_piece_lines))
build/engine/tests/knuckles_heat: engine/tests/knuckles_heat.c src/player/knuckles.c $(NATIVE_PRELUDE) engine/engine.mk \
		$(ENGINE_CLANG) | $(KNUCKLES_HEAT_STUBS)
	$(Q)mkdir -p $(@D)
	$(Q)$(NATIVE_CC) -std=gnu17 -g -Wall -Wextra -Werror -DNONMATCHING $(REGION_CPP) -ffunction-sections -fdata-sections \
		-include engine/native/prelude.h -I$(ENGINE_INCLUDE) -Isrc -Ibuild/stub/src -Imodules -I. -idirafter sdk/include \
		-MD -MP -MF $@.d -o $@ $< -Wl,--gc-sections
-include build/engine/tests/knuckles_heat.d
engine-test: engine-knuckles-heat
engine-knuckles-heat: build/engine/tests/knuckles_heat
	$(Q)build/engine/tests/knuckles_heat
	@$(call status,heat,Knuckles homes uncurled where a jump lets go his full charge)
.PHONY: engine-knuckles-heat

# the pad the camera's step reads, engine/sa1/camera_pad.c, on a host, as above.
build/engine/tests/camera_pad: engine/tests/camera_pad.c engine/sa1/camera_pad.c engine/sa1/controls.h $(NATIVE_PRELUDE) \
		engine/engine.mk $(ENGINE_CLANG)
	$(Q)mkdir -p $(@D)
	$(Q)$(NATIVE_CC) -std=gnu17 -g -Wall -Wextra -Werror -DNONMATCHING $(REGION_CPP) -include engine/native/prelude.h \
		-I$(ENGINE_INCLUDE) -Iengine/sa1 -Isrc -Imodules -I. -idirafter sdk/include -MD -MP -MF $@.d -o $@ $<
-include build/engine/tests/camera_pad.d
engine-test: engine-camera-pad
engine-camera-pad: build/engine/tests/camera_pad
	$(Q)build/engine/tests/camera_pad
	@$(call status,camera,the right stick or the d-pad moves the camera alone)
.PHONY: engine-camera-pad

# the VMU's screen, engine/sa1/vmu.c, on a host, as above.
build/engine/tests/vmu: engine/tests/vmu.c engine/sa1/vmu.c engine/sa1/hud.c engine/sa1/vmu.h $(NATIVE_PRELUDE) engine/engine.mk $(ENGINE_CLANG)
	$(Q)mkdir -p $(@D)
	$(Q)$(NATIVE_CC) -std=gnu17 -g -Wall -Wextra -Werror -DNONMATCHING $(REGION_CPP) -include engine/native/prelude.h \
		-I$(ENGINE_INCLUDE) -Iengine/sa1 -Isrc -Imodules -I. -idirafter sdk/include -MD -MP -MF $@.d -o $@ $<
-include build/engine/tests/vmu.d
engine-test: engine-vmu
engine-vmu: build/engine/tests/vmu
	$(Q)build/engine/tests/vmu
	@$(call status,vmu,the picture the game gives the memory card$(comma) and its colors)
.PHONY: engine-vmu

# the Chao whose numbers the port shows, engine/sa1/chao_stats.c, on a host, as above.
build/engine/tests/chao_stats: engine/tests/chao_stats.c engine/sa1/chao_stats.c engine/sa1/chao_stats.h $(NATIVE_PRELUDE) \
		engine/engine.mk $(ENGINE_CLANG)
	$(Q)mkdir -p $(@D)
	$(Q)$(NATIVE_CC) -std=gnu17 -g -Wall -Wextra -Werror -DNONMATCHING $(REGION_CPP) -include engine/native/prelude.h \
		-I$(ENGINE_INCLUDE) -Iengine/sa1 -Iengine/native -Isrc -Imodules -I. -idirafter sdk/include -MD -MP -MF $@.d -o $@ $<
-include build/engine/tests/chao_stats.d
engine-test: engine-chao-stats
engine-chao-stats: build/engine/tests/chao_stats
	$(Q)build/engine/tests/chao_stats
	@$(call status,chao,the held Chao or the nearest one$(comma) and its numbers)
.PHONY: engine-chao-stats

# Chao Adventure's session on a card, engine/vmu, with a small program of the test's own in the minigame's place
build/engine/tests/vmu_session: engine/tests/vmu_session.c engine/vmu/session.c engine/vmu/session.h engine/vmu/vmu_core.c \
		engine/vmu/vmu_core.h engine/engine.mk $(ENGINE_CLANG)
	$(Q)mkdir -p $(@D)
	$(Q)$(NATIVE_CC) -std=gnu17 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -Iengine/vmu -o $@ $< \
		engine/vmu/session.c engine/vmu/vmu_core.c
engine-test: engine-vmu-session
engine-vmu-session: build/engine/tests/vmu_session
	$(Q)build/engine/tests/vmu_session
	@$(call status,vmu,a Chao on the card$(comma) played and kept)
.PHONY: engine-vmu-session

# the VMU by itself, engine/vmu/page.c: each skin that ships, wrong and broken skin files, and the folder they are taken from
VMU_PAGE_C := engine/vmu/page.c engine/vmu/skin.c engine/vmu/skin_list.c engine/sa1/hud_page.c engine/sa1/hud.c engine/sa1/words.c
build/engine/tests/vmu_page: engine/tests/vmu_page.c $(VMU_PAGE_C) $(wildcard engine/vmu/*.h) engine/sa1/hud_page.h \
		engine/sa1/hud_font.h engine/sa1/vmu.h engine/sa1/words_table.h engine/engine.mk $(ENGINE_CLANG)
	$(Q)mkdir -p $(@D)
	$(Q)$(NATIVE_CC) -std=gnu17 -O1 -g -Wall -Wextra -Werror -Wno-missing-field-initializers -fsanitize=address,undefined \
		-fno-sanitize-recover=all -Iengine/vmu -Iengine/sa1 -Iengine/include -Iengine/native -o $@ $< $(VMU_PAGE_C) -lm
engine-test: engine-vmu-page
engine-vmu-page: build/engine/tests/vmu_page $(wildcard engine/vmu/skins/*.skin)
	$(Q)build/engine/tests/vmu_page engine/vmu/skins build/engine/tests/vmu_page.d
	@$(call status,vmu,the VMU by itself in each skin$(comma) and wrong skin files told)
.PHONY: engine-vmu-page

# the panels over the game, engine/sa1/hud_page.c, with each language's words
build/engine/tests/hud_page: engine/tests/hud_page.c engine/sa1/hud_page.c engine/sa1/hud_page.h engine/sa1/hud_font.h \
		engine/sa1/words.c engine/sa1/words.h engine/sa1/words_table.h engine/sa1/chao_stats.h engine/engine.mk $(ENGINE_CLANG)
	$(Q)mkdir -p $(@D)
	$(Q)$(NATIVE_CC) -std=gnu17 -g -Wall -Wextra -Werror -Iengine/sa1 -Iengine/include -Iengine/native -o $@ $< \
		engine/sa1/hud_page.c engine/sa1/words.c
engine-test: engine-hud-page
engine-hud-page: build/engine/tests/hud_page
	$(Q)build/engine/tests/hud_page
	@$(call status,hud,the panels over the game$(comma) in each language)
.PHONY: engine-hud-page

# the list of E-102's targets, src/object/target.c, on a host, as above.
# tests/test_targets.py compiles it by the same flags for make test
build/engine/tests/targets: engine/tests/targets.c src/object/target.c $(NATIVE_PRELUDE) engine/engine.mk $(ENGINE_CLANG)
	$(Q)mkdir -p $(@D)
	$(Q)$(NATIVE_CC) -std=gnu17 -g -Wall -Wextra -Werror -DNONMATCHING $(REGION_CPP) -ffunction-sections -fdata-sections \
		-include engine/native/prelude.h -I$(ENGINE_INCLUDE) -Isrc -Imodules -I. -idirafter sdk/include \
		-MD -MP -MF $@.d -o $@ $< -Wl,--gc-sections -Wl,--unresolved-symbols=ignore-all
-include build/engine/tests/targets.d
engine-test: engine-targets
engine-targets: build/engine/tests/targets
	$(Q)build/engine/tests/targets
	@$(call status,targets,an act counts every target it places)
.PHONY: engine-targets

# A download of the engine's keeps a receipt beside it, DIR/fetched.txt, as
# SH4ZAM's files keep dc.mk's: its pin, written once every file of the
# download is in place. $(call pinned,DIR,AT) is the pin as make reads it
# now: AT, the address the files come from, then the lines tools/SHA256SUMS
# gives the files under DIR. $(call unfetched,DIR,PIN) is FORCE where DIR's
# receipt holds another text than PIN, or DIR has none. The rule that
# fetches a file of DIR's takes it as a prerequisite, so a changed address
# or sum fetches every file again and holds each to its line, and a file
# another pin left never passes for this one's. Each fetch removes the
# receipt first, so a run of fetches cut short leaves none.
# $(call receipt,DIR,PIN) is the command that writes it. It removes the
# receipt, holds each file tools/SHA256SUMS lists under DIR to its line, and
# writes the receipt where each matches, or where it lists none. Under
# --strict, sha256sum -c fails a line it can't read, which it would pass over
# otherwise. So a receipt older than a file of its download, as a file
# changed in place or a cache put back leaves it, is written again only over
# the pin's own bytes. Over any other there is none, and the next run fetches
# the download again. What a download builds depends on the receipt
pinned    = $(strip $2 $(shell awk '$$2 ~ "^$1/"' tools/SHA256SUMS))
unfetched = $(if $(subst $(strip $(file <$1/fetched.txt)),,$2)$(subst $2,,$(strip $(file <$1/fetched.txt))),FORCE)
receipt   = rm -f $1/fetched.txt && sums=$$(awk '$$2 ~ "^$1/"' tools/SHA256SUMS) && \
	{ [ -z "$$sums" ] || echo "$$sums" | sha256sum -c --strict --quiet -; } && \
	printf '%s\n' $(call quoted,$2) > $1/fetched.txt

include engine/mk/owner.mk engine/mk/drawers.mk engine/mk/replay.mk engine/mk/native.mk
