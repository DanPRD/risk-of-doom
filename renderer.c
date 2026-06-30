#include <SDL3/SDL_log.h>
#include <SDL3/SDL_timer.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>

#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_image/SDL_image.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "renderer.h"
#include "entities.h"
#include "maths.h"
#include "hash.h"

int VERBOSE_LOGS = 1;

// texture size
#define T_WIDTH 640
#define T_HEIGHT 360

// screen size
#define S_WIDTH 1280
#define S_HEIGHT 720

// fixed timestep for physics/world objects
#define TICK_RATE 128.0
#define DT 1.0 / TICK_RATE // delta timerenderer

// rendering colours
#define WALL_COL 0xEE1144FF
#define FLOOR_COL 0x222222FF
#define CEIL_COL 0x000440ff

// texture buffer
Uint32 pixels[T_WIDTH * T_HEIGHT];

// player constants
#define HFOV 1.57f
#define VFOV 0.5f
#define MOVE_SPEED 4.0f
#define HLOOK_SPEED (4.0f)
#define VLOOK_SPEED (200.0f*HLOOK_SPEED*(1.0f/360.0f)*T_HEIGHT)
#define PITCH_MAX (1.1f*T_HEIGHT)
#define STAND_HEIGHT 1.5f
#define CROUCH_HEIGHT 1.0f
#define HEAD_HEIGHT 0.3f
#define GRAVITY 9.8f
#define ACCELERATION 4.0f

// rendering constants
#define MAP_SCALE 5.0f
#define NEARZ 0.0001f
#define FARZ 128.0f
const char NO_TEXTURE[] = "./resources/missing.png";
#define FLCL_TEX_SCALE 256.0f
#define WALL_TEXTURE_SCALE 7.5f
#define COL_SHADING_SCALE 0.8f

// 2D rendering constants
#define FONT_SIZE 24.0f
#define BORDER_SIZE 4.0f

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
TTF_TextEngine *ttf_engine = NULL;
TTF_Font *ttf_font = NULL;

Player player;
Player lerp_player; // used for rendering independant of tick rate
Sector *sectors = NULL;
size_t total_sectors;
Sector always_render = {0};
const bool * keyboard = NULL;
HashMap textures = {0};


void debug_print_player(const Player *p) {
    printf(
        "\n"
        "Player {\n"
        "  pos         = { x: %.3f, y: %.3f, z: %.3f }\n"
        "  prev_pos    = { x: %.3f, y: %.3f, z: %.3f }\n"
        "  sector      = %zu\n"
        "\n"
        "  camera {\n"
        "    yaw        = %f\n"
        "    pitch      = %f\n"
        "    yawsin     = %f\n"
        "    yawcos     = %f\n"
        "    prev_yaw   = %f\n"
        "    prev_pitch = %f\n"
        "  }\n"
        "}\n",

        p->pos.x, p->pos.y, p->pos.z,
        p->prev_pos.x, p->prev_pos.y, p->prev_pos.z,
        p->current_sector,

        p->camera.yaw,
        p->camera.pitch,
        p->camera.yawsin,
        p->camera.yawcos,
        p->camera.prev_yaw,
        p->camera.prev_pitch
    );
} 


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

/* bool intersect(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4) {
     float t = (
	((x1-x3)*(y3-y4) - (y1-y3)*(x3-x4)) /
	((x1-x2)*(y3-y4) - (y1-y2)*(x3-x4))
    );

    float u = (
	((x1-x2)*(y1-y3) - (y1-y2)*(x1-x3)) /
	((x1-x2)*(y3-y4) - (y1-y2)*(x3-x4))
    );

    return ( u >= 0 && u <= 1 && t >= 0 && t <= 1);

}  */

void move_player(float dx, float dy) {
    float x = player.pos.x, y = player.pos.y;
    Sector * sect = &sectors[player.current_sector];
    // i tried line segment intersecting to see if the player crossed a portal from the dx,dy line vector movement but this produced frames where the portal is culled, whilst the sector behind it is also culled :(
/*      for (int idx = 0; idx < sect->num_walls; idx++) {
	Wall *wall = &sect->walls[idx];
	if (wall->portal >= 0) {
	    if (intersect(wall->v1.x, wall->v1.y, wall->v2.x, wall->v2.y, x, y, x+dx, y+dy)) {

		player.current_sector = wall->portal;
	    }
	}
    }  */

    //using this method instead from  https://bisqwit.iki.fi/jutut/kuvat/programming_examples/portalrendering/prender.c instead (thanks bisqwit), and built upon
   for (int idx = 0; idx < sect->num_walls; idx++) {
	Wall *wall = &sect->walls[idx];
	if (PointSide(x+dx, y+dy, wall->v1.x, wall->v1.y, wall->v2.x, wall->v2.y) > 0) {
	    if (wall->portal >= 0) {
		player.current_sector = wall->portal;
		break;
	    } else {
	    	// vector projection (sliding along wall)
	    	// float wdx = wall->v2.x - wall->v1.x, wdy = wall->v2.y - wall->v1.y;
	    	// float dp = dx*wdx + dy*wdy;
	    	// float sq = wdx*wdx + wdy*wdy;
	    	// dx = wdx * dp / sq;
	    	// dy = wdy * dp / sq;
	    }
	}
    }
    player.prev_pos.x = x;
    player.prev_pos.y = y;
    player.pos.x += dx;
    player.pos.y += dy;

}


