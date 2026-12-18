# Neon Arena: Snake vs. AI  -  build file (v10.0)
#   make          build the game   (make clean first after changing a header on old builds)
#   make run      build and run
#   make test     headless rule + infinite world tests (uses real raylib.h if present, else stub)
#   make web      HTML5 build for itch.io (needs Emscripten + raylib built for web; see README)
CC        ?= gcc
RAYLIB_DIR ?= libs/raylib-5.5_win64_mingw-w64
SRCS      := src/main.c src/map.c src/world.c src/snake.c src/booster.c src/growth.c src/icons.c src/ai_snake.c src/render.c
OBJS      := $(SRCS:.c=.o)
CFLAGS    := -std=c11 -Wall -Wextra -O2 -g -MMD -MP -Iinclude

ifeq ($(OS),Windows_NT)
  TARGET   := neon_snake.exe
  CFLAGS   += -I$(RAYLIB_DIR)/include
  LDFLAGS  := -L$(RAYLIB_DIR)/lib -lraylib -lopengl32 -lgdi32 -lwinmm -lm
  RUN      := .\$(TARGET)
  CLEAN    := del /Q /F src\*.o src\*.d $(TARGET) 2>nul
else
  TARGET   := neon_snake
  RUN      := ./$(TARGET)
  CLEAN    := rm -f src/*.o src/*.d $(TARGET)
  ifeq ($(shell uname -s),Darwin)
    LDFLAGS := -lraylib -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo -lm
  else
    LDFLAGS := -lraylib -lGL -lm -lpthread -ldl -lrt -lX11
  endif
endif

.PHONY: all run clean test test-world test-integration web
all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $(TARGET) $(LDFLAGS)

src/%.o: src/%.c
	$(CC) $(CFLAGS) -c $< -o $@

run: $(TARGET)
	$(RUN)

clean:
	-$(CLEAN)

# Headless tests: run the real game logic with a fake keyboard (no window needed).
#   rules_test - classic/endless rules, special foods, halved obstacles, Extra Life, respawn
#   world_test - v8.0 Infinite World signed coordinates, 16x16 chunks, generation, recycling, boundary crossing
TEST_SRCS := src/map.c src/world.c src/snake.c src/booster.c src/growth.c src/icons.c src/ai_snake.c
TEST_FLAGS := -std=c11 -O2 -Wall -Wextra -Iinclude -I$(RAYLIB_DIR)/include

test: test-world test-integration
	$(CC) $(TEST_FLAGS) -o tests/rules_test tests/rules_test.c $(TEST_SRCS) -lm
	./tests/rules_test

test-world:
	$(CC) $(TEST_FLAGS) -o tests/world_test tests/world_test.c $(TEST_SRCS) -lm
	./tests/world_test

test-integration:
	$(CC) $(TEST_FLAGS) -o tests/integration_test tests/integration_test.c $(TEST_SRCS) -lm
	./tests/integration_test

# HTML5 build (untested template; follow the raylib wiki "Working for Web (HTML5)").
# EMSDK and a libraylib.a built with PLATFORM=PLATFORM_WEB are required.
web:
	mkdir -p web
	emcc $(SRCS) -o web/index.html -Os -Wall -Iinclude -I$(RAYLIB_DIR)/include \
	    -L$(RAYLIB_DIR)/lib -lraylib -DPLATFORM_WEB -s USE_GLFW=3 -s ASYNCIFY \
	    -s TOTAL_MEMORY=67108864 --preload-file assets
