#pragma once

#include <stdint.h>
void mouse_to_world(float *mx, float *my);

void snap_world_pos(float *mx, float *my);

void add_point_to_world(float mx, float my);

void draw_circle(float cx, float cy);

void draw_grid();
