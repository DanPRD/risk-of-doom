#include <limits.h>
#include <string.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <float.h>
#include <sys/stat.h>

#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "cimgui.h"
#include "cimgui_impl.h"

#include "editor.h"
#include "entities.h"
#include "maths.h"
#include "ll.h"
#include "hash.h"

#define igGetIO igGetIO_Nil
#define WIDTH 1536
#define HEIGHT 864


// keybinds
#define BIND_ADD_NEW_POINT SDL_SCANCODE_E //toggle
#define BIND_SNAP_TO_GRID SDL_SCANCODE_LSHIFT //hold
#define BIND_EXIT_ACTION SDL_SCANCODE_ESCAPE 
#define BIND_QUIT SDL_SCANCODE_Q
#define BIND_MOVE_POINT SDL_SCANCODE_LCTRL //hold
#define BIND_DELETE_ENTITY SDL_SCANCODE_X // 1shot
#define BIND_CREATE_PLAYER SDL_SCANCODE_P //toggle
#define BIND_SECTOR_SELECT SDL_SCANCODE_S //hold

// SDL variables
SDL_Window *window = NULL;
SDL_Renderer *renderer = NULL;
SDL_Texture *texture = NULL;

// fps counters
Uint64 fps_last = 0;
Uint32 nframes = 0;


const char save_dir[8] = "./maps/";
bool show_demo = false;

// editor variables
Vec2 screen_anchor = {0, 0};
Colour bg_col = {0x1b, 0x1b, 0x1b};
Colour grid_col = {0x10, 0x10, 0x10};
Colour point_col = {0, 255, 255};
Colour wall_col = {255, 255, 255};
Colour hover_col = {0x5f, 0xff, 0xd7};
Colour player_col = {0x28, 0xff, 0x6b};
Colour portal_col = {0xe9, 0x92, 0xfc};
Colour editing_col = {0x28, 0xff, 0x6b};
float grid_square_size = 10.0f;
float zoom_scale = 30;
float point_radius = 0.2f;
float snap_range = 0.75f;
float wall_select_distance = 0.5f;
int pointid_counter = 0;
int wallid_counter = 0;
int sectorid_counter = 0;
char map_name[64];

const char RESOURCES_DIR[] = "./resources/";
const char NO_TEXTURE[] = "./resources/missing.png";
#define TEX_THUMB_WIDTH 64
#define TEX_THUMB_HEIGHT 64
HashMap textures = {0};

// user activity variables
static struct {
    LinkedList points, walls, sectors;
    Point *point_to_delete; // this is to fix weird timing bugs when deleting a point and it incurs a use-after-free when rendering the same point
    LLNode *sector_to_delete;
    int editing_sector;
    struct {
    	bool move_key_down;
    	bool adding_new_point;
    	bool snapping_enabled;
    } flags;

    struct {
	Point start,end;
	bool active;
    } sector_select;

    struct {
    	bool active;
	EWall *wall;
	Point *point;
    } moving_entity;

    struct {
    	bool active;
    	Point *start;
    } adding_wall;

    struct {
    	bool moving;
    	bool creating;
    	bool show_dbg;
    	Player entity;
    } player;
} state = {0};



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
        //printf("cx: %f dx: %d cy: state%f y:%d \n", cx, dx, cy, y);
        SDL_RenderLine(renderer, cx - dx, cy + y, cx + dx, cy + y);
    }
}


