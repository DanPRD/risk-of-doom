#pragma once

#include <SDL3/SDL_stdinc.h>
#include <stdbool.h>
#include <stdint.h>
#include "entities.h"

typedef struct Colour {
    Uint8 r, g, b;
} Colour;

typedef struct Point {
    float x, y;
    bool show_dbg_window;
} Point;

// Editor-Wall
typedef struct EWall {
    Point *v1;
    Point *v2;
    bool show_dbg_window;
} EWall;


void mouse_to_world(float *mx, float *my);

void snap_world_pos(float *mx, float *my);

void world_to_screen(Point *p);

void add_point_to_world(float mx, float my);

bool find_point_under_mouse(float mx, float my, Point** dest);

bool find_nearest_point_in_range(float mx, float my, Point** dest);

Point* get_point_under_mouse(float mx, float my);

void draw_circle(float cx, float cy, Colour col);

void draw_line(Point w0, Point w1);

void draw_grid();
