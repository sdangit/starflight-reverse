CC ?= cc
CFLAGS ?= -O2 -Werror-implicit-function-declaration
SDL_CFLAGS = $(shell pkg-config --cflags sdl2 2>/dev/null || sdl2-config --cflags)
SDL_LIBS = $(shell pkg-config --libs sdl2 2>/dev/null || sdl2-config --libs)

SF1_TOOLS := disasOV1 emulate extractplanets1 extractplanetsdata1 extractdata1 \
             extractinstance1 extractvessels1 emulatecomm1
SF2_TOOLS := disasOV2 extractinstance2
SF1_SDL := dist/sdl/sf1/emulatesdl
SF2_SDL := dist/sdl/sf2/emulatesdl
PROGRAMS := $(SF1_TOOLS) $(SF2_TOOLS) emulatesdl emulatesdl1 emulatesdl2
BINARIES := $(addprefix dist/tools/sf1/,$(SF1_TOOLS)) $(addprefix dist/tools/sf2/,$(SF2_TOOLS)) $(SF1_SDL) $(SF2_SDL)

.PHONY: all clean sdl $(PROGRAMS)
all: $(PROGRAMS)
sdl: $(SF1_SDL) $(SF2_SDL)
$(SF1_TOOLS): %: dist/tools/sf1/%
$(SF2_TOOLS): %: dist/tools/sf2/%
emulatesdl emulatesdl1: $(SF1_SDL)
emulatesdl2: $(SF2_SDL)

# Keep objects with different game definitions or graphics backends separate.
DISASM := disasOV/disasOV.o disasOV/global.o disasOV/dictionary.o disasOV/extract.o \
          disasOV/parser.o disasOV/stack.o disasOV/postfix2infix.o disasOV/transpile2C.o \
          disasOV/graph.o extract/huffman.o
INSTANCE := extract/instance.o disasOV/extract.o disasOV/global.o extract/huffman.o
EMULATOR := emul/call.o emul/sf1_geometry.o emul/findword.o emul/callstack.o disasOV/global.o emul/graphics.o emul/fract.o
COMMON := build/common/disasmX86/debugger.o build/common/cpu/cpu.o build/sf2/disasOV/utils.o

dist/tools/sf1/disasOV1: $(addprefix build/sf1/,$(DISASM)) $(COMMON)
dist/tools/sf2/disasOV2: $(addprefix build/sf2/,$(DISASM)) $(COMMON)
dist/tools/sf1/extractinstance1: $(addprefix build/sf1/,$(INSTANCE))
dist/tools/sf2/extractinstance2: $(addprefix build/sf2/,$(INSTANCE))
dist/tools/sf1/extractdata1: build/sf1/extract/extractdata.o

dist/tools/sf1/emulate: build/sf1/emul/emul.o
dist/tools/sf1/extractplanets1: build/sf1/extract/extractplanets.o
dist/tools/sf1/extractplanetsdata1: build/sf1/extract/extractplanetsdata.o
dist/tools/sf1/emulatecomm1: build/sf1/extract/emulatecomm.o
dist/tools/sf1/emulate dist/tools/sf1/extractplanets1 dist/tools/sf1/extractplanetsdata1 dist/tools/sf1/emulatecomm1: \
    $(addprefix build/sf1/,$(EMULATOR)) build/common/cpu/cpu.o build/sf1/patch/patch.o

$(SF1_SDL) $(SF2_SDL) build/test-endgame: build/sdl/shared/emul/session.o
RECORDERS := build/test-record1 build/test-record2
$(SF1_SDL) $(SF2_SDL) $(RECORDERS): build/sdl/shared/emul/saves.o
$(SF1_SDL) $(SF2_SDL) $(RECORDERS): LDLIBS += -lsqlite3
ifneq ($(shell uname -s),Darwin)
SAVE_LIBS = -lcrypto
$(SF1_SDL) $(SF2_SDL) $(RECORDERS): LDLIBS += $(SAVE_LIBS)
endif