// BFS method - can use if current one fails in random edge case i havent seen yet
/* void update_sector() {
    // check if still in current sector
    Sector *sect = &sectors[player.current_sector];
    bool inside = true;
    for (int i = 0; i < sect->num_walls; i++) {
        Wall *w = &sect->walls[i];
        float side = ((player.pos.x - w->v1.x) * (w->v2.y - w->v1.y))
                   - ((player.pos.y - w->v1.y) * (w->v2.x - w->v1.x));
        if (side > 0) { inside = false; break; }
    }
    if (inside) return;
    int checked_sectors[total_sectors];

    // BFS through portals to find correct sector
    int queue[32] = { (int)player.current_sector };
    int head = 0, tail = 1;
    while (head != tail) {
        int id = queue[head++ % 32];
	printf("checking %d", id);

	if (checked_sectors[id] == 1) {
	    continue;
	}
	checked_sectors[id] = 1;
        Sector *s = &sectors[id];
        bool in = true;
        for (int i = 0; i < s->num_walls; i++) {
            Wall *w = &s->walls[i];
            float side = ((player.pos.x - w->v1.x) * (w->v2.y - w->v1.y))
                       - ((player.pos.y - w->v1.y) * (w->v2.x - w->v1.x));
            if (side > 0) { in = false; break; }
        }

        if (in) { player.current_sector = id; return; }
        for (int i = 0; i < s->num_walls; i++) {
            if (s->walls[i].portal >= 0)
                queue[tail++ % 32] = s->walls[i].portal;
        }
    }
} */

void update_game() {
    float dx = player.camera.yawcos * MOVE_SPEED * DT;
    float dy = player.camera.yawsin * MOVE_SPEED * DT;
    //player.pos.z = max(player.pos.z -= 0.05f, 0);
    player.camera.prev_yaw = player.camera.yaw;
    player.camera.prev_pitch = player.camera.pitch;
    player.prev_pos = player.pos;

    float leg_height = keyboard[SDL_SCANCODE_LSHIFT] ? CROUCH_HEIGHT : STAND_HEIGHT;
    player.pos.z = clamp(player.pos.z + (player.velocity.z * DT), sectors[player.current_sector].floor + leg_height, sectors[player.current_sector].ceil - HEAD_HEIGHT);
    player.velocity.z -= GRAVITY * DT;

    float mousedx, mousedy;
    SDL_GetRelativeMouseState(&mousedx, &mousedy);
    player.camera.yaw += mousedx/30.0f * HLOOK_SPEED * DT;
    player.camera.pitch += mousedy/30.0f * VLOOK_SPEED * DT;

    player.camera.pitch = clamp(player.camera.pitch, -PITCH_MAX, PITCH_MAX);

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

    if (keyboard[SDL_SCANCODE_SPACE]) {
	if (player.pos.z == (sectors[player.current_sector].floor + leg_height)) player.velocity.z = ACCELERATION;
    }

    if (keyboard[SDL_SCANCODE_LSHIFT]) {
    	if (player.pos.z == (sectors[player.current_sector].floor + leg_height)) player.velocity.z = -ACCELERATION;
    }

    player.camera.prev_yawsin = player.camera.yawsin;
    player.camera.prev_yawcos = player.camera.yawcos;
    player.camera.yawcos = SDL_cosf(player.camera.yaw);
    player.camera.yawsin = SDL_sinf(player.camera.yaw);

}


void vline(int x, int y_ceil, int y_floor, int colour) {
    for ( int y=y_ceil; y < y_floor; y++) {
	pixels[x + y*T_WIDTH] = colour;
    }
}

void texline(int x, int y_ceil, int y_floor, SDL_Surface *surface, int xtex, float ytex, float ystep, float intensity) {
    Uint32 *tex_pixels = surface->pixels;
    for (int y=y_ceil; y < y_floor; y++) {
    	int pixelcol = shade_colour(tex_pixels[xtex + (int)ytex*surface->w], intensity);
	pixels[x + y*T_WIDTH] = pixelcol;
	ytex = ytex + ystep;
	if (ytex >= surface->h) {
	    ytex -= surface->h;
	}
    }
}

