#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>
#include <SDL3/SDL_oldnames.h>
#include <stdio.h>
#include "renderer.h"

// texture size
#define T_WIDTH 960
#define T_HEIGHT 540

// screen size
#define S_WIDTH 1920
#define S_HEIGHT 1080

// fixed timestep for physics/world objects
#define TICK_RATE 64.0
#define DT 1.0 / TICK_RATE // delta time
#define SIZE 25



SDL_Window *window = NULL;
SDL_Renderer *renderer = NULL;
SDL_Texture *texture = NULL;


Uint32 pixels[T_WIDTH * T_HEIGHT];
Uint64 fps_last = 0;
Uint32 nframes = 0;

Uint64 time_last = 0;
double time_elapsed = 0.0;



typedef struct Vector3 {
    float x, y, z;
} Vector3;


typedef struct Camera {
    float yaw, pitch;
} Camera;


typedef struct Player {
   Vector3 pos, vel, prev_pos;
   Camera camera;
} Player;

Player player = {.pos = {.y = (float)T_HEIGHT/2.0}, .vel = {.x = 40}};




void do_ticks() {
    Uint64 time_now = SDL_GetPerformanceCounter();
    double frame_time = (double)(time_now-time_last) / SDL_GetPerformanceFrequency();

    time_last = time_now;
    time_elapsed += frame_time;

    while (time_elapsed >= DT) {
	update_game();
	time_elapsed -= DT;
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
    render_game();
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
