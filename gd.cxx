#include <stdlib.h>
#include <math.h>
#include <coreinit/coreinit.h>
#include <whb/proc.h>


#include <SDL2/SDL.h>
#include <SDL2/SDL_mixer.h>
#include <SDL2/SDL_image.h>

#include <unistd.h>

//#include "main.h"
//#include "menu.h"
//#include "level_loading.h"


//#include "objects.h"

//#include "cursor_png.h"

//#include "player.h"

//#include "game.h"
SDL_Window* window = NULL;
SDL_Renderer* renderer = NULL;
float playerY =360.0f;
float playerVelocityY =0.0f;
float gravity = 0.5f;
float jumpForce = -9.0f;
bool isGrounded = true;
void update_player_physics() {
if (!isGrounded) {
  playerVelocityY += gravity;
}
playerY += playerVelocityY;
  // Limite del suelo (por ahora provisional a 500 píxeles de altura)
  if (playerY >=500.0f) {
    playerY = 500.0f;
    playerVelocityY = 0.0f;
    isGrounded = true;
     }
}
void cargar_icon_kit() {
    kitCubos[0].base    = IMG_LoadTexture(renderer, "sd:/wiiu/apps/GeometryDash/cubo1_base.png");
    kitCubos[0].detalle = IMG_LoadTexture(renderer, "sd:/wiiu/apps/GeometryDash/cubo1_detalle.png");

    kitCubos[1].base    = IMG_LoadTexture(renderer, "sd:/wiiu/apps/GeometryDash/cubo2_base.png");
    kitCubos[1].detalle = IMG_LoadTexture(renderer, "sd:/wiiu/apps/GeometryDash/cubo2_detalle.png");

    kitCubos[2].base    = IMG_LoadTexture(renderer, "sd:/wiiu/apps/GeometryDash/cubo3_base.png");
    kitCubos[2].detalle = IMG_LoadTexture(renderer, "sd:/wiiu/apps/GeometryDash/cubo3_detalle.png");
}
void player_jump() {
  if (isGrounded) {
    playerVelocityY = jumpForce;
    isGrounded =false;
     }
}
bool menu_loop() { return false; }
bool game_loop() {
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    if (event.type == SDL_QUIT) 
return true; // sale del juego
   }
  // 1. Pintar el fondo de azul de Geometry Dash
  tRenderDrawColor(renderer, 0, 120, 255, 255);
  r(renderer);
  // 2. Dibuja el suelo verde
  SDL_Rect floor = {0, 550, 1280, 170};
  SDL_SetRenderDrawColor(renderer, 0, 200, 80, 255);
  // Detecta botones del mando (GamePad/Pro Controller) o trclas
  if (event.type == SDL_CONTROLLERBUTTONDOWN || event.type == SDL_KEYDOWN) {
    player_jump(); //¡Hace saltar el cubo
    }
}
// Actualuza la gravedad y el movimiento del cubo
update_player_physics();
return false; // Sigue jugando sin salir
}
// Declare Static Functions
static void ExitGame(void);
#define ROUTINE_MENU 0
#define SDCARD_FOLDER "/"
#define FALSE 0
#define TRUE 1
typedef unsigned long long u64;
struct GameState {};
struct AnimationLibrary  {};
u64 gettime( ) { return SDL_GetTicks(); }
int screenWidth = 0; 
int screenHeight = 0;
float screen_factor_x = 0;
float screen_factor_y = 0;
int widthAdjust = 0;

int gameRoutine = ROUTINE_GAME;

u64 startTime;
int frameCount = 0;
float fps = 0;

GameState state;

//GRRLIB_texImg *font = NULL;
//GRRLIB_texImg *cursor = NULL;
//GRRLIB_texImg *big_font_text = NULL;

int frame_counter = 0;
int old_frame_counter = 0;

// Profiling
float obj_layer_time = 0;
float physics_time = 0;
float collision_time = 0;
float particles_time = 0;
float triggers_time = 0;
float player_time = 0;
float frame_time = 0;

