#pragma once

#include <SDL3/SDL_surface.h>
#include <stdbool.h>
#include <stddef.h>

#define SECT_MAX_QUEUE 32
#define TEXTURE_NAME_SIZE 256

typedef struct Vec3 {
    float x, y, z;
} Vec3;

typedef struct Vec2 {
    float x,y;
} Vec2;

// pitch = up/down, yaw=left/right
typedef struct Camera {
    float yaw, prev_yaw, pitch, prev_pitch, yawsin, yawcos, prev_yawsin, prev_yawcos;
} Camera;

typedef struct Player {
   Vec3 pos, prev_pos, acceleration, velocity;
   Camera camera;
   size_t current_sector;
} Player;

typedef struct Wall {
    Vec2 v1;
    Vec2 v2;
    int portal;
    char texture[TEXTURE_NAME_SIZE];
} Wall;

typedef struct Sector {
    size_t idx, num_walls;
    int inner_sector;
    float floor, ceil;
    Wall *walls;
    bool is_inner;
    char texture[TEXTURE_NAME_SIZE];
} Sector;

typedef struct SectorStackItem {
    size_t sector_idx;
    float startx, endx;
} SectorStackItem;

typedef struct SectorStack {
    SectorStackItem items[SECT_MAX_QUEUE];
    int top;
} SectorStack;

typedef struct Texture {
    int width, height;
    SDL_Surface *surface;
} Texture;
