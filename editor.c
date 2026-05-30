#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>
#define SDL_MAIN_USE_CALLBACKS 1
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "cimgui.h"
#include "cimgui_impl.h"
#include "entities.h"
#include "maths.h"

#define igGetIO igGetIO_Nil
#define WIDTH 1280
#define HEIGHT 720


SDL_Window *window = NULL;
SDL_Renderer *renderer = NULL;
SDL_Texture *texture = NULL;

// fps counters
Uint64 fps_last = 0;
Uint32 nframes = 0;


size_t num_sectors;
Sector sectors[128];
Player player;

typedef struct Colour {
    Uint8 r, g, b;
} Colour;


Vec2 screen_anchor = {0, 0};

Colour bg_col = {10, 10, 10};
Colour grid_col = {25, 25, 25};

float grid_square_size = 50;
float zoom_scale = 1.0;

bool move_key_down = false;

const bool *keyboard = NULL;

void DrawFilledCircle(int32_t cx, int32_t cy, int32_t radius) {
    radius *= (zoom_scale /2);
    cx = screen_anchor.x + cx * zoom_scale;
    cy = screen_anchor.y + cy * zoom_scale;
    for (int32_t y = -radius; y <= radius; y++) {
        int32_t dx = (int32_t)SDL_sqrtf((float)((radius-1) * (radius-1) - y * y) + 0.5f);
        if (dx ==0) {
	    continue; 
        }
        //printf("cx: %d dx: %d cy: %d y:%d \n", cx, dx, cy, y);

        if (y == 0) {
            dx -= 1;
        }

        SDL_RenderLine(renderer, cx - dx, cy + y, cx + dx, cy + y);
    }
    printf("\n\n\n\n");
}


void draw_grid() {
    SDL_SetRenderDrawColor(renderer, grid_col.r, grid_col.g, grid_col.b, 255);
    for (float x = (SDL_fmod(screen_anchor.x, grid_square_size*zoom_scale)); x <= WIDTH; x += (grid_square_size*zoom_scale)) {
	SDL_RenderLine(renderer, x, 0, x, HEIGHT-1);
    }
    SDL_SetRenderDrawColor(renderer, grid_col.r, grid_col.g, grid_col.b, 255);
    for (float y = (SDL_fmod(screen_anchor.y, grid_square_size*zoom_scale)); y <= HEIGHT; y += (grid_square_size*zoom_scale)) {
    	SDL_RenderLine(renderer, 0, y, WIDTH-1, y);
    }
}

SDL_AppResult SDL_AppInit(void **appstate, int argc, char **argv) {
    window = SDL_CreateWindow("Level Editor", WIDTH, HEIGHT, 0);
    renderer = SDL_CreateRenderer(window, NULL);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STREAMING, WIDTH, HEIGHT);
    keyboard = SDL_GetKeyboardState(NULL);

    igCreateContext(NULL);
    ImGuiIO *io = igGetIO();
    io->ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io->ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;

    igStyleColorsDark(NULL);

    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);
    return SDL_APP_CONTINUE;

}

SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *event) {
 

    ImGui_ImplSDL3_ProcessEvent(event);
    if ((event->type == SDL_EVENT_KEY_DOWN && event->key.scancode == SDL_SCANCODE_ESCAPE) ||
        event->type == SDL_EVENT_QUIT) {
        return SDL_APP_SUCCESS;
    }

    if (event->type == SDL_EVENT_MOUSE_BUTTON_UP) {
    	switch(event->button.button) {
    	    case SDL_BUTTON_RIGHT: {
		    move_key_down = false;
    	    	}
    	}
    }

    if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
    	switch(event->button.button) {
    	    case SDL_BUTTON_RIGHT: {
    	       move_key_down = true;
    	   }
    	}
    }

    if (event->type == SDL_EVENT_MOUSE_WHEEL) {
    	float dy = event->wheel.y;
    	float mx, my;
    	if (event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ) {
    	    dy *= -1;
    	}
	SDL_GetMouseState(&mx, &my);

	float worldx = (mx - screen_anchor.x) / zoom_scale;
	float worldy = (my - screen_anchor.y) / zoom_scale;

    	zoom_scale = max(zoom_scale + (dy/5.0f), 0.1);

    	screen_anchor.x = mx - worldx * zoom_scale;
    	screen_anchor.y = my - worldy * zoom_scale;
    }

    if (event->type == SDL_EVENT_MOUSE_MOTION && move_key_down) {
    	if (!igGetIO()->WantCaptureMouse) {
            float dx = event->motion.xrel;
            float dy = event->motion.yrel;
            screen_anchor.x += dx;
            screen_anchor.y += dy;
        }
    }




    return SDL_APP_CONTINUE;
}

bool open = true;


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
    nframes++;
    calc_fps();
    printf("zs: %f, sa: (%f, %f) REAL_sa (%f, %f)", zoom_scale, screen_anchor.x, screen_anchor.y, screen_anchor.x/zoom_scale, screen_anchor.y/zoom_scale);


    SDL_SetRenderDrawColor(renderer, bg_col.r, bg_col.g, bg_col.b, 255);
    SDL_RenderClear(renderer);



    draw_grid();
    DrawFilledCircle(200, 200, 15);
    DrawFilledCircle(250, 300, 10);

    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    igNewFrame();


    igShowDemoWindow(&open);

    igRender();
    ImDrawData *draw_data = igGetDrawData();
    ImGui_ImplSDLRenderer3_RenderDrawData(draw_data, renderer);
    SDL_RenderPresent(renderer);

    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void *appstate, SDL_AppResult result) {
    ImGui_ImplSDL3_Shutdown();
    ImGui_ImplSDLRenderer3_Shutdown();
    igDestroyContext(NULL);

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
}