float obj_particles_time = 0;
float draw_time = 0;
float layer_sorting = 0;
float player_draw_time = 0;

int number_of_collisions = 0;
int number_of_collisions_checks = 0;
int number_of_moving_objects = 0;

char launch_dir[256] = SDCARD_FOLDER;
float ir_x;
float ir_y;
float ir_angle;
float cursor_rotated_point_x;
float cursor_rotated_point_y;
int ir_is_valid;

AnimationLibrary robot_animations = {0};

void draw_game() {
    draw_background(state.background_x / 8, -(state.camera_y / 8) + 416);

    u64 t0 = gettime();
    draw_all_object_layers();
    u64 t1 = gettime();
    
    obj_layer_time = ticks_to_microsecs(t1 - t0) / 1000.f;

    draw_end_wall();

    draw_ground(0, FALSE);
    
    if (state.ground_y_gfx > 0) {
        if (state.camera_y + state.ground_y_gfx > 0) draw_ground(state.camera_y + state.ground_y_gfx, FALSE);
        draw_ground(state.camera_y + SCREEN_HEIGHT_AREA - state.ground_y_gfx, TRUE);
    }
    
    // FPS logic
    frameCount++;
    u64 currentTime = gettime();
    float elapsed = ticks_to_millisecs(currentTime - startTime) / 1000.0f;

    if (elapsed >= 1.0f) {
        fps = frameCount / elapsed;
        frameCount = 0;
        startTime = currentTime;
    }
    
    
    char percentage[64];
    snprintf(percentage, sizeof(percentage), "%d%%%%", (int) state.level_progress);
    int textOffset = (get_text_length(big_font, 0.5, percentage)) / 2;
    draw_text(big_font, big_font_text, screenWidth/2 - textOffset, 10, 0.5, percentage);
    

    if (state.noclip) {
        draw_text(big_font, big_font_text, screenWidth - 200, 20, 0.25, "Noclip activated");
    }

    if (enable_info) {    
        t0 = gettime();

        // Render FPS
        char fpsText[64];
        snprintf(fpsText, sizeof(fpsText), "FPS: %.2f Steps: %d Objs: %d Layers: %d", fps, frame_counter - old_frame_counter, level_info.object_count, layersArrayList->count);
        draw_text(big_font, big_font_text, 20, 20, 0.25, fpsText);  // White tex
        
        char layerText[64];
        snprintf(layerText, sizeof(layerText), "Drawn layers: %d", layersDrawn);
        draw_text(big_font, big_font_text, 20, 50, 0.25, layerText);
        old_frame_counter = frame_counter;
        
        char player_x[64];
        snprintf(player_x, sizeof(player_x), "X: %.2f VX: %.2f", state.player.x, state.player.vel_x);
        draw_text(big_font, big_font_text, 20, 80, 0.25, player_x);

        char player_y[64];
        snprintf(player_y, sizeof(player_y), "Y: %.2f VY: %.2f", state.player.y, state.player.vel_y);
        draw_text(big_font, big_font_text, 20, 110, 0.25, player_y);
        
        char obj_layer[64];
        snprintf(obj_layer, sizeof(obj_layer), "GFX: %.2f ms (Pl: %.2f Pt: %.2f, St: %.2f, D: %.2f)", obj_layer_time, player_draw_time, obj_particles_time, layer_sorting, draw_time);
        draw_text(big_font, big_font_text, 20, 140, 0.25, obj_layer);
        
        char physics[128];
        snprintf(physics, sizeof(physics), "Physics: %.2f ms (P: %.2f Obj: %.2f E: %.2f)", physics_time, player_time, triggers_time, particles_time);
        draw_text(big_font, big_font_text, 20, 170, 0.25, physics);
        
        char objects[128];
        snprintf(objects, sizeof(objects), "Obj: Move %d", number_of_moving_objects);
        draw_text(big_font, big_font_text, 20, 200, 0.25, objects);

        char collision[128];
        snprintf(collision, sizeof(collision), "Collision: %.2f ms (Checks: %d Succeded: %d)", collision_time, number_of_collisions_checks, number_of_collisions);
        draw_text(big_font, big_font_text, 20, 230, 0.25, collision);

        t1 = gettime();
        float text = ticks_to_microsecs(t1 - t0) / 1000.f;
        
        char text_ms[64];
        snprintf(text_ms, sizeof(text_ms), "Text: %.2f ms", text);
        draw_text(big_font, big_font_text, 20, 260, 0.25, text_ms);

        u64 last_frame = gettime();
        float cpu_time = ticks_to_microsecs(last_frame - start_frame) / 1000.f;
        
        char cpu_usage[64];
        snprintf(cpu_usage, sizeof(cpu_usage), "CPU: %.2f%%%% Free MEM1: %d Free MEM2: %d", (cpu_time / 16.666666) * 100, SYS_GetArena1Hi() - SYS_GetArena1Lo(), SYS_GetArena2Hi() - SYS_GetArena2Lo());
        draw_text(big_font, big_font_text, 20, 400, 0.25, cpu_usage);
    }
    
    draw_time = 0;
    obj_particles_time = 0;

    if (state.paused) {
        GRRLIB_FillScreen(RGBA(0, 0, 0, 127));
        textOffset = (get_text_length(big_font, 0.5, "PAUSED")) / 2;
        draw_text(big_font, big_font_text, screenWidth / 2 - textOffset, screenHeight / 2 - 15, 0.5, "PAUSED");
        update_ir_cursor();
        draw_ir_cursor();
    }
    layersDrawn = 0;

    state.timer += dt;
}

