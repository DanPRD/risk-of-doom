#pragma once

#include <SDL3/SDL_stdinc.h>
struct Vec3;
struct Camera;
struct Player;

void update_game();

void update_sector();

void render_game();

void calc_fps();

void do_ticks();

void render_sky(float lerp_yaw);

Uint32 shade_colour(Uint32 base, float intensity);

void generate_sky();
