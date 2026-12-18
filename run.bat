@echo off
gcc -std=c11 -Wall -Wextra -g -Iinclude -I"libs\raylib-5.5_win64_mingw-w64\include" src\main.c src\map.c src\world.c src\snake.c src\booster.c src\growth.c src\icons.c src\ai_snake.c src\render.c -o neon_snake.exe -L"libs\raylib-5.5_win64_mingw-w64\lib" -lraylib -lopengl32 -lgdi32 -lwinmm -lm
if %errorlevel% equ 0 neon_snake.exe
