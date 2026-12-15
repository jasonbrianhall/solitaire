# SDL3 front end of the card games, for Linux (and other systems with SDL3).
# The MS-DOS build is in ../msdos.
#
#   make            klondike, freecell, spider, pyramid in ../build/sdl
#   make clean
#
# Needs SDL3 (pkg-config sdl3), or SDL3_PREFIX=/path/to/sdl3.

CXX      ?= g++
BUILD    := ../build/sdl
ifdef SDL3_PREFIX
SDL_CFLAGS := -I$(SDL3_PREFIX)/include
SDL_LIBS   := $(SDL3_PREFIX)/lib/libSDL3.a -lm -lpthread -ldl
else
SDL_CFLAGS := $(shell pkg-config --cflags sdl3)
SDL_LIBS   := $(shell pkg-config --libs sdl3)
endif
CXXFLAGS ?= -O2
CXXFLAGS += -std=c++17 -Wall -Wextra $(SDL_CFLAGS)

COMMON := app gfx cards ui video sound zipfile stb_impl
GAMES  := klondike freecell spider pyramid

COMMON_OBJS := $(addprefix $(BUILD)/,$(addsuffix .o,$(COMMON)))

all: $(addprefix $(BUILD)/,$(GAMES))

$(BUILD)/%.o: %.cpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/stb_impl.o: CXXFLAGS += -w

$(BUILD)/%: $(BUILD)/%.o $(COMMON_OBJS)
	$(CXX) $^ -o $@ $(SDL_LIBS)

-include $(wildcard $(BUILD)/*.d)

clean:
	rm -rf $(BUILD)

.PHONY: all clean
.SECONDARY:
