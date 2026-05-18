#pragma once

struct Vector3;
struct Camera;
struct Player;

void update_game();

void render_game();

void calc_fps();

void do_ticks();

void render_pixels(struct Vector3 pos);

void render_ontick();