void texpixel(int x, int y, SDL_Surface *surface, int xtex, int ytex, float intensity) {
    Uint32 *tex_pixels = surface->pixels;
    int pixelcol = shade_colour(tex_pixels[xtex + ytex*surface->w], intensity);
    pixels[x + y*T_WIDTH] = pixelcol;
}

static inline int yaw_to_x(float angle)
{
    float plane = (T_WIDTH* 0.5f) / SDL_tanf(HFOV * 0.5f);

    float x = SDL_tanf(angle) * plane;

    return (int)(T_WIDTH* 0.5f + x);
}


Vec2 intersect_segs(Vec2 a0, Vec2 a1, Vec2 b0, Vec2 b1) {
    const float d =
        ((a0.x - a1.x) * (b0.y - b1.y))
            - ((a0.y - a1.y) * (b0.x - b1.x));

    if (SDL_fabsf(d) < 0.000001f) { return (Vec2) { NAN, NAN }; }

    const float
        t = (((a0.x - b0.x) * (b0.y - b1.y))
                - ((a0.y - b0.y) * (b0.x - b1.x))) / d,
        u = (((a0.x - b0.x) * (a0.y - a1.y))
                - ((a0.y - b0.y) * (a0.x - a1.x))) / d;
    return (t >= 0 && t <= 1 && u >= 0 && u <= 1) ?
        ((Vec2) {
            a0.x + (t * (a1.x - a0.x)),
            a0.y + (t * (a1.y - a0.y)) })
        : ((Vec2) { NAN, NAN });
}



// offset points by player position and move around player origin
Vec2 world_to_camera(Vec2 v) {
    Vec3 u = {v.x - lerp_player.pos.x, v.y - lerp_player.pos.y};
    return (Vec2){
	u.x * lerp_player.camera.yawsin - u.y * lerp_player.camera.yawcos,
	u.x * lerp_player.camera.yawcos + u.y * lerp_player.camera.yawsin,
    };
}

float normalize_angle(float angle) {
    return angle - (TAU * SDL_floor((angle + PI) / TAU));
}


int scr_angle_to_x(float angle) {
    return ((int) (T_WIDTH / 2)) * (1.0f - SDL_tan(( (angle + (HFOV / 2.0f)) / HFOV) * (PI/2.0f) - (PI/4.0f) ));
}

Vec2 rotate(Vec2 v, float a) {
    return (Vec2){
    	(v.x * SDL_cos(a)) - (v.y * SDL_sin(a)),
    	(v.x * SDL_sin(a)) + (v.y * SDL_cos(a))
    };
}


// use for 2D rendering of the GUI, not 2.5D rendering! (becuase this pre-transforms it for direct SDL renderer drawing onto the screen texture, not the smaller pixel texture)
bool world3_to_scr(Vec3 v, Vec2 *dst) {
    Vec2 wc = world_to_camera(*(Vec2 *)&v);
    float angle = normalize_angle(SDL_atan2(wc.y, wc.x) - (PI/2.0f));

    if (wc.y < NEARZ) {
    	return false;
    }

    int sx = scr_angle_to_x(angle);

    float sy = ifnan((VFOV * T_HEIGHT) / wc.y, 1e10);
    int rsy = ((T_HEIGHT / 2) + (int) ((v.z - lerp_player.pos.z) * sy)) + (int)lerp_player.camera.pitch;
    rsy = T_HEIGHT - rsy;
    sx = T_WIDTH - sx;
    rsy *= S_HEIGHT/ T_HEIGHT;
    sx *= S_WIDTH / T_WIDTH;

    *dst = (Vec2){
	sx,
	rsy
    };

    return true;
}


static int count = 0;

