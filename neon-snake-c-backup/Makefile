CC          := gcc
RAYLIB_DIR  := libs/raylib-5.5_win64_mingw-w64
CFLAGS      := -std=c11 -Wall -Wextra -g -Iinclude -I$(RAYLIB_DIR)/include
LDFLAGS     := -L$(RAYLIB_DIR)/lib -lraylib -lopengl32 -lgdi32 -lwinmm -lm

TARGET      := neon_snake.exe
SRCS        := src/main.c src/map.c src/snake.c src/booster.c src/ai_snake.c src/render.c
OBJS        := $(SRCS:.c=.o)

.PHONY: all clean run

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $(TARGET) $(LDFLAGS)

src/%.o: src/%.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	del /Q /F src\*.o $(TARGET) 2>nul || true

run: $(TARGET)
	.\$(TARGET)
