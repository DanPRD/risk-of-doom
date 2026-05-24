#include <SDL3/SDL_log.h>
#include <SDL3/SDL_timer.h>
#include <errno.h>
#include <stddef.h>
#include <stdlib.h>
#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_image/SDL_image.h>
#include <stdio.h>
#include "renderer.h"

// maths utility
#define max(a, b) ({ __typeof__(a) _a = (a), _b = (b); _a > _b ? _a : _b; })
#define min(a, b) ({ __typeof__(a) _a = (a), _b = (b); _a < _b ? _a : _b; })
#define clamp(x, a, b) (((x) < (a)) ? (a) : (((x) > (b)) ? (b) : (x)))
#define PI SDL_PI_F

// texture size
#define T_WIDTH 640
#define T_HEIGHT 360

// screen size
#define S_WIDTH 1920
#define S_HEIGHT 1080

// fixed timestep for physics/world objects
#define TICK_RATE 64.0
#define DT 1.0 / TICK_RATE // delta time

// rendering colours
#define WALL_COL 0xEE1144FF
#define FLOOR_COL 0x222222FF

// texture buffer
Uint32 pixels[T_WIDTH * T_HEIGHT];


// player constants
#define HFOV 1.57f
#define VFOV 0.5f
#define EYE_HEIGHT (1.65f*4.0f)

// rendering constants
#define SECT_MAX_QUEUE 32

// sky texture & size
SDL_Texture *sky_tex = NULL;
float SKY_WIDTH = 0;
float SKY_HEIGHT = 0;
float SKY_VIEW_WIDTH = 0;

// fps counters
Uint64 fps_last = 0;
Uint32 nframes = 0;

// timestep counters
Uint64 time_last = 0;
double time_elapsed = 0.0;

// SDL rendering pointers
SDL_Window *window = NULL;
SDL_Renderer *renderer = NULL;
SDL_Texture *texture = NULL;


typedef struct Vec3 {
    float x, y, z;
} Vec3;

typedef struct Vec2 {
    float x,y;
} Vec2;

// pitch = up/down, yaw=left/right
typedef struct Camera {
    float yaw, prev_yaw, pitch, prev_pitch, yawsin, yawcos;
} Camera;

typedef struct Player {
   Vec3 pos, vel, prev_pos;
   Camera camera;
   size_t current_sector;
} Player;

typedef struct Wall {
    Vec2 v1;
    Vec2 v2;
    int portal;
} Wall;

typedef struct Sector {
    size_t idx, num_walls;
    float floor, ceil;
    Wall *walls;
} Sector;

typedef struct SectorStackItem {
    size_t sector_idx;
    float startx, endx;
} SectorStackItem;

typedef struct SectorStack {
    SectorStackItem items[SECT_MAX_QUEUE];
    int top;
} SectorStack;


Player player;
Sector *sectors = NULL;
size_t total_sectors;
const bool * keyboard = NULL;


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


Uint32 shade_colour(Uint32 base, float intensity) {
    float t = intensity / 255.0f;
    Uint32 r = (Uint32)(((base >> 24) & 0xFF) * t);
    Uint32 g = (Uint32)(((base >> 16) & 0xFF) * t);
    Uint32 b = (Uint32)(((base >>  8) & 0xFF) * t);
    return (r << 24) | (g << 16) | (b << 8) | 0xFF;
}


void move_player(float dx, float dy) {
    player.pos.x += dx;
    player.pos.y += dy;
}

void update_game() {

    float dx = player.camera.yawcos*0.2f;
    float dy = player.camera.yawsin*0.2f;
    //player.pos.z = max(player.pos.z -= 0.05f, 0);

    // move player
    if (keyboard[SDL_SCANCODE_W]) {
	move_player(dx, dy);
    }

    if (keyboard[SDL_SCANCODE_S]) {
	move_player(-dx, -dy);
    }

    if (keyboard[SDL_SCANCODE_A]) {
	move_player(dy, -dx);
    }

    if (keyboard[SDL_SCANCODE_D]) {
	move_player(-dy, dx);
    }

    if (keyboard[SDL_SCANCODE_LEFT]) {
	player.camera.yaw -= PI/90.0f;
    }


    if (keyboard[SDL_SCANCODE_RIGHT]) {
	player.camera.yaw += PI/90.0f;
    }

    if (keyboard[SDL_SCANCODE_UP]) {
	player.camera.pitch += PI/1.0f;
    }


    if (keyboard[SDL_SCANCODE_DOWN]) {
	player.camera.pitch -= PI/1.0f;
    }

    if (keyboard[SDL_SCANCODE_SPACE]) {
	player.pos.z += 1.0f;
    }

    player.camera.yawcos = SDL_cosf(player.camera.yaw);
    player.camera.yawsin = SDL_sinf(player.camera.yaw);

}


