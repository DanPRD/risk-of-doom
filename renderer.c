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
#define T_WIDTH 1280
#define T_HEIGHT 720
#define HT_HEIGHT T_HEIGHT/2

// world texture size
#define WT_WIDTH 64
#define WT_HEIGHT 64

// screen size
#define S_WIDTH 1920
#define S_HEIGHT 1080

// fixed timestep for physics/world objects
#define TICK_RATE 64.0
#define DT 1.0 / TICK_RATE // delta time

// raycasting parameters
#define PLAYER_FOV PI / 3
#define WORLD_SIZE 16
#define SCREEN_DIST (T_WIDTH/2.0) / (SDL_tan(PLAYER_FOV / 2.0))
#define N_RAYS T_WIDTH
#define HN_RAYS N_RAYS / 2
#define MAX_DEPTH 20
#define DELTA_ANGLE PLAYER_FOV / N_RAYS
#define SCALE T_WIDTH / N_RAYS

// rendering colours
#define WALL_COL 0xEE1144FF
#define FLOOR_COL 0x222222FF

// player movement parameters
#define ACCELERATION 0.8
#define VEL_MAX 10
#define TURN_SPEED PI/4
#define VELOCITY 2

// texture buffer
Uint32 pixels[T_WIDTH * T_HEIGHT];

// block textures array
Uint32 textures[8][WT_WIDTH * WT_HEIGHT];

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

// raycasted world
const int world[WORLD_SIZE*WORLD_SIZE] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
    1, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 1,
    1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
    1, 0, 0, 0, 2, 2, 0, 0, 0, 0, 2, 2, 0, 0, 0, 1,
    1, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 1,
    1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
    1, 0, 0, 0, 0, 0, 0, 3, 3, 0, 0, 0, 0, 0, 0, 1,
    1, 0, 0, 0, 0, 0, 0, 3, 3, 0, 0, 0, 0, 0, 0, 1,
    1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
    1, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 1,
    1, 0, 0, 0, 2, 2, 0, 0, 0, 0, 2, 2, 0, 0, 0, 1,
    1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
    1, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 1,
    1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
};


typedef struct Vector3 {
    float x, y, z;
} Vector3;

// pitch = up/down, yaw=left/right
typedef struct Camera {
    float yaw, prev_yaw, pitch;
    float fov;

} Camera;

typedef struct Player {
   Vector3 pos, vel, prev_pos;
   Camera camera;
} Player;


Player player = {.pos = {.x = 5.0, .y = 2.0}, .vel = {.x = 0.0, .y= 0.0}, .camera = {.fov = PLAYER_FOV, .yaw=0.0}};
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


void cast_ray(Vector3 lerp_pos, float lerp_yaw) {

    float x = lerp_pos.x;
    float y = lerp_pos.y;
    float x_map = SDL_floor(lerp_pos.x);
    float y_map = SDL_floor(lerp_pos.y);
    float angle = lerp_yaw - player.camera.fov/2.0 + 0.0001;
    for (int ray=0; ray < T_WIDTH; ray++) {
	float sin_a = SDL_sin(angle);
	float cos_a = SDL_cos(angle);

	Vector3 texture_hor = {0}, texture_vert = {0};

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
	    int tile_x = SDL_floor(x_hor);
	    int tile_y = SDL_floor(y_hor);
	    int idx = tile_x + (tile_y*WORLD_SIZE);
	    if ((tile_x < 0 || tile_x >= WORLD_SIZE || tile_y < 0 || tile_y >= WORLD_SIZE) || (world[idx] != 0)) {
		texture_hor.x = tile_x;
		texture_hor.y = tile_y;
		break;
	    } else {
		x_hor += dx;
		y_hor += dy;
		depth_hor += delta_depth;
	    }
	}


	//vertical
	float x_vert;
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
	    int tile_x = SDL_floor(x_vert);
	    int tile_y = SDL_floor(y_vert);
	    int idx = tile_x + (tile_y*WORLD_SIZE);
	    if ((tile_x < 0 || tile_x >= WORLD_SIZE || tile_y < 0 || tile_y >= WORLD_SIZE) || (world[idx] != 0)) {
		texture_vert.x = tile_x;
		texture_vert.y = tile_y;
		break;
	    } else {
		x_vert += dx;
		y_vert += dy;
		depth_vert += delta_depth;
	    }
	}

	float depth, offset;
	Vector3 tex;

	if (depth_vert < depth_hor) {
	    depth = depth_vert;
	    tex = texture_vert;
	    y_vert -= SDL_floor(y_vert);
	    offset = cos_a > 0 ? y_vert : (1-y_vert);
	} else {
	    depth = depth_hor;
	    tex = texture_hor;
	    x_hor -= SDL_floor(x_hor);
	    offset = sin_a > 0 ? (1-x_hor) : x_hor;
	}
	tex.y = clamp(tex.y, 0, WORLD_SIZE-1);
	tex.x = clamp(tex.x, 0, WORLD_SIZE-1);
	int texture_idx = world[(int)(tex.x + tex.y*WORLD_SIZE)];

	int tex_x = min(max((int)(offset * WT_WIDTH), 0), WT_WIDTH-1);

	// remove fishbowl 
	depth *= SDL_cos(lerp_yaw - angle);

	float proj_height = SCREEN_DIST / (depth + 0.0001);



	int top = HT_HEIGHT - (int)proj_height / 2;
	int bottom = top + proj_height;
	int line_height = bottom - top;
	float step = (float)WT_HEIGHT / line_height;
	float tex_pos = (top < 0) ? -top * step : 0.0;



	for (int p_y = 0; p_y < T_HEIGHT; p_y++) {
	    int index = ray + (p_y * T_WIDTH);
	    if (p_y >= top && p_y <= bottom) {
		int tex_y = clamp((int)tex_pos, 0, WT_HEIGHT - 1);
		tex_pos += step;
		Uint32 colour = textures[texture_idx][tex_y * WT_WIDTH + tex_x];\
		Uint32 wall_colour = shade_colour(colour, 0xFF / (1 + SDL_powf(depth, 5.0) * 0.0001));
		pixels[index] = wall_colour;
	    } else if (p_y >= top){
		pixels[index] = FLOOR_COL;
	    } else {
		pixels[index] = 0x00000000;
	    }

	}


	//printf("\n\nH: %f\nX:%f\nY:%f\nYAW:%f\n", proj_height, lerp_pos.x, lerp_pos.y, lerp_yaw);


	angle += DELTA_ANGLE;

    }

}