#include <mad.h>

void update_input() {
    update_external_input(&state.input);
}

void update_external_input(KeyInput *input) {
    WPAD_ScanPads();
    PAD_ScanPads();

    input->pressedA = ((WPAD_ButtonsDown(WPAD_CHAN_0) & WPAD_BUTTON_A) | (PAD_ButtonsDown(PAD_CHAN0) & PAD_BUTTON_A)) > 0;
    input->holdA =    ((WPAD_ButtonsHeld(WPAD_CHAN_0) & WPAD_BUTTON_A) | (PAD_ButtonsHeld(PAD_CHAN0) & PAD_BUTTON_A)) > 0;

    input->pressedB = ((WPAD_ButtonsDown(WPAD_CHAN_0) & WPAD_BUTTON_B) | (PAD_ButtonsDown(PAD_CHAN0) & PAD_BUTTON_B)) > 0;
    input->holdB =    ((WPAD_ButtonsHeld(WPAD_CHAN_0) & WPAD_BUTTON_B) | (PAD_ButtonsHeld(PAD_CHAN0) & PAD_BUTTON_B)) > 0;

    input->pressedHome = ((WPAD_ButtonsDown(WPAD_CHAN_0) & WPAD_BUTTON_HOME) | (PAD_ButtonsDown(PAD_CHAN0) & PAD_BUTTON_MENU)) > 0;
    
    input->pressed1orX = ((WPAD_ButtonsDown(WPAD_CHAN_0) & WPAD_BUTTON_1) | (PAD_ButtonsDown(PAD_CHAN0) & PAD_BUTTON_X)) > 0;
    input->hold1orX =    ((WPAD_ButtonsHeld(WPAD_CHAN_0) & WPAD_BUTTON_1) | (PAD_ButtonsHeld(PAD_CHAN0) & PAD_BUTTON_X)) > 0;

    input->pressed2orY = ((WPAD_ButtonsDown(WPAD_CHAN_0) & WPAD_BUTTON_2) | (PAD_ButtonsDown(PAD_CHAN0) & PAD_BUTTON_Y)) > 0;
    input->hold2orY =    ((WPAD_ButtonsHeld(WPAD_CHAN_0) & WPAD_BUTTON_2) | (PAD_ButtonsHeld(PAD_CHAN0) & PAD_BUTTON_Y)) > 0;
    
    input->pressedPlusOrL = ((WPAD_ButtonsDown(WPAD_CHAN_0) & WPAD_BUTTON_PLUS) | (PAD_ButtonsDown(PAD_CHAN0) & PAD_TRIGGER_L)) > 0;
    input->holdPlusOrL =    ((WPAD_ButtonsHeld(WPAD_CHAN_0) & WPAD_BUTTON_PLUS) | (PAD_ButtonsHeld(PAD_CHAN0) & PAD_TRIGGER_L)) > 0;

    input->pressedMinusOrR = ((WPAD_ButtonsDown(WPAD_CHAN_0) & WPAD_BUTTON_MINUS) | (PAD_ButtonsDown(PAD_CHAN0) & PAD_TRIGGER_R)) > 0;
    input->holdMinusOrR =    ((WPAD_ButtonsHeld(WPAD_CHAN_0) & WPAD_BUTTON_MINUS) | (PAD_ButtonsHeld(PAD_CHAN0) & PAD_TRIGGER_R)) > 0;

    unsigned int const wpad_dir_mask = WPAD_BUTTON_UP | WPAD_BUTTON_DOWN | WPAD_BUTTON_RIGHT | WPAD_BUTTON_LEFT; 
    unsigned int const pad_dir_mask =  PAD_BUTTON_UP  | PAD_BUTTON_DOWN  | PAD_BUTTON_RIGHT  | PAD_BUTTON_LEFT; 

    input->pressedDir = (WPAD_ButtonsDown(WPAD_CHAN_0) & wpad_dir_mask) | (PAD_ButtonsDown(PAD_CHAN0) & pad_dir_mask);
    input->holdDir =    (WPAD_ButtonsHeld(WPAD_CHAN_0) & wpad_dir_mask) | (PAD_ButtonsHeld(PAD_CHAN0) & pad_dir_mask);

    input->pressedJump = input->pressedA || input->pressed2orY || input->pressedB;
    input->holdJump = input->holdA || input->hold2orY || input->holdB;

}

