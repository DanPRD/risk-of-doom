#pragma once

#include <SDL3/SDL_stdinc.h>
#include <stdbool.h>
#include <stdint.h>

#include "ll.h"

#define TEXTURE_NAME_SIZE 256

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
    bool show_dbg_window, is_portal;
    char texture_name[TEXTURE_NAME_SIZE];
} EWall;

typedef struct ESector {
    size_t idx, num_walls;
    float floor, ceil;
    LinkedList walls;
    bool is_inner;
    int child_sector;
    char texture_name[TEXTURE_NAME_SIZE];
} ESector;


void mouse_to_world(float *mx, float *my);

void snap_world_pos(float *wx, float *wy);

void world_to_screen(Point *p);

Point *add_point_to_world(float wx, float wy);

void add_wall_to_world(Point *new_wall_end);

void remove_point(Point* p);

void remove_wall(EWall* w);

bool find_nearest_point_in_range(float mx, float my, Point** dest);

bool player_under_mouse(float mx, float my);

bool get_point_under_mouse(float mx, float my, Point** dest);

bool get_wall_under_mouse(float mx, float my, EWall** dest);

void draw_circle(float cx, float cy, Colour col);

void draw_line(Point w0, Point w1, Colour col);

void draw_grid();

void create_sector();

void remove_sector(LLNode * node);

bool load_map();

bool save_map();

void reset_map();

void load_textures(const char *texture_directory);