void vline(int x, int y_ceil, int y_floor, int colour) {
    for ( int y=y_ceil; y < y_floor; y++) {
	pixels[x + y*T_WIDTH] = colour;
    }
}


static inline int yaw_to_x(float angle)
{
    float plane = (T_WIDTH* 0.5f) / SDL_tanf(HFOV * 0.5f);

    float x = SDL_tanf(angle) * plane;

    return (int)(T_WIDTH* 0.5f + x);
}



// offset points by player position and move around player origin
Vec2 world_to_camera(Vec2 v) {
    Vec3 u = {v.x - player.pos.x, v.y - player.pos.y};
    return (Vec2){
	u.x * player.camera.yawsin - u.y * player.camera.yawcos,
	u.x * player.camera.yawcos + u.y * player.camera.yawsin,
    };
}


void render_sectors() {
    for (int i = 0; i < T_WIDTH * T_HEIGHT; i++) {
        pixels[i] = 0x00000000;
    }

    SectorStack stack = {
	.items = {},
	.top = 0
    };
    
    int rendered_sectors[total_sectors] = {};

    stack.items[0] = (SectorStackItem){
	    .sector_idx = player.current_sector,
	    .startx = 0,
	    .endx = T_WIDTH-1
    };


    float plane = (T_WIDTH * 0.5f) / SDL_tanf(HFOV * 0.5f); // focal length
    float near_y = 0.0001f;
    float player_z = 0.0f;
    float ceil_h = 1.0f;
    float floor_h = -1.0f;


    int ytop[T_WIDTH], ybottom[T_WIDTH];
    for (int i = 0; i < T_WIDTH; i++) {
        ytop[i]    = 0;
        ybottom[i] = T_HEIGHT - 1;
    }

    while (stack.top >= 0) {
	SectorStackItem item = stack.items[stack.top];
	Sector *sect = &sectors[item.sector_idx];
	stack.top--;
	if (rendered_sectors[sect->idx] == 1) {
	    printf("\n\n\nskipped sector %lu\n", sect->idx);
	    continue;
	}

	printf("\n\n\nRendering Sector %lu\n", sect->idx);
	rendered_sectors[sect->idx] = 1;


	for (int wall = 0; wall < sect->num_walls; wall++) {
	    Vec2 w1 = world_to_camera(sect->walls[wall].v1);
	    Vec2 w2 = world_to_camera(sect->walls[wall].v2);
	    //printf("w1: %f %f  w2: %f %f\n", w1.x, w1.y, w2.x, w2.y);

	    // walls are behind camera
	    if (w1.y < 0 && w2.y < 0) {
		printf("wall %d culled: behind camera\n", wall);
		continue;
	    }

	    if (w1.y <= 0 || w2.y <= 0) {
		// approximate point where the wall meets the screen edge
		float cam_isec = (near_y - w1.y) / (w2.y - w1.y);
		if (w1.y <= near_y) {
		    w1 = (Vec2) {w1.x + cam_isec * (w2.x - w1.x), near_y};
		} else {
		    w2 = (Vec2) {w1.x + cam_isec * (w2.x - w1.x), near_y};
		}
	    }

	    // perspective transformation
	    float xscale1 = (int)(T_WIDTH / 2.0f - (w1.x / w1.y) * plane);
	    float xscale2 = (int)(T_WIDTH / 2.0f - (w2.x / w2.y) * plane);

	    if ((xscale1 >= xscale2) || (xscale2 < 0 || xscale1 >= T_WIDTH)) {
		printf("wall %d culled: xscale1=%.0f xscale2=%.0f\n", wall, xscale1, xscale2);
		continue;
	    }

	    int x_start = (int)max(xscale1, item.startx);
	    int x_end = (int)min(xscale2, item.endx);

	    if (x_start > x_end) {
		printf("wall %d culled: x_start=%d x_end=%d\n", wall, x_start, x_end);
		continue;
	    }

	    printf("wall %d: xscale1=%.0f xscale2=%.0f item.startx=%.0f item.endx=%.0f x_start=%d x_end=%d\n", wall, xscale1, xscale2, item.startx, item.endx, x_start, x_end);

	    float z_w1 = 1.0f / w1.y;
	    float z_w2 = 1.0f / w2.y;
	    int portal_sector = sect->walls[wall].portal;

	    for (int x = x_start; x <= x_end; x++) {
		float t = (xscale1 == xscale2 ? 0.5f : (float)(x - xscale1) / (xscale2 - xscale1));
		float depth = 1.0f / (z_w1 + t * (z_w2 - z_w1));
		float yscale = plane / depth;

		int y_ceil = (int)(T_HEIGHT / 2.0f - (sect->ceil - EYE_HEIGHT) * yscale + player.camera.pitch);
		int y_floor = (int)(T_HEIGHT / 2.0f - (sect->floor - EYE_HEIGHT) * yscale + player.camera.pitch);
		
		y_ceil = clamp(y_ceil, ytop[x], ybottom[x]);
		y_floor = clamp(y_floor, ytop[x], ybottom[x]);

		float shade = clamp(200.0f - depth * 15.0f, 30.0f, 230.0f);

		// ceiling
		vline(x, ytop[x], y_ceil, shade_colour(0x000440ff, shade));

		// floor
		vline(x, y_floor, ybottom[x], FLOOR_COL);

		// wall
		vline(x, y_ceil, y_floor, shade_colour(WALL_COL, shade));
		
	    }
	
	    if (portal_sector >= 0 && stack.top < (SECT_MAX_QUEUE-1) && rendered_sectors[portal_sector] == 0) {
		printf("added sector: %d\n, startx:%d, endx:%d", sect->walls[wall].portal, x_start, x_end);
		    stack.items[++stack.top] = (SectorStackItem){
		    .sector_idx = sect->walls[wall].portal,
		    .startx = x_start,
		    .endx = x_end
		};
	    }

	}	


    }

}