$(SF1_SDL) build/test-record1: build/sdl/sf1/emul/emul.o build/sf1/emul/sf1_step.o
dist/tools/sf1/extractvessels1: build/sdl/sf1/extract/extractvessels.o build/sf1/patch/patch.o
$(SF1_SDL) build/test-record1 dist/tools/sf1/extractvessels1: build/sdl/sf1/emul/replay.o build/sdl/sf1/emul/speaker.o build/common/emul/guest_audio.o $(addprefix build/sdl/sf1/,$(EMULATOR)) build/common/cpu/cpu.o
$(SF1_SDL) build/test-record1 dist/tools/sf1/extractvessels1: LDLIBS += $(SDL_LIBS)

$(SF2_SDL) build/test-record2: build/sf2/emul/sf2_step.o build/sf2/disasOV/global.o build/sdl/sf2/emul/replay.o build/sdl/sf2/emul/sf2.o build/sdl/sf2/emul/graphics.o build/sdl/sf2/emul/speaker.o build/common/emul/guest_audio.o
$(SF2_SDL) build/test-record2: LDLIBS += $(SDL_LIBS) $(shell pkg-config --libs unicorn)

build/record-session.o: src/emul/session.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -MMD -MP -DSDL -DGraphicsPollInput=ScriptPollInput -c $< -o $@

build/record-input.o: tests/record.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -MMD -MP -DSDL -c $< -o $@

$(RECORDERS): build/record-session.o build/record-input.o
$(BINARIES) $(RECORDERS):
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) $^ -o $@ $(LDLIBS)

build/sf1/%.o: CPPFLAGS += -DSTARFLT1
build/sf2/%.o: CPPFLAGS += -DSTARFLT2
build/sdl/shared/emul/session.o: CPPFLAGS += -DSDL
build/sdl/shared/%.o: CPPFLAGS += $(SDL_CFLAGS)
build/sdl/shared/%.o: src/%.c
	$(compile)

build/sdl/sf1/%.o: CPPFLAGS += -DSTARFLT1 -DSDL $(SDL_CFLAGS)

build/sdl/sf2/%.o: CPPFLAGS += -DSTARFLT2 -DSDL $(SDL_CFLAGS)
build/sdl/sf2/emul/sf2.o: CPPFLAGS += $(shell pkg-config --cflags unicorn)
build/sdl/sf2/emul/sf2.o: | check-unicorn

.PHONY: check-unicorn
check-unicorn:
	@pkg-config --exists unicorn || { echo "SF2 SDL requires pkg-config and Unicorn (brew install pkgconf unicorn)" >&2; exit 1; }

define compile
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@
endef

build/common/%.o: src/%.c
	$(compile)
build/sf1/%.o: src/%.c
	$(compile)
build/sf2/%.o: src/%.c
	$(compile)
build/sdl/sf1/%.o: src/%.c
	$(compile)

build/sdl/sf2/%.o: src/%.c
	$(compile)

-include build/record-session.d build/record-input.d
-include $(wildcard build/*/*/*.d build/sdl/*/*/*.d)

clean:
	$(RM) $(BINARIES) $(RECORDERS) build/record-session.o build/record-session.d build/record-input.o build/record-input.d build/test-endgame build/endgame-step.o build/test-clock build/test-sf1-words build/guest-word build/test-graphics build/test-graphics-sf2 build/test-save-fault build/test-step build/test-step-sf2 build/test-guest-audio build/test-audio build/test-audio.raw build/*/*/*.o build/*/*/*.d build/sdl/*/*/*.o build/sdl/*/*/*.d

.PHONY: test-graphics
test-graphics: build/test-graphics build/test-graphics-sf2 build/test-sf1-words
	./build/test-sf1-words
	SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ./build/test-graphics
	SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ./build/test-graphics-sf2

build/test-graphics-sf2: tests/graphics.c build/sdl/sf2/emul/replay.o build/sdl/sf2/emul/graphics.o
	$(CC) $(CPPFLAGS) -DSDL -DSTARFLT2 $(CFLAGS) $(SDL_CFLAGS) $(LDFLAGS) $^ -o $@ $(SDL_LIBS)

build/test-graphics: tests/graphics.c build/sdl/sf1/emul/replay.o build/sdl/sf1/emul/graphics.o
	$(CC) $(CPPFLAGS) -DSDL $(CFLAGS) $(SDL_CFLAGS) $(LDFLAGS) $^ -o $@ $(SDL_LIBS)

