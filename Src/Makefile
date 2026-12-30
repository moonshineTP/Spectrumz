# PC build of the Dam Dam firmware core with the SDL2 port (MSYS2 mingw64 GCC).
#   mingw32-make         build/pc/damdam.exe, with SDL2.dll next to it
#   mingw32-make test    core and Link unit tests
#   mingw32-make clean
# core/ is portable C; port/pc/ is the only part that knows about SDL.
# The path holds "kỳ", which mingw32-make cannot read: run it as
#   mingw32-make -C C:/Users/admin/Desktop/SLIDEK~3/embedded/dam-dam/Src

CC         := gcc
BUILD      := build/pc
CFLAGS     := -std=c11 -O2 -g -Wall -Wextra -Icore
SDL_CFLAGS := $(shell pkg-config --cflags sdl2)
SDL_LIBS   := $(filter-out -mwindows,$(shell pkg-config --libs sdl2))
SDL_DLL    := $(shell pkg-config --variable=prefix sdl2)/bin/SDL2.dll
SHOW_SRC   := core/beat.c core/player.c core/show.c core/scene.c
SHOW_HDR   := core/beat.h core/player.h core/show.h core/scene.h art/damdam.h
INPUT_SRC  := core/input.c
INPUT_HDR  := core/input.h
LINK_SRC   := core/link.c
LINK_HDR   := core/link.h
BOARD_SRC  := core/board.c $(LINK_SRC) core/beat.c
BOARD_HDR  := core/board.h $(LINK_HDR) core/beat.h
STAGE_SRC  := port/metronome/stage_live.c port/metronome/scene_machine.c
STAGE_HDR  := port/metronome/stage.h port/metronome/scene_machine.h port/board/Core/Inc/board_port.h

.PHONY: all test clean

all: $(BUILD)/damdam.exe $(BUILD)/SDL2.dll

$(BUILD)/damdam.exe: port/pc/main.c $(SHOW_SRC) $(SHOW_HDR) | $(BUILD)
	$(CC) $(CFLAGS) $(SDL_CFLAGS) port/pc/main.c $(SHOW_SRC) -o $@ $(SDL_LIBS) -lm

$(BUILD)/SDL2.dll: | $(BUILD)
	cp "$(SDL_DLL)" $@

$(BUILD)/test_core.exe: tests/test_core.c $(SHOW_SRC) $(SHOW_HDR) | $(BUILD)
	$(CC) $(CFLAGS) tests/test_core.c $(SHOW_SRC) -o $@ -lm

$(BUILD)/test_scene.exe: tests/test_scene.c $(SHOW_SRC) $(SHOW_HDR) | $(BUILD)
	$(CC) $(CFLAGS) tests/test_scene.c $(SHOW_SRC) -o $@

$(BUILD)/test_input.exe: tests/test_input.c $(INPUT_SRC) $(INPUT_HDR) $(SHOW_SRC) $(SHOW_HDR) | $(BUILD)
	$(CC) $(CFLAGS) tests/test_input.c $(INPUT_SRC) $(SHOW_SRC) -o $@ -lm

$(BUILD)/test_link.exe: tests/test_link.c $(LINK_SRC) $(LINK_HDR) | $(BUILD)
	$(CC) $(CFLAGS) tests/test_link.c $(LINK_SRC) -o $@

$(BUILD)/test_board.exe: tests/test_board.c $(BOARD_SRC) $(BOARD_HDR) | $(BUILD)
	$(CC) $(CFLAGS) tests/test_board.c $(BOARD_SRC) -o $@

$(BUILD)/test_stage.exe: tests/test_stage.c $(STAGE_SRC) $(STAGE_HDR) $(BOARD_SRC) $(BOARD_HDR) $(SHOW_SRC) $(SHOW_HDR) | $(BUILD)
	$(CC) $(CFLAGS) -Iport/metronome -Iport/board/Core/Inc tests/test_stage.c $(STAGE_SRC) core/board.c $(LINK_SRC) $(SHOW_SRC) -o $@ -lm

test: $(BUILD)/test_core.exe $(BUILD)/test_scene.exe $(BUILD)/test_input.exe $(BUILD)/test_link.exe $(BUILD)/test_board.exe $(BUILD)/test_stage.exe
	./$(BUILD)/test_core.exe
	./$(BUILD)/test_scene.exe
	./$(BUILD)/test_input.exe
	./$(BUILD)/test_link.exe
	./$(BUILD)/test_board.exe
	./$(BUILD)/test_stage.exe

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD)