// core angle-based rendering engine based on code from jdh
void render_sectors() {

    Vec2
    zdl = rotate(((Vec2) { 0.0f, 1.0f }), +(HFOV / 2.0f)),
    zdr = rotate(((Vec2) { 0.0f, 1.0f }), -(HFOV / 2.0f)),
    znl = (Vec2) { zdl.x * NEARZ, zdl.y * NEARZ },
    znr = (Vec2) { zdr.x * NEARZ, zdr.y * NEARZ },
    zfl = (Vec2) { zdl.x * FARZ, zdl.y * FARZ },
    zfr = (Vec2) { zdr.x * FARZ, zdr.y * FARZ };

    count += 1;
    if (count % 50 == 0 && VERBOSE_LOGS) {
	SDL_SetLogPriorities(SDL_LOG_PRIORITY_DEBUG);
	printf("player x: %f y: %f\n", player.pos.x, player.pos.y);
    } else {
    	SDL_SetLogPriorities(SDL_LOG_PRIORITY_ERROR);
    }


    //debug_print_player(&player);
    //debug_print_player(&lerp_player);

    SectorStack stack = {
	.items = {},
	.top = 0
    };
    
    int rendered_sectors[total_sectors] = {};

    stack.items[0] = (SectorStackItem){
	    .sector_idx = lerp_player.current_sector,
	    .startx = 0,
	    .endx = T_WIDTH-1
    };


    float plane = (T_WIDTH * 0.5f) / SDL_tanf(HFOV * 0.5f); // focal length
    float near_y = 0.0001f;


    int ytop[T_WIDTH], ybottom[T_WIDTH];
    for (int i = 0; i < T_WIDTH; i++) {
        ytop[i]    = 0;
        ybottom[i] = T_HEIGHT;
    }
    SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "\n\n----------------------------\nCurrent Sector: %lu \nlerp  sector: %lu", player.current_sector, lerp_player.current_sector);

    while (stack.top >= 0) {
	SectorStackItem item = stack.items[stack.top];
	Sector *sect = &sectors[item.sector_idx];
	stack.top--;


	// add any child sectors first so they are rendered last, and no overlapping
	if (sect->inner_sector != -1) {
	    stack.items[++stack.top] = (SectorStackItem){
		.sector_idx = sect->inner_sector,
		.startx = item.startx,
		.endx = item.endx
	    };
	}

	int old_ytop[T_WIDTH];
	int old_ybottom[T_WIDTH];
	// reset y bounds so they arent clipped by portals
	if (sect->is_inner) {
    	    for (int i = 0; i < T_WIDTH; i++) {
    	    	old_ytop[i] = ytop[i];
    	    	old_ybottom[i] = ybottom[i];
    	    	ytop[i]    = 0;
    	    	ybottom[i] = T_HEIGHT;
    	    }
	}


	if (rendered_sectors[sect->idx]) {
	    SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "\n\n\nskipped sector %lu\n", sect->idx);
	    continue;
	}


	SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "\nRendering sector %lu\n", sect->idx);
	rendered_sectors[sect->idx] = 1;

	Texture *sect_text = NULL;
	HM_get(&textures, sect->texture, (void **)&sect_text);

	for (int wall = 0; wall < sect->num_walls; wall++) {

	    //SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "WALL %d\n", wall);
	    Wall w = sect->walls[wall];
	    Vec2 w1 = world_to_camera(w.v1);
	    Vec2 w2 = world_to_camera(w.v2);
	    int portal_sector = w.portal;
	    //SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "w1: %f %f  w2: %f %f\n", w1.x, w1.y, w2.x, w2.y);


	    // clipped positions
    	    Vec2 c1 = w1;
    	    Vec2 c2 = w2;


	    // walls are behind camera
	    if (c1.y < 0 && c2.y < 0) {
		SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "wall %d culled: behind camera\n", wall);
		continue;
	    }

	    // angle clip against view frustum
	    float a1 = normalize_angle(SDL_atan2(c1.y, c1.x) - (PI/2.0f));
	    float a2 = normalize_angle(SDL_atan2(c2.y, c2.x) - (PI/2.0f));


	    if (c1.y < NEARZ || c2.y < NEARZ || a1 > +(HFOV/2.0f) || a2 < -(HFOV/2.0f)) {
	    	Vec2 il = intersect_segs(c1, c2, znl, zfl);
	    	Vec2 ir = intersect_segs(c1, c2, znr, zfr);

	    	if (!isnan(il.x)) {
	    	    c1 = il;
		    a1 = normalize_angle(SDL_atan2(c1.y, c1.x) - (PI/2.0f));
	    	}

	    	if (!isnan(ir.x)) {
	    	    c2 = ir;
		    a2 = normalize_angle(SDL_atan2(c2.y, c2.x) - (PI/2.0f));
	    	}
	    }

	    if (a1 < a2) {
		SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "wall %d culled: a1 less than a2,  a1:%f  a2:%f\n", wall, a1, a2);
	    	continue;
	    }

	    if ( (a1 < - (HFOV/2) && a2 < -(HFOV/2))  ||  (a1 > +(HFOV/2) && a2 > +(HFOV/2)) ) {
		SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "wall %d culled: a1 or a2  not in HFOV range a1:%f  a2:%f\n", wall, a1, a2);
	    	continue;
	    }


	    // true x scale before portals
	    int txs1 = scr_angle_to_x(a1);
	    int txs2 = scr_angle_to_x(a2);
	    SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "txs1: %d, txs2: %d\n", txs1, txs2);

	    if (txs1 > item.endx) {
	    	SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "wall %d culled: txs1 > item.endx txs1:%d  endx:%f\n", wall, txs1, item.endx);
	    	continue;
	    };

	    if (txs2 < item.startx) {
	    	SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "wall %d culled: txs2 < item.startx txs1:%d  startx:%f\n", wall, txs2, item.startx);
	    	continue;
	    }


    	    float wallshade = 16.0f * (SDL_sin(SDL_atan2f(w.v2.x - w.v1.x, w.v2.y - w.v1.y)) + 1.0f);

    	    int startx = clamp(txs1, item.startx, item.endx);
    	    int endx = clamp(txs2, item.startx, item.endx);


    	    float z_floor = sect->floor;
    	    float z_ceil = sect->ceil;
    	    float nz_floor = portal_sector >= 0 ? sectors[portal_sector].floor : 0;
    	    float nz_ceil = portal_sector >= 0 ? sectors[portal_sector].ceil : 0;

    	    float sy1 = ifnan((VFOV * T_HEIGHT) / c1.y, 1e10);
    	    float sy2 = ifnan((VFOV * T_HEIGHT) / c2.y, 1e10);

    	    int
    	    yf0  = (T_HEIGHT / 2) + (int) (( z_floor - lerp_player.pos.z) * sy1),
    	    yc0  = (T_HEIGHT / 2) + (int) (( z_ceil  - lerp_player.pos.z) * sy1),
    	    yf1  = (T_HEIGHT / 2) + (int) (( z_floor - lerp_player.pos.z) * sy2),
    	    yc1  = (T_HEIGHT / 2) + (int) (( z_ceil  - lerp_player.pos.z) * sy2),
    	    nyf0 = (T_HEIGHT / 2) + (int) ((nz_floor - lerp_player.pos.z) * sy1),
    	    nyc0 = (T_HEIGHT / 2) + (int) ((nz_ceil  - lerp_player.pos.z) * sy1),
    	    nyf1 = (T_HEIGHT / 2) + (int) ((nz_floor - lerp_player.pos.z) * sy2),
    	    nyc1 = (T_HEIGHT / 2) + (int) ((nz_ceil  - lerp_player.pos.z) * sy2),
    	    txd = txs2 - txs1,
    	    yfd = yf1 - yf0,
    	    ycd = yc1 - yc0,
    	    nyfd = nyf1 - nyf0,
    	    nycd = nyc1 - nyc0;


	    Texture *text = NULL;
	    HM_get(&textures, w.texture, (void **)&text);


	    // texture information 
            float z1 = c1.y;
    	    float z2 = c2.y;

    	    float wall_dx = w2.x - w1.x;
    	    float wall_dy = w2.y - w1.y;

    	    float wall_len = SDL_sqrtf(wall_dx*wall_dx + wall_dy*wall_dy);

    	    float clip1_len =
    	    	SDL_sqrtf(
            	    (c1.x - w1.x)*(c1.x - w1.x) +
            	    (c1.y - w1.y)*(c1.y - w1.y));

    	    float clip2_len =
    	    	SDL_sqrtf(
            	    (c2.x - w1.x)*(c2.x - w1.x) +
            	    (c2.y - w1.y)*(c2.y - w1.y));

    	    float u1 = (clip1_len / WALL_TEXTURE_SCALE) * (text->width - 1);
    	    float u2 = (clip2_len / WALL_TEXTURE_SCALE) * (text->width - 1);


	    // loop over each X line in the wall
            for (int x = startx; x <= endx; x++) {
            	float shade = x == startx || x == endx ? 192 : (255 - wallshade);

            	float xp = ifnan((x-txs1) / (float)txd, 0);
    	    	int
    	    	true_sector_floor= (int) (xp * yfd) + yf0 + lerp_player.camera.pitch,
    	    	true_sector_ceil = (int) (xp * ycd) + yc0 + lerp_player.camera.pitch,
    	    	sector_floor = clamp(true_sector_floor, ytop[x], ybottom[x]),
    	    	sector_ceil = clamp(true_sector_ceil, ytop[x], ybottom[x]);

		// floor
                if (sector_floor > ytop[x] && !sect->is_inner) {
    	    	    int horizon = T_HEIGHT / 2.0f + lerp_player.camera.pitch;

    	    	    float forward_x = -lerp_player.camera.yawcos;
    	    	    float forward_y = -lerp_player.camera.yawsin;

    	    	    float right_x = forward_y;
    	    	    float right_y = -forward_x;

    	    	    float screen_x = (2.0f * x / (float)T_WIDTH - 1.0f);

    	    	    float row = (sect->floor - lerp_player.pos.z) * VFOV * T_HEIGHT;

                    for (size_t y = ytop[x]; y < sector_floor; y++) {
            	    	float dy = (horizon - y);

            	    	float row_distance = row / dy;
            	    	float intensity = clamp((255.0f - (-row_distance * 8.0f * COL_SHADING_SCALE)), 0.0f, 255.0f);

            	    	float worldx = lerp_player.pos.x + forward_x * row_distance + right_x * (screen_x * row_distance);

            	    	float worldy = lerp_player.pos.y + forward_y * row_distance + right_y * (screen_x * row_distance);

            	    	int tx = ((int)(worldx * FLCL_TEX_SCALE)) & 511;
            	    	int ty = ((int)(worldy * FLCL_TEX_SCALE)) & 511;

            	    	texpixel(x, y, sect_text->surface, tx, ty, intensity);
                    }
                }

                // ceiling
                if (sector_ceil < ybottom[x] && !sect->is_inner) {
    	    	    int horizon = T_HEIGHT / 2.0f + lerp_player.camera.pitch;

    	    	    float forward_x = -lerp_player.camera.yawcos;
    	    	    float forward_y = -lerp_player.camera.yawsin;

    	    	    float right_x = forward_y;
    	    	    float right_y = -forward_x;

    	    	    float screen_x = (2.0f * x / (float)T_WIDTH - 1.0f);

    	    	    float row = (lerp_player.pos.z - sect->ceil) * VFOV * T_HEIGHT;

                    for (size_t y = sector_ceil; y < ybottom[x]; y++) {
            	    	float dy = (y - horizon);

            	    	float row_distance = row / dy;
            	    	float intensity = clamp((255.0f - (-row_distance * 8.0f * COL_SHADING_SCALE)), 0.0f, 255.0f);
			float worldx = lerp_player.pos.x + forward_x * row_distance + right_x * (screen_x * row_distance);

            	    	float worldy = lerp_player.pos.y + forward_y * row_distance + right_y * (screen_x * row_distance);

            	    	int tx = ((int)(worldx * FLCL_TEX_SCALE)) & 511;
            	    	int ty = ((int)(worldy * FLCL_TEX_SCALE)) & 511;

            	    	texpixel(x, y, sect_text->surface, tx, ty, intensity);
                    }
                }


                float invz = (1.0f / z1) + xp * ((1.0f / z2) - (1.0f / z1));
                float intensity = clamp((invz*(8.0f/COL_SHADING_SCALE) * 255.0f), 0.0f, 255.0f);
    	    	float u_over_z =
    	    	    u1 * (1.0f / z1) +
    	    	    xp * (
            	    	u2 * (1.0f / z2)
      	      	      - u1 * (1.0f / z1)
    	    	    );
    	    	float u = u_over_z / invz;
    	    	int xtex = ((int)u) & (text->width - 1);


		float tex_ystep = ((sect->ceil - sect->floor) * (float)text->height /  WALL_TEXTURE_SCALE) / (true_sector_ceil - true_sector_floor);

                if (portal_sector >= 0) {
		    int
    	    	    true_portal_floor = (int) (xp * nyfd) + nyf0 + lerp_player.camera.pitch,
    	    	    true_portal_ceil = (int) (xp * nycd) + nyc0 + lerp_player.camera.pitch,
    	    	    portal_floor = clamp(true_portal_floor, ytop[x], ybottom[x]),
    	    	    portal_ceil = clamp(true_portal_ceil, ytop[x], ybottom[x]);

    	    	    float t = (float)(portal_ceil - true_portal_ceil) / (float)(true_sector_ceil - true_sector_floor);
    	    	    float world_z = sect->floor + (t * (sect->ceil - sect->floor));
		    int ytex  = ((int)(world_z * (text->height / WALL_TEXTURE_SCALE)) & (text->height-1));
		    texline(x, portal_ceil, sector_ceil, text->surface, xtex, ytex, tex_ystep, intensity);

    	    	    t = (float)(sector_floor - true_sector_floor) / (float)(true_sector_ceil - true_sector_floor);
    	    	    world_z = sect->floor + (t * (sect->ceil - sect->floor));
		    ytex  = ((int)(world_z * (text->height / WALL_TEXTURE_SCALE)) & (text->height-1));
    	    	    texline(x, sector_floor, portal_floor, text->surface, xtex, ytex, tex_ystep, intensity);


    	    	    ybottom[x] = clamp(min(min(sector_ceil, portal_ceil), ybottom[x]), 0, T_HEIGHT);
    	    	    ytop[x] = clamp(max(max(sector_floor, portal_floor), ytop[x]), 0, T_HEIGHT);

    	    	} else {
    	    	    float t = (float)(sector_floor - true_sector_floor) / (float)(true_sector_ceil - true_sector_floor);
    	    	    float world_z = sect->floor + t * (sect->ceil - sect->floor);
		    int ytex  = ((int)(world_z * (text->height / WALL_TEXTURE_SCALE)) & (text->height-1));
    	    	    //if ((sect->idx == 5) || (sect->idx == 6 && wall==0)) printf("sect: %lu xtex: %d ytex: %f tex_ystep: %f xp:%f sector_ceil: %d true_sector_ceil:%d sector_floor: %d, true_sector_floor: %d \n",sect->idx, xtex, ytex, tex_ystep, xp, sector_ceil, true_sector_ceil, sector_floor, true_sector_floor);
    	    	    texline(x, sector_floor, sector_ceil, text->surface, xtex, ytex, tex_ystep, intensity);
                }


            }
	
	    if (portal_sector >= 0 && stack.top < (SECT_MAX_QUEUE-1)) {
		SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "added sector: %d\n, startx:%d, endx:%d", sect->walls[wall].portal, startx, endx);
		    stack.items[++stack.top] = (SectorStackItem){
		    .sector_idx = sect->walls[wall].portal,
		    .startx = startx,
		    .endx = endx
		};
	    }
	}

	if (sect->is_inner) {
    	    for (int i = 0; i < T_WIDTH; i++) {
    	    	ytop[i]    = old_ytop[i];
    	    	ybottom[i] = old_ybottom[i];
    	    }
	}
    }

}