void set_launch_dir(const char* path) {
    if (!path) return;

    const char *last_slash = strrchr(path, '/');
    if (!last_slash) return;

    size_t dir_len = last_slash - path;
    if (dir_len >= 256) dir_len = 255;

    strncpy(launch_dir, path, dir_len);
    launch_dir[dir_len] = '\0';
}

void update_ir_cursor() {
    WPADData* data = WPAD_Data(0);
    if (is_dolphin()) {
        ir_x = data->ir.x;
        ir_y = data->ir.y;
    } else {
        ir_x = data->ir.sx;
        ir_y = data->ir.sy;
    }
    ir_angle = data->ir.angle;
    ir_is_valid = data->ir.smooth_valid;
    float converted_angle = ir_angle * (M_PI / 180.0);
    cursor_rotated_point_x = (ir_x * cosf(converted_angle) - ir_y * sinf(converted_angle));
    cursor_rotated_point_y = (ir_x * sinf(converted_angle) + ir_y * cosf(converted_angle));
}

void draw_ir_cursor() {
    if (ir_is_valid) {
        GRRLIB_DrawImg(ir_x, ir_y, cursor, ir_angle,1,1,RGBA(255,255,255,255)); // draw cursor
    }
}
static ssize_t __uart_write(const char *buffer,size_t len)
{
	u32 cmd,ret;

	if(EXI_Lock(EXI_CHANNEL_0,EXI_DEVICE_1,NULL)==0) return 0;
	if(EXI_Select(EXI_CHANNEL_0,EXI_DEVICE_1,EXI_SPEED8MHZ)==0) {
		EXI_Unlock(EXI_CHANNEL_0);
		return len;
	}

	ret = 0;
	cmd = 0xa0010000;
	if(EXI_Imm(EXI_CHANNEL_0,&cmd,4,EXI_WRITE,NULL)==0) ret |= 0x01;
	if(EXI_Sync(EXI_CHANNEL_0)==0) ret |= 0x02;
	if(EXI_ImmEx(EXI_CHANNEL_0,(void *)buffer,len,EXI_WRITE)==0) ret |= 0x04;
	if(EXI_Deselect(EXI_CHANNEL_0)==0) ret |= 0x08;
	if(EXI_Unlock(EXI_CHANNEL_0)==0) ret |= 0x10;

	return len;
}

