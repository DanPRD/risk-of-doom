#pragma once

#include <SDL3/SDL_stdinc.h>
struct Vector3;
struct Camera;
struct Player;

void update_game();

void render_game();

void calc_fps();

void do_ticks();

void render_pixels(struct Vector3 pos);

void render_ontick();

void render_sky(float lerp_yaw);

Uint32 shade_colour(Uint32 base, float intensity);

void generate_textures();

void generate_sky();

void render_sky(float lerp_yaw);

void cast_ray(struct Vector3 lerp_pos, float lerp_yaw);
