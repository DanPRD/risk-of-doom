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

#include "editor.h"
#include "entities.h"
#include "maths.h"
#include "ll.h"

#define igGetIO igGetIO_Nil
#define WIDTH 1280
#define HEIGHT 720


// keybinds
#define BIND_ADD_NEW_POINT SDL_SCANCODE_E
#define BIND_SNAP_TO_GRID SDL_SCANCODE_LSHIFT
#define BIND_EXIT_ACTION SDL_SCANCODE_ESCAPE
#define BIND_QUIT SDL_SCANCODE_Q
#define BIND_MOVE_POINT SDL_SCANCODE_LCTRL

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
Sector sectors[128];
LinkedList points = {NULL,NULL};
LinkedList walls = {NULL,NULL};
Player player;

// editor variables
Vec2 screen_anchor = {0, 0};
Colour bg_col = {0x1b, 0x1b, 0x1b};
Colour grid_col = {0x10, 0x10, 0x10};
Colour point_col = {0, 255, 255};
Colour wall_col = {255, 255, 255};
Colour hover_col = {0x5f, 0xff, 0xd7};
float grid_square_size = 25;
float zoom_scale = 4.2;
float point_radius = 3;
float snap_range = 15;

// user activity variables
bool move_key_down = false;
bool adding_new_point = false;
bool snapping_enabled = false;
bool adding_new_wall = false;
bool moving_point = false;
Point *new_wall_start = {0};
Point *point_being_moved = NULL;



// take in world positions
void draw_circle(float cx, float cy, Colour col) {
    float radius = point_radius * (zoom_scale);
    cx = screen_anchor.x + cx * zoom_scale;
    cy = screen_anchor.y + cy * zoom_scale;
    SDL_SetRenderDrawColor(renderer, col.r, col.g, col.b, 255);
    for (int32_t y = -radius; y <= radius; y++) {
        float inner = (radius - 1) * (radius - 1) - (float)(y * y);
        if (inner < 0) continue; // causes rendering errors on the top and bottom sides
        int32_t dx = (int32_t)SDL_sqrtf(inner + 0.5f);
        //printf("cx: %f dx: %d cy: %f y:%d \n", cx, dx, cy, y);
        SDL_RenderLine(renderer, cx - dx, cy + y, cx + dx, cy + y);
    }
}


