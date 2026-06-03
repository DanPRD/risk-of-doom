#pragma once

#include <SDL3/SDL_stdinc.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct Colour {
    Uint8 r, g, b;
} Colour;

// ids are just used to show persistent imgui frames, not for finding them in data structures or for passing as identifiers for point objects
typedef struct Point {
    float x, y;
    int id;
    bool show_dbg_window;
} Point;

// Editor-Wall
typedef struct EWall {
    Point *v1;
    Point *v2;
    int id;
    float floor, ceil;
    bool show_dbg_window, is_portal;
} EWall;


void mouse_to_world(float *mx, float *my);

void snap_world_pos(float *mx, float *my);

void world_to_screen(Point *p);

void add_point_to_world(float mx, float my);

bool find_point_under_mouse(float mx, float my, Point** dest);

bool find_nearest_point_in_range(float mx, float my, Point** dest);

Point* get_point_under_mouse(float mx, float my);

EWall* get_wall_under_mouse(float mx, float my);

void draw_circle(float cx, float cy, Colour col);

void draw_line(Point w0, Point w1, Colour col);

void draw_grid();
