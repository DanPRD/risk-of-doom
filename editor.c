#define SDL_MAIN_USE_CALLBACKS 1
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "cimgui.h"
#include "cimgui_impl.h"
#include "editor.h"
#include "entities.h"
#include "maths.h"

#define igGetIO igGetIO_Nil
#define WIDTH 1280
#define HEIGHT 720


// keybinds
#define BIND_ADD_NEW_POINT SDL_SCANCODE_E
#define BIND_SNAP_TO_GRID SDL_SCANCODE_LSHIFT

// SDL variables
SDL_Window *window = NULL;
SDL_Renderer *renderer = NULL;
SDL_Texture *texture = NULL;
const bool *keyboard = NULL;

// fps counters
Uint64 fps_last = 0;
Uint32 nframes = 0;

// level storage
size_t num_sectors;
size_t num_points;
Sector sectors[128];
Vec2 points[512];
Player player;

typedef struct Colour {
    Uint8 r, g, b;
} Colour;

// editor variables
Vec2 screen_anchor = {0, 0};
Colour bg_col = {10, 10, 10};
Colour grid_col = {25, 25, 25};
float grid_square_size = 50;
float zoom_scale = 1.0;
float point_radius = 15;
float snap_range = 15;

// user activity variables
bool move_key_down = false;
bool adding_new_point = false;
bool snapping_enabled = false;




void draw_circle(float cx, float cy) {
    float radius = point_radius * (zoom_scale /2);
    cx = screen_anchor.x + cx * zoom_scale;
    cy = screen_anchor.y + cy * zoom_scale;
    for (int32_t y = -radius; y <= radius; y++) {
        float inner = (radius - 1) * (radius - 1) - (float)(y * y);
        if (inner < 0) continue; // causes rendering errors on the top and bottom sides
        int32_t dx = (int32_t)SDL_sqrtf(inner + 0.5f);
        //printf("cx: %f dx: %d cy: %f y:%d \n", cx, dx, cy, y);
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
    float mx,my;
    SDL_GetMouseState(&mx, &my);

    if (event->type == SDL_EVENT_QUIT) {
        return SDL_APP_SUCCESS;
    }

    if (event->type == SDL_EVENT_KEY_DOWN) {
    	switch(event->key.scancode) {
    	    case SDL_SCANCODE_ESCAPE: {
		return SDL_APP_SUCCESS;
    	    }

    	    case BIND_ADD_NEW_POINT: {
		adding_new_point = !adding_new_point;
		break;
    	    }

    	    case BIND_SNAP_TO_GRID: {
		snapping_enabled = true;
		break;
    	    }
    	}
    }

    if (event->type == SDL_EVENT_KEY_UP) {
    	switch(event->key.scancode) {
    	    case BIND_SNAP_TO_GRID: {
    	    	snapping_enabled = false;
    	    	break;
    	    }
    	}
    }


    if (event->type == SDL_EVENT_MOUSE_BUTTON_UP) {
    	switch(event->button.button) {

    	    case SDL_BUTTON_RIGHT: {
		move_key_down = false;
		break;
    	    }


    	}
    }

    if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
    	switch(event->button.button) {
    	    case SDL_BUTTON_RIGHT: {
    	       move_key_down = true;
    	       break;
    	   }
    	    case SDL_BUTTON_LEFT: {
		if (adding_new_point) {
		    mouse_to_world(&mx, &my);
		    if (snapping_enabled) snap_world_pos(&mx, &my);
		    add_point_to_world(mx, my);
		    adding_new_point = false;
		}
    	    }
    	}
    }

    if (event->type == SDL_EVENT_MOUSE_WHEEL) {
    	float dy = event->wheel.y;
    	if (event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ) {
    	    dy *= -1;
    	}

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


// convert from mouse coordinates to world coordinates, reversing the zooming and screen movement
void mouse_to_world(float *mx, float *my) {
    *mx = (*mx - screen_anchor.x) / zoom_scale;
    *my = (*my - screen_anchor.y) / zoom_scale;
}

// snap a world position to the grid
void snap_world_pos(float *mx, float *my) {
   float dx = SDL_fmodf(*mx, grid_square_size);
   float dy = SDL_fmodf(*my, grid_square_size);
   if (dx < snap_range) {
       *mx -= dx;
   } else if ((grid_square_size - dx) < snap_range) {
       *mx += (grid_square_size - dx);
   }

   if (dy < snap_range) {
       *my -= dy;
   } else if ((grid_square_size - dy) < snap_range) {
       *my += (grid_square_size - dy);
   }
}


// add a world position to the points array
void add_point_to_world(float mx, float my) {
    //mouse_to_world(&mx, &my);
    points[num_points] = (Vec2){mx, my};
    num_points++;
}


SDL_AppResult SDL_AppIterate(void *appstate) {
    nframes++;
    calc_fps();
    //printf("zs: %f, sa: (%f, %f) REAL_sa (%f, %f)", zoom_scale, screen_anchor.x, screen_anchor.y, screen_anchor.x/zoom_scale, screen_anchor.y/zoom_scale);


    SDL_SetRenderDrawColor(renderer, bg_col.r, bg_col.g, bg_col.b, 255);
    SDL_RenderClear(renderer);



    draw_grid();

    for (int idx = 0; idx < num_points; idx++) {
    	printf("drawing %d, %f, %f\n", idx, points[idx].x, points[idx].y);
	draw_circle(points[idx].x, points[idx].y);
    }

    float mx,my;
    SDL_GetMouseState(&mx, &my);
    mouse_to_world(&mx, &my);
    if (adding_new_point) {
    	if (snapping_enabled) {
	    snap_world_pos(&mx, &my);
    	}
    	draw_circle(mx, my);
    }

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
