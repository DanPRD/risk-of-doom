#include <SDL3/SDL_log.h>
#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_surface.h>
#include <errno.h>
#include <stdlib.h>
#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_image/SDL_image.h>
#include <stdio.h>
#include "renderer.h"
#include "entities.h"
#include "maths.h"

int VERBOSE_LOGS = 1;

// texture size
#define T_WIDTH 896
#define T_HEIGHT 504

// screen size
#define S_WIDTH 1920
#define S_HEIGHT 1080

// fixed timestep for physics/world objects
#define TICK_RATE 128.0
#define DT 1.0 / TICK_RATE // delta timerenderer

// rendering colours
#define WALL_COL 0xEE1144FF
#define FLOOR_COL 0x222222FF

// texture buffer
Uint32 pixels[T_WIDTH * T_HEIGHT];

// player constants
#define HFOV 1.57f
#define VFOV 0.5f
#define MOVE_SPEED 10.0f
#define HLOOK_SPEED (4.0f)
#define VLOOK_SPEED (200.0f*HLOOK_SPEED*(1.0f/360.0f)*T_HEIGHT)
#define PITCH_MAX (1.1f*T_HEIGHT)

// rendering constants
#define MAP_SCALE 5.0f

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

Player player;
Player lerp_player; // used for rendering independant of tick rate
Sector *sectors = NULL;
size_t total_sectors;
Sector always_render = {0};
const bool * keyboard = NULL;
Texture text = {256, 256, NULL};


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
	if (PointSide(x+dx, y+dy, wall->v1.x, wall->v1.y, wall->v2.x, wall->v2.y) < 0) {
	    if (wall->portal >= 0) {
		player.current_sector = wall->portal;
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

    float mousedx, mousedy;
    SDL_GetRelativeMouseState(&mousedx, &mousedy);
    player.camera.yaw += mousedx/30.0f * HLOOK_SPEED * DT;
    player.camera.pitch -= mousedy/30.0f * VLOOK_SPEED * DT;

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
	player.pos.z += 1.0f * DT;
    }

    if (keyboard[SDL_SCANCODE_LSHIFT]) {
    	player.pos.z -= 1.0f * DT;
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

void texline(int x, int y_ceil, int y_floor, SDL_Surface *surface, int xtex, float ytex, float ystep) {
    for (int y=y_ceil; y < y_floor; y++) {
    	Uint32 *tex_pixels = surface->pixels;

	pixels[x + y*T_WIDTH] = tex_pixels[xtex + (int)ytex*256];
	ytex = clamp(ytex + ystep, 0.0f, 255.0f);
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
    Vec3 u = {v.x - lerp_player.pos.x, v.y - lerp_player.pos.y};
    return (Vec2){
	u.x * lerp_player.camera.yawsin - u.y * lerp_player.camera.yawcos,
	u.x * lerp_player.camera.yawcos + u.y * lerp_player.camera.yawsin,
    };
}

static int count = 0;
void render_sectors() {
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

	// reset y bounds so they arent clipped by portals
	if (sect->is_inner) {
    	    for (int i = 0; i < T_WIDTH; i++) {
    	    	ytop[i]    = 0;
    	    	ybottom[i] = T_HEIGHT;
    	    }
	}


	if (rendered_sectors[sect->idx] == 3) {
	    SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "\n\n\nskipped sector %lu\n", sect->idx);
	    continue;
	}


	rendered_sectors[sect->idx] += 1;

	for (int wall = 0; wall < sect->num_walls; wall++) {

	    SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "WALL %d\n", wall);
	    Vec2 w1 = world_to_camera(sect->walls[wall].v1);
	    Vec2 w2 = world_to_camera(sect->walls[wall].v2);
	    int portal_sector = sect->walls[wall].portal;
	    //SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "w1: %f %f  w2: %f %f\n", w1.x, w1.y, w2.x, w2.y);



	    // walls are behind camera
	    if (w1.y < near_y && w2.y < near_y) {
		SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "wall %d culled: behind camera\n", wall);
		continue;
	    }

	    if (w1.y <= near_y || w2.y <= near_y) {
		// approximate point where the wall meets the screen edge
		float cam_isec = (near_y - w1.y) / (w2.y - w1.y);
		if (w1.y <= near_y) {
		    w1 = (Vec2) {w1.x + cam_isec * (w2.x - w1.x), near_y};
		} else {
		    w2 = (Vec2) {w1.x + cam_isec * (w2.x - w1.x), near_y};
		}
	    }

	    // perspective transformation
	    float xscale1 = T_WIDTH / 2.0f - (w1.x / w1.y) * plane;
	    float xscale2 = T_WIDTH / 2.0f - (w2.x / w2.y) * plane;

	    int x_start = (int)max(xscale1, item.startx);
	    int x_end = (int)min(xscale2, item.endx);



	    if ((xscale1 >= xscale2) || (xscale2 < 0 || xscale1 >= T_WIDTH)) {
		SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "wall %d culled: xscale1=%.0f xscale2=%.0f\n", wall, xscale1, xscale2);
		continue;
	    }

	    if (x_start > x_end) {
		SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "wall %d culled: x_start=%d x_end=%d\n", wall, x_start, x_end);
		continue;
	    }

	   SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "wall %d: xscale1=%.0f xscale2=%.0f item.startx=%.0f item.endx=%.0f x_start=%d x_end=%d\n", wall, xscale1, xscale2, item.startx, item.endx, x_start, x_end);

	    float z_w1 = 1.0f / w1.y;
	    float z_w2 = 1.0f / w2.y;


	    for (int x = x_start; x <= x_end; x++) {
		float t = (xscale1 == xscale2 ? 0.5f : (float)(x - xscale1) / (xscale2 - xscale1));
		float depth = 1.0f / (z_w1 + t * (z_w2 - z_w1));
		float yscale = plane / depth;

		int cy_ceil = (int)(T_HEIGHT / 2.0f - (sect->ceil - lerp_player.pos.z) * yscale + lerp_player.camera.pitch);
		int cy_floor = (int)(T_HEIGHT / 2.0f - (sect->floor - lerp_player.pos.z) * yscale + lerp_player.camera.pitch);
		
		int y_ceil = clamp(cy_ceil, ytop[x], ybottom[x]);
		int y_floor = clamp(cy_floor, ytop[x], ybottom[x]);

		float shade = clamp(200.0f - depth * 4.0f, 30.0f, 230.0f);

		// ceiling
		if (!sect->is_inner) vline(x, ytop[x], y_ceil, shade_colour(0x000440ff, shade));

		// floor
		 if (!sect->is_inner) vline(x, y_floor, ybottom[x], FLOOR_COL);

		// wall

		if (portal_sector >= 0) {
		    // check for differented between floor and ceiling
		    int pceil = (int)(T_HEIGHT / 2.0f - (sectors[portal_sector].ceil - lerp_player.pos.z) * yscale + lerp_player.camera.pitch);
		    int pfloor = (int)(T_HEIGHT / 2.0f - (sectors[portal_sector].floor - lerp_player.pos.z) * yscale + lerp_player.camera.pitch);
		    int portal_ceil = clamp(pceil, ytop[x], ybottom[x]);
		    int portal_floor = clamp(pfloor, ytop[x], ybottom[x]);

		    if (x == T_WIDTH/2) {
		    //SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "y_ceil=%d y_floor=%d ny_ceil=%d ny_floor=%d cny_ceil=%d cny_floor=%d\n", y_ceil, y_floor, pceil, pfloor, portal_ceil, portal_floor);
		    }

		    vline(x, y_ceil, portal_ceil, shade_colour(0x006600ff, shade));
		    vline(x, portal_floor, y_floor, shade_colour(0x990000ff, shade));

		    ytop[x] = clamp(max(y_ceil, portal_ceil), ytop[x], T_HEIGHT);
		    ybottom[x] = clamp(min(y_floor, portal_floor), 0, ybottom[x]);

		} else {
		    int col = sect->is_inner ? 0xAA00AAFF : WALL_COL;
		    vline(x, y_ceil, y_floor, shade_colour(col, shade));
    	     	     //    	    float u1 = 0.0f;
    	     	     //    	    float u2 = (float)(text.width - 1);
    	     	     //    	    float invz = z_w1 + t * (z_w2 - z_w1);
    	     	     //    	    float u_over_z =
    	     	     //    	    	u1 * z_w1 +
    	     	     //    	    	t * (u2 * z_w2 - u1 * z_w1);
    	     	     //    	    float u = u_over_z / invz;
    	     	     //    	    int xtex = (int)u;
		    // printf("xtex: %d\n", xtex);
		    // float tex_ystep = (float)text.height / (float)(cy_floor - cy_ceil);
		    // int ytex = cy_ceil < 0 ? -cy_ceil*tex_ystep : 0;
		    // texline(x, y_ceil, y_floor, text.surface, clamp(xtex, 0, 255), ytex, tex_ystep);
		}
	
	    }
	
	    if (portal_sector >= 0 && stack.top < (SECT_MAX_QUEUE-1)) {
		SDL_LogDebug(SDL_LOG_CATEGORY_RENDER, "added sector: %d\n, startx:%d, endx:%d", sect->walls[wall].portal, x_start, x_end);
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
		if (sscanf(line_buf + 1, "%lu%lu%d%f%f", &sec->idx, &sec->num_walls, &sec->inner_sector, &sec->floor, &sec->ceil) != 5) {
		    SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Error reading %s: Incorrect sector layout", file_path);
		    exit(1);
		}
		sec->walls = malloc(sec->num_walls*sizeof(Wall));
		size_t cur_wall = 0;
		sec->is_inner = is_inner;

		// loop through all the sector's walls
		while (fgets(line_buf, sizeof(line_buf), fp)) {
		    if (line_buf[0] == '\n') {
			break;
		    }
		    Wall *wall = &sec->walls[cur_wall];
		    if (sscanf(line_buf, "%f%f%f%f%d", 
			&wall->v1.x, &wall->v1.y,
			&wall->v2.x, &wall->v2.y,
			&wall->portal)  
		    != 5) {
			SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Error reading %s: Incorrect wall layout", file_path);
			exit(1);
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
	if (wall->portal >= 0 && PointSide(x+dx, y+dy, wall->v1.x, wall->v1.y, wall->v2.x, wall->v2.y) < 0) {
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
    SDL_RenderTexture(renderer, texture, NULL, NULL);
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
    load_map("maps/test20.txt");
    window = SDL_CreateWindow("Meow", S_WIDTH, S_HEIGHT, 0);
    renderer = SDL_CreateRenderer(window, NULL);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STREAMING, T_WIDTH, T_HEIGHT);
    fps_last = SDL_GetTicks();
    time_last = SDL_GetPerformanceCounter();
    keyboard = SDL_GetKeyboardState(NULL);
    SDL_SetWindowRelativeMouseMode(window, true);
    generate_sky();
    SDL_Surface *tex_surface = SDL_LoadSurface("resources/256x256/Tile/Tile_16-256x256.png");
    text.surface = SDL_ConvertSurface(tex_surface, SDL_PIXELFORMAT_RGBA8888);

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
