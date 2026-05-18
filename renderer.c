#include <SDL3/SDL_init.h>
#define SDL_MAIN_USE_CALLBACKS 1
#include <math.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>
#include <SDL3/SDL_oldnames.h>
#include <stdio.h>
#include "renderer.h"


#define max(a, b) ({ __typeof__(a) _a = (a), _b = (b); _a > _b ? _a : _b; })
#define min(a, b) ({ __typeof__(a) _a = (a), _b = (b); _a < _b ? _a : _b; })

// texture size
#define T_WIDTH 960
#define T_HEIGHT 540
#define HT_HEIGHT T_HEIGHT/2

// screen size
#define S_WIDTH 1920
#define S_HEIGHT 1080

// fixed timestep for physics/world objects
#define TICK_RATE 64.0
#define DT 1.0 / TICK_RATE // delta time
#define SIZE 25

#define PLAYER_FOV M_PI / 3

#define SCREEN_DIST (T_WIDTH/3.0) / (SDL_tan(PLAYER_FOV / 2.0))

#define N_RAYS T_WIDTH
#define HN_RAYS N_RAYS / 2
#define MAX_DEPTH 20
#define DELTA_ANGLE PLAYER_FOV / N_RAYS
#define SCALE T_WIDTH / N_RAYS

SDL_Window *window = NULL;
SDL_Renderer *renderer = NULL;
SDL_Texture *texture = NULL;


Uint32 pixels[T_WIDTH * T_HEIGHT];
Uint64 fps_last = 0;
Uint32 nframes = 0;

Uint64 time_last = 0;
double time_elapsed = 0.0;

#define WORLD_SIZE 8

int world[WORLD_SIZE*WORLD_SIZE] = {
    1, 1, 1, 1, 1, 1, 1, 1,
    1, 0, 0, 0, 0, 0, 0, 1,
    1, 0, 0, 0, 3, 0, 0, 1,
    1, 0, 3, 0, 0, 0, 0, 1,
    1, 0, 0, 0, 0, 0, 3, 1,
    1, 0, 0, 0, 0, 0, 0, 1,
    1, 0, 0, 0, 3, 0, 0, 1,
    1, 1, 1, 1, 1, 1, 1, 1,
};




typedef struct Vector3 {
    float x, y, z;
} Vector3;


// pitch = up/down, yaw=left/right
typedef struct Camera {
    float yaw, pitch;
    float fov;

} Camera;


typedef struct Player {
   Vector3 pos, vel, prev_pos;
   Camera camera;
} Player;

Player player = {.pos = {.x = 5.0, .y = 2.0}, .vel = {.x = 40.0}, .camera = {.fov = PLAYER_FOV, .yaw=0.0}};




void do_ticks() {
    Uint64 time_now = SDL_GetPerformanceCounter();
    double frame_time = (double)(time_now-time_last) / SDL_GetPerformanceFrequency();

    time_last = time_now;
    time_elapsed += frame_time;

    while (time_elapsed >= DT) {
	//update_game();
	time_elapsed -= DT;
    }

}


void cast_ray() {

    float x = player.pos.x;
    float y = player.pos.y;
    float x_map = floor(player.pos.x);
    float y_map = floor(player.pos.y);
    float angle = player.camera.yaw - player.camera.fov/2.0 + 0.0001;
    for (int ray=0; ray < T_WIDTH; ray++) {
	float sin_a = SDL_sin(angle);
	float cos_a = SDL_cos(angle);

	//horizontal

	float y_hor, dy;
	if (sin_a > 0) {
	    y_hor = y_map + 1;
	    dy = 1;
	} else {
	    y_hor = y_map - 0.000001;
	    dy = -1;
	}

	float depth_hor = (y_hor - y) / sin_a;
	float x_hor = x + depth_hor * cos_a;
	float delta_depth = dy / sin_a;
	float dx = delta_depth * cos_a;

	for (int d=0; d < MAX_DEPTH; d++) {
	    int tile_x = floor(x_hor);
	    int tile_y = floor(y_hor);
	    int idx = tile_x + (tile_y*WORLD_SIZE);
	    if (tile_x < 0 || tile_x >= WORLD_SIZE ||
		tile_y < 0 || tile_y >= WORLD_SIZE) {
		break;
	    }
	    if (world[idx] != 0) {
		break;
	    } else {
		x_hor += dx;
		y_hor += dy;
		depth_hor += delta_depth;
	    }
	}


	//vertical
	float x_vert; //dx;
	if (cos_a > 0) {
	    x_vert = x_map + 1;
	    dx = 1;
	} else {
	    x_vert = x_map - 0.000001;
	    dx = -1;
	}

	float depth_vert = (x_vert - x) / cos_a;
	float y_vert = y + depth_vert * sin_a;
	delta_depth = dx / cos_a;
	dy = delta_depth * sin_a;

	for (int d=0; d < MAX_DEPTH; d++) {
	    float tile_x = floor(x_vert);
	    float tile_y = floor(y_vert);
	    int idx = tile_x + (tile_y*WORLD_SIZE);
	    if (tile_x < 0 || tile_x >= WORLD_SIZE ||
		tile_y < 0 || tile_y >= WORLD_SIZE) {
		break;
	    }
	    if (world[idx] != 0) {
		break;
	    } else {
		x_vert += dx;
		y_vert += dy;
		depth_vert += delta_depth;
	    }
	}

	float depth = min(depth_vert, depth_hor);

	// remove fishbowl 
	depth *= SDL_cos(player.camera.yaw - angle);

	float proj_height = SCREEN_DIST / (depth + 0.0001);



	for (int p_y=0; p_y < T_HEIGHT; p_y++) {
	    int index = ray + (p_y*T_WIDTH);
	    int top = HT_HEIGHT - proj_height / 2;
	    int bottom = top + proj_height;
	    int colour;
	    if (p_y >= top && p_y <= bottom) {
		Uint32 intensity = (0xFF / (1 + SDL_powf(depth, 5.0) * 0.00002));
		colour = intensity * 0x01010100 | 0xFF;
	    } else {
		colour = 0x220000FF;
	    }
	    pixels[index] = colour;
	}
	printf("\n\nH: %f\nX:%f\nY:%f", proj_height, player.pos.x, player.pos.y);


	angle += DELTA_ANGLE;

    }

}