Uint32 shade_colour(Uint32 base, float intensity) {
    float t = intensity / 255.0f;
    Uint32 r = (Uint32)(((base >> 24) & 0xFF) * t);
    Uint32 g = (Uint32)(((base >> 16) & 0xFF) * t);
    Uint32 b = (Uint32)(((base >>  8) & 0xFF) * t);
    return (r << 24) | (g << 16) | (b << 8) | 0xFF;
}

void update_game() {
    // update player position
    float cam_cos = SDL_cos(player.camera.yaw);
    float cam_sin = SDL_sin(player.camera.yaw);
    float dx = 0.0;
    float dy = 0.0;

    player.camera.prev_yaw = player.camera.yaw;
    player.prev_pos = player.pos;

    if (keyboard[SDL_SCANCODE_A]) {
	player.camera.yaw -= TURN_SPEED * DT;
    }

    if (keyboard[SDL_SCANCODE_D]) {
	player.camera.yaw += TURN_SPEED * DT;
    }

    if (keyboard[SDL_SCANCODE_W]) {
	dx += cam_cos;
	dy += cam_sin;
    }

    if (keyboard[SDL_SCANCODE_S]) {
	dx -= cam_cos;
	dy -= cam_sin;
    }

    player.pos.y = max(min(player.pos.y + (dy * VELOCITY * DT), WORLD_SIZE), 0);
    player.pos.x = max(min(player.pos.x + (dx * VELOCITY * DT), WORLD_SIZE), 0);
}


void render_game() {
    float alpha = (float)(time_elapsed / DT);
    void *tex_pixels;
    int pitch;

    Vector3 lerp_pos = {
	.x = player.prev_pos.x + (player.pos.x - player.prev_pos.x) * alpha,
	.y = player.prev_pos.y + (player.pos.y - player.prev_pos.y) * alpha,
    };
    float lerp_yaw = player.camera.prev_yaw + (player.camera.yaw - player.camera.prev_yaw) * alpha;


    render_sky(lerp_yaw);
    cast_ray(lerp_pos, lerp_yaw);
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


// taken from https://lodev.org/cgtutor/raycasting.html
void generate_textures() {
    for(int x = 0; x < WT_WIDTH; x++) {
	for(int y = 0; y < WT_HEIGHT; y++) {
	    int xorcolor = (x * 256 / WT_WIDTH) ^ (y * 256 / WT_HEIGHT);
	    //int xcolor = x * 256 / WT_WIDTH;
	    int ycolor = y * 256 / WT_HEIGHT;
	    int xycolor = y * 128 / WT_HEIGHT + x * 128 / WT_WIDTH;
	    textures[0][WT_WIDTH * y + x] = ((65536 * 254 * (x != y && x != WT_WIDTH - y)) << 8) | 0xFF; //flat red texture with black cross
	    textures[1][WT_WIDTH * y + x] = ((xycolor + 256 * xycolor + 65536 * xycolor) << 8 ) | 0xFF; //sloped greyscale
	    textures[2][WT_WIDTH * y + x] = ((256 * xycolor + 65536 * xycolor) << 8 ) | 0xFF; //sloped yellow gradient
	    textures[3][WT_WIDTH * y + x] = ((xorcolor + 256 * xorcolor + 65536 * xorcolor) << 8) | 0xFF; //xor greyscale
	    textures[4][WT_WIDTH * y + x] = ((256 * xorcolor) << 8) | 0xFF; //xor green
	    textures[5][WT_WIDTH * y + x] = ((65536 * 192 * (x % 16 && y % 16)) << 8) | 0xFF; //red bricks
	    textures[6][WT_WIDTH * y + x] = ((65536 * ycolor) << 8) | 0xFF; //red gradient
	    textures[7][WT_WIDTH * y + x] = ((128 + 256 * 128 + 65536 * 128) << 8)  | 0xFF; //flat grey texture
	}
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
    window = SDL_CreateWindow("Meow", S_WIDTH, S_HEIGHT, 0);
    renderer = SDL_CreateRenderer(window, NULL);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STREAMING, T_WIDTH, T_HEIGHT);
    fps_last = SDL_GetTicks();
    time_last = SDL_GetPerformanceCounter();
    keyboard = SDL_GetKeyboardState(NULL);
    generate_textures();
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

    nframes++;
    calc_fps();

    do_ticks();
    render_game();
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void *appstate, SDL_AppResult result) {

}
