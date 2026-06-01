#pragma once

#include <SDL3/SDL_stdinc.h>
#include <stdbool.h>
#include <stdint.h>
#include "entities.h"

typedef struct Colour {
    Uint8 r, g, b;
} Colour;



void mouse_to_world(float *mx, float *my);

void snap_world_pos(float *mx, float *my);

void vec2_to_screen(Vec2 *p);

void add_point_to_world(float mx, float my);

bool find_point_under_mouse(float mx, float my, Vec2* dest);

bool find_nearest_point_in_range(float mx, float my, Vec2* dest);

void draw_circle(float cx, float cy, Colour col);

void draw_grid();