void load_map(char *file_path) {
    errno = 0;
    FILE *fp = fopen(file_path, "r");
    if (!fp) {
	SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Failed to open %s: %s", file_path, strerror(errno));
	exit(1);
    }

    char line_buf[256], type[4], *cursor;
    size_t num_sectors = 0;
    while (fgets(line_buf, sizeof(line_buf), fp) != NULL) {
	cursor = line_buf;
	sscanf(line_buf, "%1s", type);
	if (line_buf[0] == '\n') {
	    continue;
	}
	switch (type[0]) {

	    // init header for number of sectors and more data in the future
	    case 'I': {
		char num_sectors[128], *end;
		sscanf(line_buf + 1, "%s", num_sectors);
		size_t n = (size_t)strtol(num_sectors, &end, 10);
		if (errno != 0) {
		    SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Error reading %s init header: %s",file_path, strerror(errno));
		}
		sectors = malloc(sizeof(Sector)*n);
		total_sectors = n;
		break;
	    }
	    
	    // sector
	    case 'S': {
		if (sectors == NULL) {
		    SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Error reading %s: Initialiser header not present", file_path);
		    exit(1);
		}
		Sector *sec = &sectors[num_sectors];
		if (sscanf(line_buf + 1, "%lu%lu%f%f", &sec->idx, &sec->num_walls, &sec->floor, &sec->ceil) != 4) {
		    SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Error reading %s: Incorrect sector layout", file_path);
		    exit(1);
		}
		sec->ceil *= 4;
		sec->floor *= 4;
		sec->walls = malloc(sec->num_walls*sizeof(Wall));
		size_t cur_wall = 0;

		// loop through all the sector's walls
		while (fgets(line_buf, sizeof(line_buf), fp)) {
		    if (line_buf[0] == '\n') {
			break;
		    }
		    Wall *wall = &sec->walls[cur_wall];
		    if (sscanf(line_buf, "%f%f%f%f%d", 
			&wall->v2.x, &wall->v2.y,   // swapped
			&wall->v1.x, &wall->v1.y,   // swapped
			&wall->portal)  
		    != 5) {
			SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Error reading %s: Incorrect wall layout", file_path);
			exit(1);
		    }
		    wall->v1.x *= 4;
		    wall->v1.y *= 4;
		    wall->v2.x *= 4;
		    wall->v2.y *= 4;
		    cur_wall += 1;
		}
		num_sectors += 1;
		break;
	    }
	    
	    case 'P': {
		if (sscanf(line_buf + 1, "%f%f%f%f%f%lu", &player.pos.x, &player.pos.y, &player.pos.z, &player.camera.pitch, &player.camera.yaw, &player.current_sector) != 6) {
		    SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Error reading %s: Incorrect player layout", file_path);
		    exit(1);
		}
	    }
	
	}
    }
    fclose(fp);


    printf("MAP LOADED\n");
    for (int sect = 0; sect < total_sectors; sect++) {
	printf("\n\nSector %d: %lu walls, floor=%f, ceil=%f\n", sect, sectors[sect].num_walls, sectors[sect].floor, sectors[sect].ceil);

	for (int wall = 0; wall < sectors[sect].num_walls; wall++) {
	    Wall *walls = &sectors[sect].walls[wall];
	    printf("    wall: %f %f %f %f\n", walls->v1.x, walls->v1.y, walls->v2.x, walls->v2.y);
	}
    }

}

