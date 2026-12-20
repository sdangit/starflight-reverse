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
EMULATOR := emul/call.o emul/findword.o emul/callstack.o disasOV/global.o emul/graphics.o emul/fract.o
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

$(SF1_SDL): build/sdl/sf1/emul/emul.o
dist/tools/sf1/extractvessels1: build/sdl/sf1/extract/extractvessels.o build/sf1/patch/patch.o
$(SF1_SDL) dist/tools/sf1/extractvessels1: build/sdl/sf1/emul/speaker.o $(addprefix build/sdl/sf1/,$(EMULATOR)) build/common/cpu/cpu.o
$(SF1_SDL) dist/tools/sf1/extractvessels1: LDLIBS += $(SDL_LIBS)

$(SF2_SDL): build/sdl/sf2/emul/sf2.o build/sdl/sf2/emul/graphics.o build/sdl/sf2/emul/speaker.o
$(SF2_SDL): LDLIBS += $(SDL_LIBS) $(shell pkg-config --libs unicorn)

$(BINARIES):
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LDFLAGS) $^ -o $@ $(LDLIBS)

build/sf1/%.o: CPPFLAGS += -DSTARFLT1
build/sf2/%.o: CPPFLAGS += -DSTARFLT2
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

-include $(wildcard build/*/*/*.d build/sdl/*/*/*.d)

clean:
	$(RM) $(BINARIES) build/guest-word build/test-graphics build/test-audio build/test-audio.raw build/*/*/*.o build/*/*/*.d build/sdl/*/*/*.o build/sdl/*/*/*.d

.PHONY: test-graphics
test-graphics: build/test-graphics
	SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ./build/test-graphics

build/test-graphics: tests/graphics.c build/sdl/sf1/emul/graphics.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SDL_CFLAGS) $(LDFLAGS) $^ -o $@ $(SDL_LIBS)

.PHONY: test-audio
test-audio: build/test-audio
	SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=build/test-audio.raw ./build/test-audio

build/test-audio: tests/audio.c build/sdl/sf1/emul/speaker.o
	$(CC) $(CPPFLAGS) $(CFLAGS) -DSDL $(SDL_CFLAGS) $(LDFLAGS) $^ -o $@ $(SDL_LIBS)

.PHONY: test-sf2
test-sf2: $(SF2_SDL)
	SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy ./$(SF2_SDL) --smoke

.PHONY: test-resume
build/guest-word: tests/guest_word.c | check-unicorn
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(shell pkg-config --cflags unicorn) $< -o $@ $(LDFLAGS) $(shell pkg-config --libs unicorn)

test-resume: disasOV1 disasOV2 build/guest-word
	python3 -B tests/resume_paths.py

.PHONY: test-static test-sources
test-static: disasOV1 disasOV2
	@mkdir -p build/audit
	@set -e; for game in 1 2; do \
		python3 -B tests/write_inventory.py $$game > build/audit/regions$$game.csv; \
		diff -u docs/starflight$$game-regions.csv build/audit/regions$$game.csv; \
		python3 -B tests/write_paths.py $$game > build/audit/paths$$game.csv; \
		diff -u docs/starflight$$game-write-paths.csv build/audit/paths$$game.csv; \
	done
	python3 -B tests/state_lifetime.py > build/audit/lifetime.csv
	diff -u docs/state-lifetime.csv build/audit/lifetime.csv
	python3 -B tests/resume_paths.py --static-only

test-sources:
	@mkdir -p build/audit
	python3 -B tests/start_state.py > build/audit/start.csv
	diff -u docs/start-state.csv build/audit/start.csv