// take in world positions
void draw_line(Point w0, Point w1, Colour col) {
    SDL_SetRenderDrawColor(renderer, col.r, col.g, col.b, 255);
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

    // load available textures
    textures = HM_create(4096);
    load_textures(RESOURCES_DIR);

    // x,y coords are set to FLT_MAX when position has not been set
    state.sector_select.start = (Point){FLT_MAX, FLT_MAX, -1, 0};
    state.player.entity.pos = (Vec3){FLT_MAX, FLT_MAX, 0};
    state.player.entity.camera.yawcos = SDL_cosf(state.player.entity.camera.yaw);
    state.player.entity.camera.yawsin = SDL_sinf(state.player.entity.camera.yaw); 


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


    if (igGetIO()->WantCaptureMouse) {
    	return SDL_APP_CONTINUE;
    }

    if (event->type == SDL_EVENT_QUIT) {
        return SDL_APP_SUCCESS;
    }

    if (event->type == SDL_EVENT_KEY_DOWN) {
    	switch(event->key.scancode) {
    	    case BIND_QUIT: {
		return SDL_APP_SUCCESS;
    	    }

    	    case BIND_ADD_NEW_POINT: {
		state.flags.adding_new_point = !state.flags.adding_new_point;
		break;
    	    }

    	    case BIND_SNAP_TO_GRID: {
		state.flags.snapping_enabled = true;
		break;
    	    }

    	    case BIND_EXIT_ACTION: {
		if (state.adding_wall.active) {
		    state.adding_wall.active = false;
		}
		else if (state.flags.adding_new_point) {
		    state.flags.adding_new_point = false;
		}
		break;
    	    }

	    case BIND_MOVE_POINT: {
		state.moving_entity.active = true;
		if (get_point_under_mouse(mx, my, &state.moving_entity.point)) break;
		if (player_under_mouse(mx, my)) {
		    state.player.moving = true;
		    break;
		}
		if (get_wall_under_mouse(mx, my, &state.moving_entity.wall)) break;

		break;
	   }

	    case BIND_CREATE_PLAYER: {
	    	state.player.creating = !state.player.creating;
	    	break;
	    }

	    case BIND_SECTOR_SELECT: {
	    	state.sector_select.active = true;
	    	break;
	    }
    	}
    }

    if (event->type == SDL_EVENT_KEY_UP) {
    	switch(event->key.scancode) {
    	    case BIND_SNAP_TO_GRID: {
    	    	state.flags.snapping_enabled = false;
    	    	break;
    	    }

	    case BIND_SECTOR_SELECT: {
	    	state.sector_select.active = false;
	    	state.sector_select.start.x = FLT_MAX;
	    	state.sector_select.start.y = FLT_MAX;
	    	break;
	    }

    	    case BIND_MOVE_POINT: {
    	    	state.moving_entity.active = false;
    	    	state.moving_entity.point = NULL;
    	    	state.moving_entity.wall = NULL;
    	    	state.player.moving = false;
    	    }
    	}
    }


    if (event->type == SDL_EVENT_MOUSE_BUTTON_UP) {
    	switch(event->button.button) {

    	    case SDL_BUTTON_LEFT: {
    	    	if (state.sector_select.active) {
    	    	    state.sector_select.active = false;
    	    	    mouse_to_world(&mx, &my);
    	    	    state.sector_select.end.x = mx;
    	    	    state.sector_select.end.y = my;
    	    	    create_sector();
    	    	    state.sector_select.start.x = FLT_MAX;
    	    	    state.sector_select.start.y = FLT_MAX;
    	    	    state.sector_select.end.x = FLT_MAX;
    	    	    state.sector_select.end.y = FLT_MAX;

    	    	}
    	    }

    	    case SDL_BUTTON_RIGHT: {
		state.flags.move_key_down = false;
		break;
    	    }


    	}
    }

    if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
    	switch(event->button.button) {
    	    case SDL_BUTTON_RIGHT: {
    	       state.flags.move_key_down = true;
    	       Point *p = NULL;
    	       EWall *w = NULL;
    	       if (get_point_under_mouse(mx, my, &p)) {
    	       	   p->show_dbg_window = !p->show_dbg_window;
    	       }
    	       else if (player_under_mouse(mx, my)) {
    	       	   state.player.show_dbg = !state.player.show_dbg;
    	       }
    	       else if (get_wall_under_mouse(mx, my, &w)) {
    	       	   w->show_dbg_window = !w->show_dbg_window;
    	       }
    	       break;
    	   }
    	    case SDL_BUTTON_LEFT: {
		if (state.flags.adding_new_point) {
		    mouse_to_world(&mx, &my);
		    if (state.flags.snapping_enabled) snap_world_pos(&mx, &my);
		    add_point_to_world(mx, my);
		    state.flags.adding_new_point = false;
		}
		else if (state.adding_wall.active) {
		    // check if wall is over a point, add wall if two points connected
		    Point *new_wall_end = {0};
		    if (get_point_under_mouse(mx, my, &new_wall_end) || (state.flags.snapping_enabled && find_nearest_point_in_range(mx, my, &new_wall_end))) {
			if (state.adding_wall.start->x == new_wall_end->x && state.adding_wall.start->y == new_wall_end->y) break;
			add_wall_to_world(new_wall_end);
		    }
		} else if (state.player.creating) {
		    mouse_to_world(&mx, &my);
		    if (state.flags.snapping_enabled) snap_world_pos(&mx, &my);
		    state.player.entity.pos.x = mx;
		    state.player.entity.pos.y = my;
		    state.player.entity.pos.z = 1.5f;
		    state.player.creating = false;
		} else if (state.sector_select.active) {
		    if (state.sector_select.start.x == FLT_MAX && state.sector_select.start.y == FLT_MAX) {
		    	mouse_to_world(&mx, &my);
		    	state.sector_select.start.x = mx;
		    	state.sector_select.start.y = my;
		    }

		}
		else {
		    // user must be trying to click on a point - is mouse over a point? start the wall drawing
		    Point *p = {0};
		    if (get_point_under_mouse(mx, my, &p)) {
		    	state.adding_wall.start = p;
			state.adding_wall.active = true;
		    }

		}
    	    }
    	}
    }

    if (event->type == SDL_EVENT_MOUSE_WHEEL) {
    	float dy = event->wheel.y;
    	if (event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ) dy *= -1;

	float worldx = (mx - screen_anchor.x) / zoom_scale;
	float worldy = (my - screen_anchor.y) / zoom_scale;

	float scaling = (SDL_powf(zoom_scale, 1.005f)) - zoom_scale;
	scaling *= (dy > 0 ? 1 : -1);
    	zoom_scale = max(zoom_scale + scaling + dy/5.0f, 0.1);

    	screen_anchor.x = mx - worldx * zoom_scale;
    	screen_anchor.y = my - worldy * zoom_scale;

    }

    if (event->type == SDL_EVENT_MOUSE_MOTION) {
	mouse_to_world(&mx, &my);
        if (state.flags.snapping_enabled) snap_world_pos(&mx, &my);
    	float dx = event->motion.xrel;
        float dy = event->motion.yrel;
    	if (state.flags.move_key_down) {
            screen_anchor.x += dx;
            screen_anchor.y += dy;
        } else if (state.moving_entity.point != NULL && state.moving_entity.active) {
            state.moving_entity.point->x = mx;
            state.moving_entity.point->y = my;
        } else if (state.moving_entity.wall != NULL && state.moving_entity.active) {
            state.moving_entity.wall->v1->x += dx/zoom_scale;
            state.moving_entity.wall->v1->y += dy/zoom_scale;
            state.moving_entity.wall->v2->x += dx/zoom_scale;
            state.moving_entity.wall->v2->y += dy/zoom_scale;
        } else if (state.player.moving && state.moving_entity.active) {
            state.player.entity.pos.x = mx;
            state.player.entity.pos.y = my;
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
	SDL_snprintf(title, sizeof(title), "Editor FPS: %.1f", fps);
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
    if ((SDL_fabsf(dx) < snap_range)) {
       *wx -= dx;
    } else if ((grid_square_size - SDL_fabsf(dx)) < snap_range) {
    	if (dx > 0) {
    	    *wx += (grid_square_size - dx);
    	} else {
    	    *wx -= (grid_square_size - SDL_fabsf(dx));
    	}
    }

    if (SDL_fabsf(dy) < snap_range) {
        *wy -= dy;
    } else if ((grid_square_size - SDL_fabsf(dy)) < snap_range) {
    	if (dy > 0) {
    	    *wy += (grid_square_size - dy);
    	} else {
    	    *wy -= (grid_square_size - SDL_fabsf(dy));
    	}
    }
}

// world to screen coords
void world_to_screen(Point *p) {
    p->x = screen_anchor.x + p->x * zoom_scale;
    p->y = screen_anchor.y + p->y * zoom_scale;
}


// add a world position to the points array
Point *add_point_to_world(float wx, float wy) {
    LLNode *cur = NULL;
    // if point already exists return pointer that that instead
    while (LL_iter(&state.points, &cur)) {
    	Point *p_cur = cur->item;
    	if (p_cur->x == wx && p_cur->y == wy) {
    	    return p_cur;
    	}
    }
    Point *p = calloc(1, sizeof(Point));
    *p = (Point){
    	.x = wx,
    	.y = wy,
    	.id = pointid_counter++,
    	.show_dbg_window = false
    };
    LL_push(&state.points, p);
    return p;
}

void add_wall_to_world(Point *new_wall_end) {
    EWall *w = calloc(1, sizeof(EWall));
    *w = (EWall){
	.v1 = state.adding_wall.start,
	.v2 = new_wall_end,
	.id = wallid_counter++,
	.show_dbg_window = false
    };
    LL_push(&state.walls, w);
    state.adding_wall.active = false;
}

EWall *load_wall(Point *start, Point *end, bool is_portal, const char *texture_name) {
    // check if wall exists first
    LLNode *cur = NULL;
    while (LL_iter(&state.walls, &cur)) {
	EWall *w_cur = cur->item;
	if ((w_cur->v1 == start && w_cur->v2 == end) ||
	    (w_cur->v1 == end && w_cur->v2 == start)) {
	    return w_cur;
	}
    }
    EWall *w = calloc(1, sizeof(EWall));
    *w = (EWall){
	.v1 = start,
	.v2 = end,
	.id = wallid_counter++,
	.is_portal = is_portal,
	.show_dbg_window = false
    };
    strncpy(w->texture_name, texture_name, sizeof(w->texture_name));
    LL_push(&state.walls, w);
    return w;
}

void remove_point(Point *p) {
    LLNode *cur = NULL;
    if (state.adding_wall.start == p) {
    	state.adding_wall.active = false;
    	state.adding_wall.start = NULL;
    }
    while (LL_iter(&state.points, &cur)) {
    	if (cur->item == p) {
    	    // find walls and remove them as well
	    LLNode *w_cur = NULL;
	    LLNode *to_remove[512];
	    size_t walls_removed = 0;
	    while (LL_iter(&state.walls, &w_cur)) {
	    	EWall *wall = w_cur->item;
		if (wall->v1 == p || wall->v2 == p) {
		    to_remove[walls_removed] = w_cur;
		    walls_removed++;
		}
	    }
	    while (walls_removed > 0) {
		LL_remove(&state.walls, to_remove[walls_removed-1]);
		walls_removed -= 1;
	    }

	    LL_remove(&state.points, cur);
	    return;
    	}
    }

}

void remove_wall(EWall* w) {
    LLNode *cur = NULL;
    while (LL_iter(&state.walls, &cur)) {
    	if (cur->item == w) {
	    LL_remove(&state.walls, cur);
	    return;
    	}
    }
}

bool player_under_mouse(float mx, float my) {
    mouse_to_world(&mx, &my);
    float dx = mx - state.player.entity.pos.x;
    float dy = my - state.player.entity.pos.y;
    if (dx * dx + dy * dy <= point_radius * point_radius) {
    	return true;
    } else {
    	return false;
    }
}

// returns true if point is found, and copies pointer to point into the pointer provided
bool get_point_under_mouse(float mx, float my, Point** dest) {
    mouse_to_world(&mx, &my);
    LLNode *cur = NULL;
    while (LL_iter(&state.points, &cur)) {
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


// returns wall under mouse within wall hover range
bool get_wall_under_mouse(float mx, float my, EWall** dest) {
    mouse_to_world(&mx, &my);
    LLNode *cur = NULL;
    while (LL_iter(&state.walls, &cur)) {
    	EWall *w = (EWall *)cur->item;
    	Point p1 = *w->v1;
    	Point p2 = *w->v2;

    	// shrink line segment so that the visual points and the wall cant be selected at the same time
    	float dx = p1.x - p2.x;
    	float dy = p1.y - p2.y;
    	float len = SDL_sqrtf(dx*dx + dy*dy);
    	const float shrink = wall_select_distance + point_radius;
    	dx /= len;
    	dy /= len;
    	p1.x -= dx * shrink;
    	p1.y -= dy * shrink;
    	p2.x += dx * shrink;
    	p2.y += dy * shrink;

    	// do distance calculation
    	dx = p1.x - p2.x;
    	dy = p1.y - p2.y;
    	float l2 = dx*dx + dy*dy;
    	if (l2 == 0) return false;
    	float t = ((mx - p1.x) * (p2.x - p1.x) + (my - p1.y) * (p2.y - p1.y))/l2;
    	t = clamp(t, 0.0f, 1.0f);
    	Vec2 proj = {p1.x + t*(p2.x-p1.x), p1.y + t*(p2.y-p1.y)};
    	
    	dx = mx - proj.x;
    	dy = my - proj.y;
    	float distance = dx*dx + dy*dy;
    	if (distance <= wall_select_distance*wall_select_distance) {
    	    *dest = w;
    	    return true;
    	}

    }
    return false;
}

// check if given point is under the mouse, accounting for visual point radius
bool point_is_under_mouse(Point p, float mx, float my) {
    mouse_to_world(&mx, &my);
    float dx = mx - p.x;
    float dy = my - p.y;

    if (dx * dx + dy * dy <= point_radius * point_radius) {
    	return true;
    }
    return false;
}


// check if given wall is within 5 world units of the mouse (bcos lines are thin)
bool wall_is_under_mouse(EWall w, float mx, float my) {
    mouse_to_world(&mx, &my);
    Point p1 = *w.v1;
    Point p2 = *w.v2;


    // shrink line segment so that the visual points and the wall cant be selected at the same time
    float dx = p1.x - p2.x;
    float dy = p1.y - p2.y;
    float len = SDL_sqrtf(dx*dx + dy*dy);
    const float shrink = wall_select_distance + point_radius;
    dx /= len;
    dy /= len;

    p1.x -= dx * shrink;
    p1.y -= dy * shrink;
    p2.x += dx * shrink;
    p2.y += dy * shrink;

    // do distance calculation
    dx = p1.x - p2.x;
    dy = p1.y - p2.y;

    float l2 = dx*dx + dy*dy;

    if (l2 == 0) return false;
    float t = ((mx - p1.x) * (p2.x - p1.x) + (my - p1.y) * (p2.y - p1.y))/l2;
    t = clamp(t, 0.0f, 1.0f);
    Vec2 proj = {p1.x + t*(p2.x-p1.x), p1.y + t*(p2.y-p1.y)};
    
    dx = mx - proj.x;
    dy = my - proj.y;
    float distance = dx*dx + dy*dy;
    return distance <= wall_select_distance*wall_select_distance;
}

void load_textures(const char *texture_directory) {
    struct dirent *de;
    DIR *dr = opendir(texture_directory);
    if (dr == NULL) return;

    while ((de = readdir(dr)) != NULL) {
	if (de->d_type == DT_DIR && (strcmp(de->d_name, ".") != 0) && (strcmp(de->d_name, "..") != 0)) {
	    char child_dir[strlen(texture_directory) + strlen(de->d_name) + 2];
	    snprintf(child_dir, sizeof(child_dir), "%s%s/", texture_directory, de->d_name);
	    //printf("loading textures from %s\n", child_dir);
	    load_textures(child_dir);
	}
	else if (de->d_type == DT_REG) {
	    char file_path[strlen(texture_directory) + strlen(de->d_name) + 1];
	    snprintf(file_path, sizeof(file_path), "%s%s", texture_directory, de->d_name);
	    SDL_Surface *tex_surface = SDL_LoadSurface(file_path);
	    if (tex_surface == NULL) continue;
	    SDL_Surface *thumb = SDL_ScaleSurface(tex_surface, TEX_THUMB_HEIGHT, TEX_THUMB_WIDTH, SDL_SCALEMODE_NEAREST);
    	    SDL_Texture *tex_texture = SDL_CreateTextureFromSurface(renderer, thumb);
    	    SDL_DestroySurface(tex_surface);
    	    SDL_DestroySurface(thumb);
    	    if (tex_texture == NULL) continue;
	    ImTextureRef_c *texref = ImTextureRef_ImTextureRef_TextureID((ImTextureID)tex_texture);
	    HM_insert(&textures, file_path, texref);
	    //printf("loaded %s%s\n", texture_directory, de->d_name);

	}
    }
    closedir(dr);
    return;
}


// find the nearest point to the mouse position within snap range, and copy into dest buffer
// (used for snapping to points)
bool find_nearest_point_in_range(float mx, float my, Point** dest) {
    mouse_to_world(&mx, &my);
    LLNode *cur = NULL;
    while (LL_iter(&state.points, &cur)) {
    	Point *p = (Point *)cur->item;
    	float dx = mx - p->x;
    	float dy = my - p->y;
    	if (dx * dx + dy * dy <= (point_radius * point_radius) + snap_range) {
    	    *dest = p;
    	    return true;
    	}

    }
    return false;
}



void display_point_dbg(LLNode *p_node) {
    Point *point = (Point *)p_node->item;
    char title[32];
    snprintf(title, sizeof(title), "Point %d", point->id);
    ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize;
    ImVec2 wsize = {200, 100};
    igSetNextWindowSize(wsize, ImGuiCond_FirstUseEver);
    if (!igBegin(title, &point->show_dbg_window, flags)) {
	igEnd();
	return;
    }
    igSeparatorText("Position");
    igDragFloat("X", &point->x, 0.5f, -FLT_MAX, +FLT_MAX, "%.1f", 0);
    igDragFloat("Y", &point->y, 0.5f, -FLT_MAX, +FLT_MAX, "%.1f", 0);

    igSeparatorText("Options");
    ImVec2_c size = {0, 0};
    if (igButton("Delete", size)) {
	state.point_to_delete = point;
    }

    igEnd();
}

const size_t TEX_COLS = 10;
void texture_display_dbg(char *texture_name) {
    size_t col_count = 0;
    if (igTreeNode_Str("Textures")) {
    	igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding, (ImVec2_c){2,2});
	igPushStyleVar_Float(ImGuiStyleVar_FrameBorderSize, 1.0f);
    	HashMapIter texture_iter = HM_CreateIter(&textures);
    	while (HM_IterNext(&texture_iter)) {

	    //highlight current selected texture
	    bool selected_texture = strcmp(texture_name, texture_iter.current->key) == 0;

	    if (selected_texture) igPushStyleColor_U32(ImGuiCol_Border, 0xFFFFFFFF);

    	    if (col_count % TEX_COLS != 0) igSameLine(0, 5.0f);
	    if (igImageButton(texture_iter.current->key, *(ImTextureRef_c *)texture_iter.current->value, (ImVec2_c){TEX_THUMB_HEIGHT, TEX_THUMB_WIDTH}, (ImVec2_c){0, 0}, (ImVec2_c){1,1}, (ImVec4_c){0,0,0,0}, (ImVec4_c){1,1,1,1})) {
	    	strncpy(texture_name, texture_iter.current->key, TEXTURE_NAME_SIZE);
	    }
	    col_count++;

	    if (selected_texture) igPopStyleColor(1);

    	}
	igPopStyleVar(2);
    	igTreePop();
    }
}

void display_wall_dbg(LLNode *w_node) {
    EWall *wall = (EWall *)w_node->item;
    char title[32];
    snprintf(title, sizeof(title), "Wall %d", wall->id);
    ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize;
    ImVec2 wsize = {250, 400};
    igSetNextWindowSize(wsize, ImGuiCond_FirstUseEver);
    if (!igBegin(title, &wall->show_dbg_window, flags)) {
	igEnd();
	return;
    }

    // wall center
    float wcx = (wall->v1->x + wall->v2->x) * 0.5f;
    float wcy = (wall->v1->y + wall->v2->y) * 0.5f;
    float nwcx = wcx;
    float nwcy = wcy;

    igSeparatorText("Position");
    if (igDragFloat("X", &nwcx, 0.5f, -FLT_MAX, FLT_MAX, "%.1f", 0)) {
    	float dx = nwcx - wcx;
    	wall->v1->x += dx;
    	wall->v2->x += dx;
    }
    if (igDragFloat("Y", &nwcy, 0.5f, -FLT_MAX, FLT_MAX, "%.1f", 0)) {
    	float dy = nwcy - wcy;
    	wall->v1->y += dy;
    	wall->v2->y += dy;
    }
    ImVec2_c size = {0, 0};
    igSeparatorText("Points");
    if (igButton("Align X##v1", size)) {
    	if (wall->v1->y != wall->v2->y) {
	    wall->v2->x = wall->v1->x;
    	}
    }
    igSameLine(0, 5.0f);
    if (igButton("Align Y##v1", size)) {
    	if (wall->v1->x != wall->v2->x) {
	    wall->v2->y = wall->v1->y;
    	}
    }
    igSameLine(0, 5.0f);
    igDragFloat2("v1", (float *)wall->v1, 0.5f, -FLT_MAX, FLT_MAX, "%.1f", 0);
    if (igButton("Align X##v2", size)) {
    	if (wall->v1->y != wall->v2->y) {
	    wall->v1->x = wall->v2->x;
    	}
    }
    igSameLine(0, 5.0f);
    if (igButton("Align Y##v2", size)) {
    	if (wall->v1->x != wall->v2->x) {
	    wall->v1->y = wall->v2->y;
    	}
    }
    igSameLine(0, 5.0f);
    igDragFloat2("v2", (float *)wall->v2, 0.5f, -FLT_MAX, FLT_MAX, "%.1f", 0);

    igSeparatorText("Flags");
    igCheckbox("Portal", &wall->is_portal);

    texture_display_dbg(wall->texture_name);

    igSeparatorText("Options");
    if (igButton("Delete", size)) {
	remove_wall(wall);
    }

    igEnd();
}

void display_player_dbg() {
    ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize;
    ImVec2 wsize = {0, 0};
    igSetNextWindowSize(wsize, ImGuiCond_FirstUseEver);
    if (!igBegin("Player", &state.player.show_dbg, flags)) {
	igEnd();
	return;
    }

    igSeparatorText("Position");
    igDragFloat3("xyz", (float *)&state.player.entity.pos, 0.5f, -FLT_MAX, FLT_MAX, "%.1f", 0);

    igSeparatorText("Camera");
    if (igDragFloat("yaw", &state.player.entity.camera.yaw, 0.01f, 0, 2*PI, "%.2f", 0)) {
	state.player.entity.camera.yawsin = SDL_sinf(state.player.entity.camera.yaw);
	state.player.entity.camera.yawcos = SDL_cosf(state.player.entity.camera.yaw);
    }
    igDragFloat("pitch", &state.player.entity.camera.pitch, 1.0f, -1000, 1000, "%.0f", 0);

    igSeparatorText("Options");
    ImVec2_c size = {0, 0};
    if (igButton("Delete", size)) {
    	state.player.entity.pos.x = FLT_MAX;
    	state.player.entity.pos.y = FLT_MAX;
    }

    igEnd();
}

void display_sector_dbg(LLNode *sect_node) {
    ESector *sect = sect_node->item;
    ImVec2_c size = {0, 0};
    char title[32];
    snprintf(title, sizeof(title), "sector %lu", sect->idx);
    igSetNextItemOpen(state.editing_sector == sect->idx, ImGuiCond_Always);
    if (igTreeNode_Str(title)) {
    	if (igIsItemClicked(0)) state.editing_sector = sect->idx;
    	igDragFloat("Floor", &sect->floor, 0.5f, -FLT_MAX, +FLT_MAX, "%.1f", 0);
	igDragFloat("Ceiling", &sect->ceil, 0.5f, -FLT_MAX, +FLT_MAX, "%.1f", 0);
	if (igButton("Delete", size)) {
	    state.sector_to_delete = sect_node;
	}
	igSameLine(0, 5.0f);
	igCheckbox("inner", &sect->is_inner);
	igDragInt("Child Sector", &sect->child_sector, 1, -1, INT_MAX, "%d", 0);
	if (igTreeNode_Str("walls")) {
	    LLNode *w_cur = NULL;
	    while (LL_iter(&sect->walls, &w_cur)) {
	    	EWall *w = w_cur->item;
	    	char wall_title[32];
	    	snprintf(wall_title, sizeof(wall_title), "wall %d", w->id);
	    	igText(wall_title);
	    }
	    igTreePop();
	}
	texture_display_dbg(sect->texture_name);


	igTreePop();
    } else if (igIsItemClicked(0) && state.editing_sector == sect->idx) {
        state.editing_sector = -1;
    }
}

void display_editor_menu() {
    ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove;
    ImVec2 wsize = {0, 0};
    bool open = true;
    igSetNextWindowSize(wsize, ImGuiCond_FirstUseEver);
    igSetNextWindowPos((ImVec2_c){WIDTH, 0}, ImGuiCond_Always, (ImVec2_c){1, 0});
    if (!igBegin("Editor Menu", &open, flags)) {
	igEnd();
	return;
    }
    igSeparatorText("General");
    igDragFloat("Zoom Scale", &zoom_scale, 1.5f, 0.1f, FLT_MAX, "%f", 0);
    igDragFloat("Grid Size", &grid_square_size, 1.0f, 2.0f, 100.0f, "%f", 0);
    igDragFloat("Point Radius", &point_radius, 0.1f, 0.1f, 10.0f, "%f", 0);
    igDragFloat("Snap Range", &snap_range, 0.25f, 0.1f, 100.0f, "%f", 0);
    igDragFloat("Wall Hover Range", &wall_select_distance, 0.25f, 0.1f, 10.0f, "%f", 0);
    igCheckbox("show demo", &show_demo);

    igSeparatorText("Map");

    ImVec2_c size = {0, 0};
    igInputText("map name", map_name, sizeof(map_name), 0, 0, NULL);
    if (igButton("save", size)) {
    	if (save_map()) {
    	}
    }
    igSameLine(0, 5.0f);
    if (igButton("load", size)) {
    	if (load_map()) {

    	}
    }
    igSameLine(0, 5.0f);
    if (igButton("reset", size)) {
    	reset_map();
    }


    igSeparatorText("Sectors");
    LLNode *cur = NULL;
    while (LL_iter(&state.sectors, &cur)) {
	display_sector_dbg(cur);
    }
    igEnd();
}


ESector *create_empty_sector() {

    ESector *sect = calloc(1, sizeof(ESector));
    sect->walls = (LinkedList){NULL, NULL};
    sect->ceil = 5.0f;
    sect->floor = 0;
    sect->idx = sectorid_counter++;
    sect->num_walls = 0;
    sect->child_sector = -1;
    return sect;
}

void create_sector() {

    float xbound_hi, xbound_lo, ybound_hi, ybound_lo;
    xbound_hi = max(state.sector_select.end.x, state.sector_select.start.x);
    xbound_lo = min(state.sector_select.end.x, state.sector_select.start.x);
    ybound_hi = max(state.sector_select.end.y, state.sector_select.start.y);
    ybound_lo = min(state.sector_select.end.y, state.sector_select.start.y);

    ESector *sect = create_empty_sector();

    LLNode *cur = NULL;
    size_t num_walls = 0;
    while (LL_iter(&state.walls, &cur)) {
    	EWall *wall = cur->item;
    	if (inrange(wall->v1->x, xbound_lo, xbound_hi) &&
    	    inrange(wall->v1->y, ybound_lo, ybound_hi) &&
    	    inrange(wall->v2->x, xbound_lo, xbound_hi) &&
    	    inrange(wall->v2->y, ybound_lo, ybound_hi)){
    	    LL_push(&sect->walls, wall);
    	    num_walls++;
    	}
    }
    if (num_walls == 0) {
    	free(sect);
    	return;
    }
    sect->num_walls = num_walls;
    LL_push(&state.sectors, sect);
}



void remove_sector(LLNode *node) {
    ESector *sect = node->item;
    if (state.editing_sector == sect->idx) state.editing_sector = -1;
    LL_purge(&sect->walls);
    LL_remove(&state.sectors, node);
}


SDL_AppResult SDL_AppIterate(void *appstate) {
    nframes++;
    calc_fps();
    SDL_SetRenderDrawColor(renderer, bg_col.r, bg_col.g, bg_col.b, 255);
    SDL_RenderClear(renderer);
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    igNewFrame();

    draw_grid();

    if (state.point_to_delete) {
    	remove_point(state.point_to_delete);
    	state.point_to_delete = NULL;
    }
    if (state.sector_to_delete) {
    	remove_sector(state.sector_to_delete);
    	state.sector_to_delete = NULL;
    }

    // draw the pseudo lines/points when creating new ones
    float mx,my;
    SDL_GetMouseState(&mx, &my);
    if (state.flags.adding_new_point) {
    	mouse_to_world(&mx, &my);
    	if (state.flags.snapping_enabled) snap_world_pos(&mx, &my);
    	draw_circle(mx, my, point_col);
    }
    else if (state.adding_wall.active) {
    	Point line = {mx, my};
    	Point *line_end = &line;
    	if (!(state.flags.snapping_enabled && find_nearest_point_in_range(mx, my, &line_end))) {
	    mouse_to_world(&line_end->x, &line_end->y);
    	}
    	draw_line(*state.adding_wall.start, *line_end, wall_col);
    } else if (state.player.creating) {
    	mouse_to_world(&mx, &my);
    	if (state.flags.snapping_enabled) snap_world_pos(&mx, &my);
    	draw_circle(mx, my, player_col);
    }


    // get the current sector we are editing
    ESector *sect = NULL;
    LLNode *cur = NULL;
    while (LL_iter(&state.sectors, &cur)) {
    	ESector *s = cur->item;
    	if (s->idx == state.editing_sector) {
    	    sect = s;
    	    break;
    	}
    }

    // draw walls
    cur = NULL;
    while (LL_iter(&state.walls, &cur)){
    	EWall *w = (EWall *)cur->item;
    	Colour col = wall_col;
	// check if wall is in current sector being editied
	if (sect != NULL) {
	    LLNode *s_cur = NULL;
	    while (LL_iter(&sect->walls, &s_cur)) {
	    	EWall *s_wall = s_cur->item;
	    	if (s_wall == w) {
	    	    col = w->is_portal ? portal_col : editing_col;
	    	    break;
	    	}
	    }
	}
	if (wall_is_under_mouse(*w, mx, my)) col=hover_col;
    	draw_line(*w->v1, *w->v2, col);
    	if (w->show_dbg_window) {
    	    display_wall_dbg(cur);
    	}
    }

    // draw points
    SDL_GetMouseState(&mx, &my);
    cur = NULL;
    while (LL_iter(&state.points, &cur)) {
    	//printf("drawing %d, %f, %f\n", idx, points[idx].x, points[idx].y);
    	Colour col = point_col;
    	Point *p = (Point *)cur->item;
    	if (point_is_under_mouse(*p, mx, my)) col=hover_col;
	draw_circle(p->x, p->y, col);
	if (p->show_dbg_window) {
	    display_point_dbg(cur);
	}

    }

    // draw player
    const float view_direction_len = point_radius*3;
    if (state.player.entity.pos.x != FLT_MAX && state.player.entity.pos.y != FLT_MAX) {
	Point look_direction = {
	    .x = state.player.entity.pos.x + (view_direction_len * state.player.entity.camera.yawcos),
	    .y = state.player.entity.pos.y + (view_direction_len * state.player.entity.camera.yawsin),
	};
	Colour col = player_col;
	if (player_under_mouse(mx, my)) col=hover_col;
	Point ppoint = {state.player.entity.pos.x, state.player.entity.pos.y};
	draw_line(ppoint, look_direction, wall_col);
	draw_circle(state.player.entity.pos.x, state.player.entity.pos.y, col);
	if (state.player.show_dbg) display_player_dbg();
    }

    // draw sector selection box
    if (state.sector_select.active && state.sector_select.start.x != FLT_MAX && state.sector_select.start.y != FLT_MAX) {
    	mouse_to_world(&mx, &my);
    	Point tr = {mx, state.sector_select.start.y};
    	Point bl = {state.sector_select.start.x, my};
    	Point br = {mx, my};
    	draw_line(state.sector_select.start, tr, wall_col);
    	draw_line(state.sector_select.start, bl, wall_col);
    	draw_line(bl, br, wall_col);
    	draw_line(tr, br, wall_col);
    }

    display_editor_menu();

    if (show_demo) igShowDemoWindow(&show_demo);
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





void sort_and_order_walls(ESector *sect) {
    if (sect->num_walls <= 1) return;

    LinkedList ordered = {NULL, NULL};
    LinkedList *walls = &sect->walls;

    EWall *w_cur = walls->head->item;
    LL_push(&ordered, w_cur);

    for (int idx = 0; idx < sect->num_walls-1; idx++) {
    	// find a wall in the sector where one of the points match the v2 of current wall
    	LLNode *cur = NULL;
    	bool found = false;
    	while(LL_iter(walls, &cur)) {
    	    EWall *w = cur->item;

    	    if (w->id == w_cur->id) continue;

    	    // wall already in correct direction
    	    if (w->v1->id == w_cur->v2->id) {
		LL_push(&ordered, w);
		found = true;
		w_cur = w;
		break;
    	    } else
    	    // wall is inversed so must be flipped 
    	    if (w->v2->id == w_cur->v2->id) {
		Point *v1 = w->v1;
		w->v1 = w->v2;
		w->v2 = v1;
		LL_push(&ordered, w);
		found = true;
		w_cur = w;
		break;
    	    }
    	}
    	if (!found) {
    	    printf("sector doesnt form closed loop\n");
    	    return;
    	}

    }

    // order them clockwise
    float signed_area = 0;
    LLNode *cur = NULL;
    while (LL_iter(&sect->walls, &cur)) {
    	EWall *w = cur->item;
    	signed_area += (w->v2->x - w->v1->x) * (w->v2->y + w->v1->y);
    }

    // flip point order depending on if sector is inner or not
    cur = NULL;
    if (((signed_area > 0) && (sect->is_inner)) || ((signed_area <= 0) && (!sect->is_inner))) {
    	//printf("flipping: area:%f, is_inner:%d\n", signed_area, sect->is_inner);
    	while (LL_iter(&sect->walls, &cur)) {
    	    EWall *w = cur->item;
    	    Point *v1 = w->v1;
    	    w->v1 = w->v2;
    	    w->v2 = v1;
    	}
    }

    sect->walls = ordered;
}

void reset_map() {
    LLNode *cur = state.sectors.head;
    // remove all sectors
    while (cur != NULL) {
    	LLNode *next = cur->next;
    	ESector *sect = cur->item;
	LL_purge(&sect->walls);
    	free(cur);
    	cur = next;
    	state.sectors = (LinkedList){NULL, NULL};
    }

    // remove all walls
    LL_purge(&state.walls);

    // remove all points
    LL_purge(&state.points);

    // reset player
    state.player.entity.pos.x = FLT_MAX;
    state.player.entity.pos.y = FLT_MAX;

    sectorid_counter = 0;
    wallid_counter = 0;
    pointid_counter = 0;

};

bool load_map() {
    reset_map();
    struct stat st = {0};
    if (stat(save_dir, &st) == -1) {
	mkdir(save_dir, 0770);
    };
    if (strlen(map_name) == 0) {
    	printf("map name not defined\n");
    	return false;
    }
    char filename[strlen(save_dir) + strlen(map_name) + 4 + 1];
    snprintf(filename, sizeof(filename), "%s%s%s", save_dir, map_name, ".txt");
    FILE *fp = fopen(filename, "r");
    if (!fp) {
    	printf("no fp\n");
    	return false;
    }

    bool is_child = false;

    char line_buf[256], type[4], *cursor;
    while (fgets(line_buf, sizeof(line_buf), fp) != NULL) {
	cursor = line_buf;
	sscanf(line_buf, "%1s", type);
	if (line_buf[0] == '\n') {
	    continue;
	}
	switch (type[0]) {
	    // sector
	    case 'C':
	    	is_child = true;
	    case 'S': {
		ESector *sec = create_empty_sector();
		if (is_child) sec->is_inner = true;
		if (sscanf(line_buf + 1, "%lu%lu%d%f%f%s", &sec->idx, &sec->num_walls, &sec->child_sector, &sec->floor, &sec->ceil, sec->texture_name) != 6) {
		    SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Error reading %s: Incorrect sector layout", map_name);
		    return false;
		}
		// sec->ceil *= MAP_SCALE / 2.0f;
		// sec->floor *= MAP_SCALE / 2.0f;
		LL_push(&state.sectors, sec);

		// loop through all the sector's walls
		while (fgets(line_buf, sizeof(line_buf), fp)) {
		    if (line_buf[0] == '\n') {
			break;
		    }
		    Point v1, v2;
		    int is_portal;
		    char texture[256];
		    if (sscanf(line_buf, "%f%f%f%f%d%255s", 
			&v2.x, &v2.y,
			&v1.x, &v1.y,
			&is_portal,
			texture)
		    != 6) {
			SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Error reading %s: Incorrect wall layout", map_name);
		    	return false;
		    }
		    Point *p1 = add_point_to_world(v1.x, v1.y);
		    Point *p2 = add_point_to_world(v2.x, v2.y);
		    EWall *w = load_wall(p1, p2, is_portal != -1, texture);
		    //printf("added point p1 %d x:%f y:%f\n", p1->id, p1->x, p1->y);
		    //printf("added point p2 %d x:%f y:%f\n", p2->id, p2->x, p2->y);
		    //printf("added wall %d v1 x:%f y:%f  v2 x:%f y:%f\n", w->id, w->v1->x, w->v1->y, w->v2->x, w->v2->y);
		    LL_push(&sec->walls, w);
		}
		is_child = false;
		break;
	    }
	    
	    case 'P': {
		if (sscanf(line_buf + 1, "%f%f%f%f%f",
		    &state.player.entity.pos.x, 
		    &state.player.entity.pos.y,
		    &state.player.entity.pos.z,
		    &state.player.entity.camera.pitch,
		    &state.player.entity.camera.yaw
		) != 5) {
		    SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Error reading %s: Incorrect player layout", map_name);
		    return false;
		}

		state.player.entity.camera.yawsin = SDL_sinf(state.player.entity.camera.yaw);
		state.player.entity.camera.yawcos = SDL_cosf(state.player.entity.camera.yaw);
	    }
	
	}
    }
    fclose(fp);

    return true;

}

bool save_map() {
    struct stat st = {0};
    if (stat(save_dir, &st) == -1) {
	mkdir(save_dir, 0770);
    }
    if (strlen(map_name) == 0) {
    	printf("map name not defined\n");
    	return false;
    }

    char filename[strlen(save_dir) + strlen(map_name) + 4 + 1];
    snprintf(filename, sizeof(filename), "%s%s%s", save_dir, map_name, ".txt");
    FILE *fp = fopen(filename, "w");
    if (!fp) {
    	printf("no fp\n");
    	return false;
    }
    size_t num_sectors = 0;

    // get num headers to write init header, and reset the wall index so they are contiguous (required by map format)
    LLNode *cur = NULL;
    while (LL_iter(&state.sectors, &cur)) {
    	ESector *sect = cur->item;
    	sect->idx = num_sectors++;
    }

    if (num_sectors == 0) { 
    	printf("no sectors\n");
	fclose(fp);
    	return false;
    }

    // make sure player exists
    if (state.player.entity.pos.x == FLT_MAX || state.player.entity.pos.y == FLT_MAX){
    	printf("no player\n");
    	fclose(fp);
	return false;
    }

    fprintf(fp, "I %lu\n", num_sectors);

    // write player values
    fprintf(fp, "P %.3f %.3f %.3f %.3f %.3f %lu\n",
    	state.player.entity.pos.x,
    	state.player.entity.pos.y,
    	state.player.entity.pos.z,
    	state.player.entity.camera.pitch,
    	state.player.entity.camera.yaw,
    	state.player.entity.current_sector
    );

    // write each sector (this seems convoluted, maybe i should store extra sector info for portals during editing?)
    cur = NULL;
    while (LL_iter(&state.sectors, &cur)) {
    	ESector *sect = cur->item;
    	char sect_char = (sect->is_inner ? 'C' : 'S');
	const char *sect_texture_name = strlen(sect->texture_name) == 0 ? NO_TEXTURE : sect->texture_name;
	fprintf(fp, "%c %lu %lu %d %.3f %.3f %s\n", sect_char, sect->idx, sect->num_walls, sect->child_sector, sect->floor, sect->ceil,  sect_texture_name);
	sort_and_order_walls(sect);
	// write each wall in sector
	LLNode *w_cur = NULL;
	while(LL_iter(&sect->walls, &w_cur)) {
	    EWall *w = w_cur->item;
	    // check if wall is a portal, and find the connecting sector which also has this wall included
	    int portal_sector = -1;
	    if (w->is_portal) {
		LLNode *s_cur = NULL;
		while (LL_iter(&state.sectors, &s_cur)) {
		    ESector *sect_inner = s_cur->item;
		    LinkedList walls = sect_inner->walls;
		    LLNode *sw_cur = NULL;
		    while (LL_iter(&walls, &sw_cur)) {
		    	if (sw_cur->item == w && sect_inner->idx != sect->idx) {
		    	    portal_sector = sect_inner->idx;
		    	    break;
		    	}
		    }
		    if (portal_sector != -1) break;
		}
	    }
	    const char *texture_name = strlen(w->texture_name) == 0 ? NO_TEXTURE : w->texture_name;

	    fprintf(fp, "%.3f %.3f %.3f %.3f %d %s\n", 
	    	w->v1->x,
	    	w->v1->y,
	    	w->v2->x,
	    	w->v2->y,
	    	portal_sector,
	    	texture_name
	    );

	}

	fprintf(fp, "\n");
    }



    fclose(fp);
    return true;
}