bool load_texture(char *texture_path) {
    Texture *t = NULL;
    if (HM_get(&textures, texture_path, (void **)&t)) {
    	return true;
    }

    if (strlen(texture_path) == 0) {
	return false;
    }

    Texture *tex = calloc(1, sizeof(Texture));
    SDL_Surface *tex_surface = SDL_LoadSurface(texture_path);
    if (tex_surface == NULL) {
	return false;
    }
    tex->surface = SDL_ConvertSurface(tex_surface, SDL_PIXELFORMAT_RGBA8888);
    SDL_DestroySurface(tex_surface);
    SDL_FlipSurface(tex->surface, SDL_FLIP_HORIZONTAL_AND_VERTICAL);
    tex->width = tex->surface->w;
    tex->height = tex->surface->h;
    HM_insert(&textures, texture_path, tex);
    return true;
}


void load_map(char *file_path) {
    errno = 0;
    FILE *fp = fopen(file_path, "r");
    if (!fp) {
	SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Failed to open %s: %s", file_path, strerror(errno));
	exit(1);
    }

    bool is_inner = false;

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
	    case 'C':
	    	is_inner = true;
	    case 'S': {
		if (sectors == NULL) {
		    SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Error reading %s: Initialiser header not present", file_path);
		    exit(1);
		}
		Sector *sec = &sectors[num_sectors];
		if (sscanf(line_buf + 1, "%lu%lu%d%f%f%s", &sec->idx, &sec->num_walls, &sec->inner_sector, &sec->floor, &sec->ceil, sec->texture) != 6) {
		    SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Error reading %s: Incorrect sector layout", file_path);
		    exit(1);
		}
		sec->walls = malloc(sec->num_walls*sizeof(Wall));
		size_t cur_wall = 0;
		sec->is_inner = is_inner;
		if (!load_texture(sec->texture)) strcpy(sec->texture, NO_TEXTURE);

		// loop through all the sector's walls
		while (fgets(line_buf, sizeof(line_buf), fp)) {
		    if (line_buf[0] == '\n') {
			break;
		    }
		    Wall *wall = &sec->walls[cur_wall];
		    char texture_path[256];
		    if (sscanf(line_buf, "%f%f%f%f%d%255s", 
			&wall->v1.x, &wall->v1.y,
			&wall->v2.x, &wall->v2.y,
			&wall->portal,
			texture_path)
		    != 6) {
			SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Error reading %s: Incorrect wall layout", file_path);
			exit(1);
		    }
		    if (load_texture(texture_path)) {
			strcpy(wall->texture, texture_path);
		    } else {
		    	strcpy(wall->texture, NO_TEXTURE);
		    }
		    cur_wall += 1;
		}
		num_sectors += 1;
		is_inner = false;
		break;
	    }
	    
	    case 'P': {
		if (sscanf(line_buf + 1, "%f%f%f%f%f%lu", &player.pos.x, &player.pos.y, &player.pos.z, &player.camera.pitch, &player.camera.yaw, &player.current_sector) != 6) {
		    SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Error reading %s: Incorrect player layout", file_path);
		    exit(1);
		}
		lerp_player.pos = player.pos;
		player.prev_pos = player.pos;
		lerp_player.camera = player.camera;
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


void render_itembox(Vec3 coords) {
    Vec2 scr_coords = {0};
    if (!world3_to_scr(coords, &scr_coords)) {
    	return;
    }
    SDL_FRect rect_border = {scr_coords.x, scr_coords.y, S_WIDTH/4.0f, S_HEIGHT/5.0f};
    SDL_FRect rect_content = {scr_coords.x+BORDER_SIZE, scr_coords.y+BORDER_SIZE, S_WIDTH/4.0f - BORDER_SIZE*2, S_HEIGHT/5.0f - BORDER_SIZE*2};
    SDL_SetRenderDrawColor(renderer, 255,0,0,255);
    SDL_RenderFillRect(renderer, &rect_border);
    SDL_SetRenderDrawColor(renderer, 33, 33, 33, 255);
    SDL_RenderFillRect(renderer, &rect_content);
    TTF_Text *text = TTF_CreateText(ttf_engine, ttf_font, "SAMPLE TEXT", 0);
    TTF_SetTextColor(text, 255, 0 ,0, 255);
    bool suc = TTF_DrawRendererText(text, scr_coords.x+BORDER_SIZE*2, scr_coords.y+BORDER_SIZE*2);
}


void render_game() {
    float alpha = (float)(time_elapsed / DT);
    void *tex_pixels;
    int pitch;

    Vec3 lerp_pos = {
	.x = player.prev_pos.x + (player.pos.x - player.prev_pos.x) * alpha,
	.y = player.prev_pos.y + (player.pos.y - player.prev_pos.y) * alpha,
	.z = player.prev_pos.z + (player.pos.z - player.prev_pos.z) * alpha,
    };
    Camera lerp_cam = {
	.yaw = player.camera.prev_yaw + (player.camera.yaw - player.camera.prev_yaw) * alpha,
    	.pitch = player.camera.prev_pitch + (player.camera.pitch - player.camera.prev_pitch) * alpha,
	.yawsin = SDL_sinf(lerp_player.camera.yaw),
	.yawcos = SDL_cosf(lerp_player.camera.yaw),
    };


    float x = player.prev_pos.x, y = player.prev_pos.y;
    float dx = (player.pos.x - player.prev_pos.x) * alpha;
    float dy = (player.pos.y - player.prev_pos.y) * alpha;
    Sector * sect = &sectors[lerp_player.current_sector];
    for (int idx = 0; idx < sect->num_walls; idx++) {
	Wall *wall = &sect->walls[idx];
	if (wall->portal >= 0 && PointSide(x+dx, y+dy, wall->v1.x, wall->v1.y, wall->v2.x, wall->v2.y) > 0) {
	    lerp_player.current_sector = wall->portal;
	    break;
	}
    }


    lerp_player.pos = lerp_pos;
    lerp_player.camera = lerp_cam;

    for (int i = 0; i < T_WIDTH * T_HEIGHT; i++) {
        pixels[i] = 0x00dddd00;
    }

    render_sky();
    render_sectors();
    SDL_LockTexture(texture, NULL, &tex_pixels, &pitch);
    for (int i=0, sp=0, dp=0; i < T_HEIGHT; i++, dp+=T_WIDTH, sp+=pitch) {
    	SDL_memcpy(tex_pixels+sp, pixels +dp, T_WIDTH*sizeof(Uint32));
    }
    SDL_UnlockTexture(texture);
    SDL_RenderTextureRotated(renderer, texture, NULL, NULL, 0.0, NULL, SDL_FLIP_HORIZONTAL_AND_VERTICAL);
    render_itembox((Vec3){33,15.2,2.5});
    SDL_RenderPresent(renderer);
}

void render_sky() {
    float yaw = SDL_fmod(lerp_player.camera.yaw, 2.0f * PI);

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
    textures = HM_create(2048);
    // load default texture
    Texture *text = calloc(1, sizeof(Texture));
    SDL_Surface *tex_surface = SDL_LoadSurface(NO_TEXTURE);
    text->surface = SDL_ConvertSurface(tex_surface, SDL_PIXELFORMAT_RGBA8888);
    SDL_DestroySurface(tex_surface);
    SDL_FlipSurface(text->surface, SDL_FLIP_HORIZONTAL_AND_VERTICAL);
    text->width = text->surface->w;
    text->height = text->surface->h;
    HM_insert(&textures, NO_TEXTURE, text);


    load_map("maps/level_1.txt");
    window = SDL_CreateWindow("Renderer", S_WIDTH, S_HEIGHT, 0);
    renderer = SDL_CreateRenderer(window, NULL);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STREAMING, T_WIDTH, T_HEIGHT);
    TTF_Init();
    ttf_engine = TTF_CreateRendererTextEngine(renderer);
    if (ttf_engine == NULL) {
    	printf("%s\n", SDL_GetError());
    }
    ttf_font = TTF_OpenFont("./resources/fonts/nokiafc22.ttf", 16);
    if (ttf_font == NULL) {
    	printf("%s\n", SDL_GetError());
    }
    fps_last = SDL_GetTicks();
    time_last = SDL_GetPerformanceCounter();
    keyboard = SDL_GetKeyboardState(NULL);
    SDL_SetWindowRelativeMouseMode(window, true);
    generate_sky();


    if (VERBOSE_LOGS == 1) {
	SDL_SetLogPriorities(SDL_LOG_PRIORITY_DEBUG);
    }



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