#define __outsz 256

static ssize_t __uart_stdio_write(struct _reent *r, void *fd, const char *ptr, size_t len)
{
	// translate \n and \r\n to \r for Dolphin handling
	char *p = (char*)ptr;
	char *buf = (char*)ptr;
	size_t send_len = len;

	for(size_t i = 0; i <= send_len; i++)
	{
		char ch = *p++;
		//skip the one of the 2 win newline bytes
		if(ch=='\r' && *p == '\n')
		{
			send_len--;
			continue;
		}

		//newline should be converted to carriage return
		if (ch=='\n') 
			ch = '\r';

		*buf++ = ch;
	}
	
	__uart_write(ptr, send_len);

	return len;
}
static const devoptab_t dotab_uart = {
	.name    = "uart",
	.write_r = __uart_stdio_write,
};

void SYS_STDIO_Report(bool use_stdout)
{
	fflush(stderr);
	devoptab_list[STD_ERR] = &dotab_uart;
	setvbuf(stderr, NULL, _IONBF, 0);
	if(use_stdout)
	{
		fflush(stdout);
		devoptab_list[STD_OUT] = &dotab_uart;
		setvbuf(stdout, NULL, _IONBF, 0);
	}
}

int main(int argc, char **argv) {
  WHBProcInit();
  SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_AUDIO);
  window = SDL_CreateWindow( "GD Wii U", 0,0, 1280, 720, 0);
  renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
    if (argc > 0) {
        set_launch_dir(argv[0]);
    }

    
	
	

    
    // Init GRRLIB & WiiUse
 //
    
 SDL_GameControllerOpen(0); 
    
    
    

    srand(time(NULL));

    // Initialise the audio subsystem
	
    Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2 2028); SDL_GameControllerOpen(0);
  

    // Set resolution based on mode
    screenWidth  = 1280;  // Framebuffer width (typically 640)
    screenHeight = 720;
    // EFB height (usually 480 or 576)

    widthAdjust = (screenWidth - 640) / 2.f;

    screen_factor_x = (float) screenWidth / 640;
    screen_factor_y = (float) screenHeight / 480;

    //output_log("xfb[0]=%p xfb[1]=%p\n", xfb[0], xfb[1]);

  //

    startTime = SDL_GetTicks();  

    //cursor = GRRLIB_LoadTexturePNG(cursor_png);
    //GRRLIB_SetHandle(cursor, 14, 22);
    //big_font_text = GRRLIB_LoadTexturePNG(bigFont_png);

    // hopefully this fixes the ir position
    //WPAD_SetVRes(WPAD_CHAN_0,screenWidth,screenHeight);
    
    char robot_plist_path[278];
    
    snprintf(robot_plist_path, sizeof(robot_plist_path), "%s/%s/%s", launch_dir, RESOURCES_FOLDER, "robot.plist");
    parsePlist(robot_plist_path, &robot_animations);

    output_log("Loaded %d animations\n", robot_animations.animCount);
    for (int i = 0; i < robot_animations.animCount; i++) {
        output_log("Animation %s: %d frames\n",
               robot_animations.animations[i].name,
               robot_animations.animations[i].frameCount);
    }
  //

    full_init_variables();
    while(WHBProcIsRunning()) {
        switch (gameRoutine) {
            case ROUTINE_MENU:
                if (menu_loop()) goto Exit;
                break;
            case ROUTINE_GAME:
                if(game_loop()) goto Exit;
                break;
        }
    }
Exit:
Mix_CloseAudio();
    ExitGame();
  WHBProcShutdown();
    return 0;
}