void update_game() {
    player.prev_pos = player.pos;
    player.pos.x += player.vel.x * DT;
}


void render_game() {
    float alpha = (float)(time_elapsed / DT);

    Vector3 interp_pos = {
	.x = player.prev_pos.x + (player.pos.x - player.prev_pos.x) * alpha,
	.y = player.pos.y
    };



    render_pixels(interp_pos);

}


SDL_AppResult SDL_AppInit(void **appstate, int argc, char **argv) {
    window = SDL_CreateWindow("Meow", S_WIDTH, S_HEIGHT, 0);
    renderer = SDL_CreateRenderer(window, NULL);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STREAMING, T_WIDTH, T_HEIGHT);
    fps_last = SDL_GetTicks();
    time_last = SDL_GetPerformanceCounter();


    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    return SDL_APP_CONTINUE;

}

SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *event) {

    if(event->type == SDL_EVENT_KEY_DOWN && (event->key.key == SDLK_D)) {
	printf("moving\n");
	player.camera.yaw += M_PI/60;
	return SDL_APP_CONTINUE;
    }


    if(event->type == SDL_EVENT_KEY_DOWN && (event->key.key == SDLK_A)) {
	printf("moving\n");
	player.camera.yaw -= M_PI/60;
	return SDL_APP_CONTINUE;
    }

    if(event->type == SDL_EVENT_KEY_DOWN && (event->key.key == SDLK_S)) {
	printf("moving\n");
	player.pos.y = max(player.pos.y-0.2, 0);
	return SDL_APP_CONTINUE;
    }

    if(event->type == SDL_EVENT_KEY_DOWN && (event->key.key == SDLK_W)) {
	printf("moving\n");
	player.pos.y = min(player.pos.y+0.2, WORLD_SIZE);
	return SDL_APP_CONTINUE;
    }

    if (event->type == SDL_EVENT_KEY_DOWN ||
        event->type == SDL_EVENT_QUIT) {
        return SDL_APP_SUCCESS;
    }
    return SDL_APP_CONTINUE;
}

int swap_rb(uint32_t color) {
    int r = (color >> 16) & 0xFF;
    int g = (color >> 8)  & 0xFF;
    int b =  color        & 0xFF;
    return (b << 16) | (0xff << 8) | r;
}


void render_pixels(Vector3 pos) {
    Uint64 tix = SDL_GetTicks();
    for (int y=0,i=0; y < T_HEIGHT; y++) {
	for (int x=0; x < T_WIDTH; x ++, i++) {
	    int py = y + 240;
	    int color = (Uint32)(x*py*py*3/4 + py*py*x*3/4 + tix*20) & 0x0000ffff;
	    // render smoothed-location of player
	    if (( SDL_abs(y-pos.y) < SIZE) & (SDL_abs(x-pos.x) < SIZE)) {
		color = (color << 16) & 0xff0000ff;
	    };

	    // render ACTUAL location of player
	    if (( SDL_abs(y-player.pos.y) == SIZE) & (SDL_abs(x-player.pos.x) < SIZE) | ( SDL_abs(x-player.pos.x) == SIZE) & (SDL_abs(y-player.pos.y) < SIZE) ) {
		color = 0xff0000ff;
	    };
	    pixels[i] = color;
	}
    }
}

void calc_fps() {
    Uint64 now = SDL_GetTicks();
    if (now - fps_last >= 1000) {   // once per second
	double fps = nframes * 1000.0 / (now - fps_last);

	char title[128];
	SDL_snprintf(title, sizeof(title), "Meow - FPS: %.1f", fps);
	SDL_SetWindowTitle(window, title);

	nframes = 0;
	fps_last = now;
    }
}


SDL_AppResult SDL_AppIterate(void *appstate) {
    void *tex_pixels;
    int pitch;


    nframes++;
    calc_fps();



    do_ticks();
    //render_game();
    cast_ray();
    SDL_LockTexture(texture, NULL, &tex_pixels, &pitch);
    //SDL_memcpy(tex_pixels, pixels, T_HEIGHT*T_WIDTH *sizeof(Uint32));
    for (int i=0, sp=0, dp=0; i < T_HEIGHT; i++, dp+=T_WIDTH, sp+=pitch) {
    	SDL_memcpy(tex_pixels+sp, pixels +dp, T_WIDTH*sizeof(Uint32));
    }
    SDL_UnlockTexture(texture);
    SDL_RenderTexture(renderer, texture, NULL, NULL);
    SDL_RenderPresent(renderer);
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void *appstate, SDL_AppResult result) {

}