// take in world positions
void draw_line(Point w0, Point w1) {
    SDL_SetRenderDrawColor(renderer, wall_col.r, wall_col.g, wall_col.b, 255);
    world_to_screen(&w0);
    world_to_screen(&w1);
    SDL_RenderLine(renderer, w0.x, w0.y, w1.x, w1.y);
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
    	    case BIND_QUIT: {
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

    	    case BIND_EXIT_ACTION: {
		if (adding_new_wall) {
		    adding_new_wall = false;
		}
		else if (adding_new_point) {
		    adding_new_point = false;
		}
    	    }
	    case BIND_MOVE_POINT: {
		moving_point = true;
		find_point_under_mouse(mx, my, &point_being_moved);
	   }
    	}
    }

    if (event->type == SDL_EVENT_KEY_UP) {
    	switch(event->key.scancode) {
    	    case BIND_SNAP_TO_GRID: {
    	    	snapping_enabled = false;
    	    	break;
    	    }
    	    case BIND_MOVE_POINT: {
    	    	moving_point = false;
    	    	point_being_moved = NULL;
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
    	       Point *p = NULL;
    	       if (((p = get_point_under_mouse(mx, my)) != NULL)) {
		  p->show_dbg_window = !p->show_dbg_window;
    	       }
    	       break;
    	   }
    	    case SDL_BUTTON_LEFT: {
		if (adding_new_point) {
		    mouse_to_world(&mx, &my);
		    if (snapping_enabled) snap_world_pos(&mx, &my);
		    add_point_to_world(mx, my);
		    adding_new_point = false;
		}
		else if (adding_new_wall) {
		    // check if wall is over a point, add wall if two points connected
		    Point *new_wall_end = {0};
		    if (find_point_under_mouse(mx, my, &new_wall_end) || (snapping_enabled && find_nearest_point_in_range(mx, my, &new_wall_end))) {
		    	if (new_wall_start->x == new_wall_end->x && new_wall_start->y == new_wall_end->y) break;
		    	EWall *w = calloc(1, sizeof(EWall));
			*w = (EWall){
			    .v1 = new_wall_start,
			    .v2 = new_wall_end,
			    .show_dbg_window = false
			};
			LL_push(&walls, w);
			adding_new_wall = false;
		    }
		}
		else {
		    // user must be trying to click on a point - is mouse over a point? start the wall drawing
		    Point *p = {0};
		    if (find_point_under_mouse(mx, my, &p)) {
		    	new_wall_start = p;
			adding_new_wall = true;
		    }

		}
    	    }
    	}
    }

    if (event->type == SDL_EVENT_MOUSE_WHEEL && !igGetIO()->WantCaptureMouse) {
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

    if (event->type == SDL_EVENT_MOUSE_MOTION && !igGetIO()->WantCaptureMouse) {
    	if (move_key_down) {
            float dx = event->motion.xrel;
            float dy = event->motion.yrel;
            screen_anchor.x += dx;
            screen_anchor.y += dy;
        } else if (point_being_moved != NULL && moving_point) {
            float dx = event->motion.xrel;
            float dy = event->motion.yrel;
            point_being_moved->x += dx/zoom_scale;
            point_being_moved->y += dy/zoom_scale;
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
void snap_world_pos(float *wx, float *wy) {
   float dx = SDL_fmodf(*wx, grid_square_size);
   float dy = SDL_fmodf(*wy, grid_square_size);
   if (dx < snap_range) {
       *wx -= dx;
   } else if ((grid_square_size - dx) < snap_range) {
       *wx += (grid_square_size - dx);
   }

   if (dy < snap_range) {
       *wy -= dy;
   } else if ((grid_square_size - dy) < snap_range) {
       *wy += (grid_square_size - dy);
   }
}

// world to screen coords
void world_to_screen(Point *p) {
    p->x = screen_anchor.x + p->x * zoom_scale;
    p->y = screen_anchor.y + p->y * zoom_scale;
}


// add a world position to the points array
void add_point_to_world(float mx, float my) {
    //mouse_to_world(&mx, &my);
    Point *p = calloc(1, sizeof(Point));
    *p = (Point){mx, my, false};
    LL_push(&points, p);
}

// returns true if point is found, and copies pointer to point into the pointer provided
bool find_point_under_mouse(float mx, float my, Point** dest) {
    mouse_to_world(&mx, &my);
    LLNode *cur = NULL;
    while (LL_iter(&points, &cur)) {
    	Point *p = (Point *)cur->item;
    	float dx = mx - p->x;
    	float dy = my - p->y;

    	if (dx * dx + dy * dy <= point_radius * point_radius) {
    	    *dest = p;
    	    return true;
    	}

    }
    return false;
}

// returns pointer to point in the linked list for direct manipulation
Point *get_point_under_mouse(float mx, float my) {
    mouse_to_world(&mx, &my);
    LLNode *cur = NULL;
    while (LL_iter(&points, &cur)) {
    	Point *p = (Point *)cur->item;
    	float dx = mx - p->x;
    	float dy = my - p->y;

    	if (dx * dx + dy * dy <= point_radius * point_radius) {
	    return p;
	}
    }
    return NULL;

}


bool point_is_under_mouse(Point p, float mx, float my) {
    mouse_to_world(&mx, &my);
    float dx = mx - p.x;
    float dy = my - p.y;

    if (dx * dx + dy * dy <= point_radius * point_radius) {
    	return true;
    }
    return false;
}


// find the nearest point to the mouse position within 150 world units, and copy into dest buffer
bool find_nearest_point_in_range(float mx, float my, Point** dest) {
    mouse_to_world(&mx, &my);
    LLNode *cur = NULL;
    while (LL_iter(&points, &cur)) {
    	Point *p = (Point *)cur->item;
    	float dx = mx - p->x;
    	float dy = my - p->y;
    	if (dx * dx + dy * dy <= (point_radius * point_radius) + 150) {
    	    *dest = p;
    	    return true;
    	}

    }
    return false;
}



void display_point_dbg(LLNode *p_node) {
    Point *point = (Point *)p_node->item;
    char title[32];
    snprintf(title, sizeof(title), "point (%.2f, %.2f)", point->x, point->y);
    ImGuiWindowFlags flags = 0;
    if (!igBegin(title, &point->show_dbg_window, flags)) {
	igEnd();
	return;
    }

    igEnd();
}


SDL_AppResult SDL_AppIterate(void *appstate) {
    nframes++;
    calc_fps();
    //printf("zs: %f, sa: (%f, %f) REAL_sa (%f, %f)", zoom_scale, screen_anchor.x, screen_anchor.y, screen_anchor.x/zoom_scale, screen_anchor.y/zoom_scale);


    SDL_SetRenderDrawColor(renderer, bg_col.r, bg_col.g, bg_col.b, 255);
    SDL_RenderClear(renderer);



    draw_grid();

    float mx,my;
    SDL_GetMouseState(&mx, &my);
    if (adding_new_point) {
    	mouse_to_world(&mx, &my);
    	if (snapping_enabled) {
	    snap_world_pos(&mx, &my);
    	}
    	draw_circle(mx, my, point_col);
    }
    else if (adding_new_wall) {
    	Point line = {mx, my};
    	Point *line_end = &line;
    	if (!(snapping_enabled && find_nearest_point_in_range(mx, my, &line_end))) {
	    mouse_to_world(&line_end->x, &line_end->y);
    	}
    	draw_line(*new_wall_start, *line_end);
    }

    LLNode *cur = NULL;
    while (LL_iter(&walls, &cur)){
    	EWall *w = (EWall *)cur->item;
    	draw_line(*w->v1, *w->v2);
    }


    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    igNewFrame();

    SDL_GetMouseState(&mx, &my);
    cur = NULL;
    while (LL_iter(&points, &cur)) {
    	//printf("drawing %d, %f, %f\n", idx, points[idx].x, points[idx].y);
    	Colour col = point_col;
    	Point *p = (Point *)cur->item;
    	if (point_is_under_mouse(*p, mx, my)) col=hover_col;
	draw_circle(p->x, p->y, col);
	if (p->show_dbg_window) {
	    display_point_dbg(cur);
	}

    }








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