void unload_map() {
    for(int s=0;s < total_sectors; s++) {
	free(sectors[s].walls);
    }

    free(sectors);
    sectors = NULL;
    total_sectors = 0;
}



void render_game() {
    float alpha = (float)(time_elapsed / DT);
    void *tex_pixels;
    int pitch;

    Vec3 lerp_pos = {
	.x = player.prev_pos.x + (player.pos.x - player.prev_pos.x) * alpha,
	.y = player.prev_pos.y + (player.pos.y - player.prev_pos.y) * alpha,
    };
    float lerp_yaw = player.camera.prev_yaw + (player.camera.yaw - player.camera.prev_yaw) * alpha;


    render_sky(lerp_yaw);
    render_sectors();
    SDL_LockTexture(texture, NULL, &tex_pixels, &pitch);
    for (int i=0, sp=0, dp=0; i < T_HEIGHT; i++, dp+=T_WIDTH, sp+=pitch) {
    	SDL_memcpy(tex_pixels+sp, pixels +dp, T_WIDTH*sizeof(Uint32));
    }
    SDL_UnlockTexture(texture);
    SDL_RenderTexture(renderer, texture, NULL, NULL);
    SDL_RenderPresent(renderer);
}

void render_sky(float lerp_yaw) {
    float yaw = SDL_fmod(lerp_yaw, 2.0f * PI);

    if (yaw < 0)
        yaw += 2.0f * PI;

    float sky_offset = (yaw / (2.0f * PI)) * SKY_WIDTH;

    SDL_FRect src = {
        sky_offset,
        0,
        min(SKY_VIEW_WIDTH, SKY_WIDTH - sky_offset),
        SKY_HEIGHT
    };

    SDL_FRect dst = {
        0,
        0,
        (src.w / SKY_VIEW_WIDTH) * S_WIDTH,
        S_HEIGHT / 2.0
    };

    SDL_RenderTexture(renderer, sky_tex, &src, &dst);

    // warping protection so must render duplicate texture
    if (src.w < SKY_VIEW_WIDTH) {

        SDL_FRect src_d = {
            0,
            0,
            SKY_VIEW_WIDTH - src.w,
            SKY_HEIGHT
        };

        SDL_FRect dst_d = {
            dst.w,
            0,
            S_WIDTH - dst.w,
            S_HEIGHT / 2.0
        };

        SDL_RenderTexture(renderer, sky_tex, &src_d, &dst_d);
    }
}

void generate_sky() {
    // load skybox image, taken from https://mekworx.the-powerhouse.net/meks-box-o-skies/
    sky_tex = IMG_LoadTexture(renderer, "resources/sky.png");
    if (sky_tex == NULL) { 
	SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Skybox texture unable to load: %s", SDL_GetError());
    } else {
	if (SDL_GetTextureSize(sky_tex, &SKY_WIDTH, &SKY_HEIGHT) == false) {
	    SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Unable to read size of skybox texture: %s", SDL_GetError());
	}
    }
    // preserves aspect ratio of the skybox image
    SKY_VIEW_WIDTH = SKY_HEIGHT * (S_WIDTH / (S_HEIGHT / 2.0));
}

SDL_AppResult SDL_AppInit(void **appstate, int argc, char **argv) {
    load_map("MAP.txt");
    window = SDL_CreateWindow("Meow", S_WIDTH, S_HEIGHT, 0);
    renderer = SDL_CreateRenderer(window, NULL);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STREAMING, T_WIDTH, T_HEIGHT);
    fps_last = SDL_GetTicks();
    time_last = SDL_GetPerformanceCounter();
    keyboard = SDL_GetKeyboardState(NULL);
    generate_sky();



    // keep pixel-perfect art so it doesnt appear blurry;
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    SDL_SetTextureScaleMode(sky_tex, SDL_SCALEMODE_NEAREST);
    return SDL_APP_CONTINUE;

}

SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *event) {

    if ((event->type == SDL_EVENT_KEY_DOWN && event->key.scancode == SDL_SCANCODE_ESCAPE) ||
        event->type == SDL_EVENT_QUIT) {
        return SDL_APP_SUCCESS;
    }
    return SDL_APP_CONTINUE;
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
    SDL_RenderClear(renderer);
    printf("---------------");

    nframes++;
    calc_fps();

    do_ticks();
    render_game();
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void *appstate, SDL_AppResult result) {

}