static FILE *log_file = NULL;

static void ensure_log_file(void) {
    if (log_file) return;  // already open

    // Initialize SD/USB filesystem
   // if (!fatInitDefault()) return;

    char log_filename[278];
    snprintf(log_filename, sizeof(log_filename), "%s/%s", launch_dir, "output.txt");
    
    log_file = fopen(log_filename, "a");
}

static void close_log_file(void) {
    if (log_file) {
        fclose(log_file);
        log_file = NULL;
    }
}

int output_log(const char *fmt, ...) {
    ensure_log_file();

    if (!log_file) return 0; // failed to open log

    va_list args1, args2;
    int ret;

    va_start(args1, fmt);
    va_copy(args2, args1);  // duplicate args for two outputs

    // Output to log file
    ensure_log_file();
    if (log_file) {
        ret = vfprintf(log_file, fmt, args1);
        fflush(log_file);
    }

    // Output to console (stdout)
    ret = vprintf(fmt, args2);
    
    va_end(args2);
    va_end(args1);

    return ret;
}

static void ExitGame(void) {
    unload_spritesheet();

    close_log_file();

    // Deinitialize GRRLIB & Video
    GRRLIB_Exit();

    // Exit application
    exit(0);
}

#define SPR_ECID_U        924
bool is_dolphin() {        
    return (mfspr(SPR_ECID_U) == 0x0d96e200);
}

unsigned long allocation = 0;

#ifdef REPORT_LEAKS

#ifdef malloc
    #undef malloc
#endif
#ifdef realloc
    #undef realloc
#endif
#ifdef free
    #undef free
#endif
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct AllocInfo {
    void* ptr;
    size_t size;
    const char* file;
    int line;
    struct AllocInfo* next;
} AllocInfo;

static AllocInfo* allocList = NULL;

void add_alloc(void* ptr, size_t size, const char* file, int line) {
    AllocInfo* info = (AllocInfo*)malloc(sizeof(AllocInfo));
    info->ptr = ptr;
    info->size = size;
    info->file = file;
    info->line = line;
    info->next = allocList;
    allocList = info;
}

void remove_alloc(void* ptr) {
    AllocInfo** current = &allocList;
    while (*current) {
        if ((*current)->ptr == ptr) {
            AllocInfo* toDelete = *current;
            *current = toDelete->next;
            free(toDelete);
            return;
        }
        current = &(*current)->next;
    }
}

void* dbg_malloc(size_t size, const char* file, int line) {
    void* ptr = malloc(size);
    if (ptr) add_alloc(ptr, size, file, line);
    //printf("[malloc] %zu bytes at %p (%s:%d)\n", size, ptr, file, line);
    return ptr;
}

void dbg_free(void* ptr, const char* file, int line) {
    remove_alloc(ptr);
    //printf("[free] %p (%s:%d)\n", ptr, file, line);
    free(ptr);
}

void* dbg_realloc(void* ptr, size_t size, const char* file, int line) {
    void *old_ptr = ptr;
    void* new_ptr = realloc(ptr, size);
    if (new_ptr) {
        remove_alloc(old_ptr);  // old one
        add_alloc(new_ptr, size, file, line);  // new one
    }
    //printf("[realloc] %p -> %p (%zu bytes, %s:%d)\n",
    //       old_ptr, new_ptr, size, file, line);
    return new_ptr;
}

void report_leaks(void) {
    AllocInfo* current = allocList;
    while (current) {
        printf("[LEAK] %zu bytes at %p allocated in %s:%d\n",
               current->size, current->ptr,
               current->file, current->line);
        current = current->next;
    }
}
#ifndef malloc
    #define malloc(x) dbg_malloc(x, __FILE__, __LINE__)
#endif
#ifndef realloc
    #define realloc(p, s)   dbg_realloc(p, s, __FILE__, __LINE__)
#endif
#ifndef free
    #define free(x)   dbg_free(x, __FILE__, __LINE__)
#endif

#endif