.PHONY: test-audio test-guest-audio
test-guest-audio: build/test-guest-audio
	./build/test-guest-audio

build/test-guest-audio: tests/guest_audio.c build/common/emul/guest_audio.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ -o $@

test-audio: test-guest-audio build/test-audio
	@set -e; for frames in 256 512 1024; do \
		SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=build/test-audio.raw ./build/test-audio $$frames; \
	done

build/test-audio: tests/audio.c build/sdl/sf1/emul/replay.o build/sdl/sf1/emul/speaker.o build/common/emul/guest_audio.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -DSDL $(SDL_CFLAGS) $(LDFLAGS) $^ -o $@ $(SDL_LIBS)

.PHONY: test-sf2
test-sf2: $(SF2_SDL)
	SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy ./$(SF2_SDL) --smoke

.PHONY: test-resume
GUEST_OBJECTS := $(addprefix build/sf1/,$(EMULATOR)) build/common/cpu/cpu.o
build/test-sf1-words: tests/sf1_words.c $(GUEST_OBJECTS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ -o $@

build/guest-word: $(GUEST_OBJECTS)
build/guest-word: tests/guest_word.c src/emul/guest_time.h src/emul/sf1_stack.h | check-unicorn
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(shell pkg-config --cflags unicorn) tests/guest_word.c $(GUEST_OBJECTS) -o $@ $(LDFLAGS) $(shell pkg-config --libs unicorn)

test-resume: disasOV1 disasOV2 build/guest-word
	python3 -B tests/resume_paths.py

.PHONY: test-static test-sources test-opcodes audit-opcodes
audit-opcodes: disasOV1
	@mkdir -p build/audit
	$(CC) $(CPPFLAGS) -DSTARFLT1 -DSDL $(SDL_CFLAGS) -E -P src/emul/call.c -o build/audit/sf1-call.i
	python3 -B tests/opcodes.py build/audit/sf1-call.i > build/audit/sf1-opcodes.csv

test-opcodes: audit-opcodes
	diff -u docs/runtime/sf1-opcodes.csv build/audit/sf1-opcodes.csv
	diff -u docs/runtime/sf1-gaps.csv build/audit/sf1-gaps.csv

test-static: disasOV1 disasOV2 test-opcodes test-world
	@mkdir -p build/audit
	@set -e; for game in 1 2; do \
		python3 -B tests/write_inventory.py $$game > build/audit/regions$$game.csv; \
		diff -u docs/saves/starflight$$game-regions.csv build/audit/regions$$game.csv; \
		python3 -B tests/write_paths.py $$game > build/audit/paths$$game.csv; \
		diff -u docs/saves/starflight$$game-write-paths.csv build/audit/paths$$game.csv; \
	done
	python3 -B tests/state_lifetime.py > build/audit/lifetime.csv
	diff -u docs/saves/state-lifetime.csv build/audit/lifetime.csv
	python3 -B tests/resume_paths.py --static-only

test-sources:
	@mkdir -p build/audit
	python3 -B tests/start_state.py > build/audit/start.csv
	diff -u docs/media/start-state.csv build/audit/start.csv

.PHONY: test-replay test-replay-sf1 test-replay-sf2
test-replay: test-replay-sf1 test-replay-sf2
test-replay-sf1: $(SF1_SDL) disasOV1
	python3 -B tests/replay.py 1
	python3 -B tests/replay.py 1 --hold
	python3 -B tests/replay.py 1 --burst
	python3 -B tests/replay.py 1 --config
	python3 -B tests/replay.py 1 --personnel
	python3 -B tests/replay.py 1 --options
	python3 -B tests/replay.py 1 --dock
	python3 -B tests/replay.py 1 --launch
	python3 -B tests/replay.py 1 --orbit
	python3 -B tests/replay.py 1 --edge
	python3 -B tests/overlay_writes.py > build/replay/sf1-overlay-writes.csv
	diff -u docs/runtime/sf1-overlay-writes.csv build/replay/sf1-overlay-writes.csv
test-replay-sf2: $(SF2_SDL)
	python3 -B tests/replay.py 2
	python3 -B tests/replay.py 2 --hold
	python3 -B tests/replay.py 2 --burst
	python3 -B tests/replay.py 2 --launch

.PHONY: test-clock test-dos-timing
test-clock: build/test-clock
	./build/test-clock

build/test-clock: tests/guest_time.c src/emul/guest_time.h
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< -o $@ $(LDFLAGS)

test-dos-timing:
	python3 -B tests/dos_timing.py

.PHONY: recover-sources test-recovery
build/recovery/scan: tools/recovery/scan.swift
	@mkdir -p build/recovery
	swiftc -O -module-cache-path build/recovery/module-cache $< -o $@

recover-sources: disasOV1 build/recovery/scan
	python3 -B tools/recovery/extract.py
	python3 -B tools/recovery/index.py

test-recovery: disasOV1
	python3 -B tools/recovery/verify.py

.PHONY: test-step
test-step: build/test-step build/test-step-sf2
	./build/test-step
	./build/test-step-sf2

build/test-step-sf2: tests/sf2_step.c build/sf2/emul/sf2_step.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -o $@ $(LDFLAGS)

build/test-step: tests/sf1_step.c build/sf1/emul/sf1_step.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -o $@ $(LDFLAGS)


.PHONY: test-world test-workbooks
test-world:
	python3 -B tests/world_layout.py

WORKBOOK_DIR ?= $(HOME)/Downloads/starflight
test-workbooks: test-world
	@mkdir -p build/workbooks
	PYTHONPATH=build/xls-deps python3 -B tests/workbook_audit.py "$(WORKBOOK_DIR)" > build/workbooks/summary.csv
	diff -u docs/research/workbook-summary.csv build/workbooks/summary.csv

.PHONY: test-saves test-save-faults
test-saves: sdl build/test-endgame
	python3 -B tests/saves.py

build/test-save-fault: tests/save_fault.c build/sdl/shared/emul/saves.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $^ -o $@ $(SDL_LIBS) -lsqlite3 $(SAVE_LIBS)

test-save-faults: $(SF1_SDL) build/test-save-fault
	python3 -B tests/saves.py --faults

.PHONY: test-sf2-comm test-dos-comm
test-sf2-comm: $(SF2_SDL)
	python3 -B tests/sf2_comm.py

test-dos-comm: $(SF2_SDL)
	python3 -B tests/sf2_comm.py initial hail gorzek --cycles 3000 60000
	python3 -B tests/sf2_comm.py talk --cycles 1500 3000 6000 30000 60000
	python3 -B tests/sf2_comm.py reply timeout unflushed --cycles 3000
	python3 -B tests/sf2_comm.py transfer

.PHONY: test-dos-saves test-dos-bridge test-dos-flux
test-dos-bridge: sdl
	python3 -B tests/dos_saves.py --bridge

test-dos-flux:
	python3 -B tests/dos_timing.py --flux direct --cycles 1500 3000 6000
	python3 -B tests/dos_timing.py --flux launch

test-dos-saves: sdl
	python3 -B tests/dos_saves.py
	python3 -B tests/dos_saves.py --purchase

# Substitute a test-only dispatcher in the scheduler, never in the SDL build.
build/endgame-step.o: src/emul/sf1_step.c
	@mkdir -p build
	$(CC) $(CFLAGS) -DSTARFLT1 -DStep=EndgameStep -c $< -o $@

build/test-endgame: tests/endgame.c build/endgame-step.o build/sdl/sf1/emul/emul.o build/sdl/shared/emul/saves.o build/sdl/sf1/emul/replay.o build/sdl/sf1/emul/speaker.o build/common/emul/guest_audio.o $(addprefix build/sdl/sf1/,$(EMULATOR)) build/common/cpu/cpu.o
	$(CC) $(CFLAGS) -DSTARFLT1 $^ -o $@ $(SDL_LIBS) -lsqlite3 $(SAVE_LIBS)

.PHONY: test-sessions
test-sessions: sdl $(RECORDERS)
	python3 -B tests/sessions.py

.PHONY: test-video-modes
test-video-modes: sdl test-graphics build/test-record2
	python3 -B tests/video_modes.py

.PHONY: stage-sdl
stage-sdl:
	python3 -B tools/stage_sdl.py
