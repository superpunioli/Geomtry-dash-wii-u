#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>
#include <math.h>
#include <time.h>

#include <coreinit/coreinit.h>
#include <whb/proc.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_mixer.h>
#include <SDL2/SDL_image.h>

SDL_Window* window = NULL;
SDL_Renderer* renderer = NULL;
SDL_GameController* controller = NULL;

float playerX = 250.0f;
float playerY = 490.0f;
float playerSize = 60.0f;
float playerVelocityY = 0.0f;
float gravity = 0.65f;
float jumpForce = -13.5f;
bool isGrounded = true;

// --- ICON KIT ---
struct CuboIcono {
    SDL_Texture* base;
    SDL_Texture* detalle;
};

#define TOTAL_CUBOS 3
CuboIcono kitCubos[TOTAL_CUBOS];
int cuboActual = 0;

SDL_Color paletaColores[] = {
    {125, 255, 0, 255},   // Verde clásico GD
    {0, 255, 255, 255},   // Cian
    {255, 220, 0, 255},   // Amarillo
    {255, 50, 50, 255},   // Rojo
    {180, 0, 255, 255},   // Morado
    {255, 255, 255, 255}  // Blanco
};
int totalColores = 6;
int colorPrimario = 0;
int colorSecundario = 1;

void cargar_icon_kit() {
    kitCubos[0].base    = IMG_LoadTexture(renderer, "sd:/wiiu/apps/GeometryDash/cubo1_base.png");
    kitCubos[0].detalle = IMG_LoadTexture(renderer, "sd:/wiiu/apps/GeometryDash/cubo1_detalle.png");

    kitCubos[1].base    = IMG_LoadTexture(renderer, "sd:/wiiu/apps/GeometryDash/cubo2_base.png");
    kitCubos[1].detalle = IMG_LoadTexture(renderer, "sd:/wiiu/apps/GeometryDash/cubo2_detalle.png");

    kitCubos[2].base    = IMG_LoadTexture(renderer, "sd:/wiiu/apps/GeometryDash/cubo3_base.png");
    kitCubos[2].detalle = IMG_LoadTexture(renderer, "sd:/wiiu/apps/GeometryDash/cubo3_detalle.png");
}

void dibujar_jugador() {
    SDL_Rect playerRect = {(int)playerX, (int)playerY, (int)playerSize, (int)playerSize};
    CuboIcono actual = kitCubos[cuboActual];

    if (actual.base != NULL && actual.detalle != NULL) {
        SDL_SetTextureColorMod(actual.base, paletaColores[colorPrimario].r, paletaColores[colorPrimario].g, paletaColores[colorPrimario].b);
        SDL_RenderCopy(renderer, actual.base, NULL, &playerRect);

        SDL_SetTextureColorMod(actual.detalle, paletaColores[colorSecundario].r, paletaColores[colorSecundario].g, paletaColores[colorSecundario].b);
        SDL_RenderCopy(renderer, actual.detalle, NULL, &playerRect);
    } else {
        SDL_SetRenderDrawColor(renderer, paletaColores[colorPrimario].r, paletaColores[colorPrimario].g, paletaColores[colorPrimario].b, 255);
        SDL_RenderFillRect(renderer, &playerRect);

        SDL_Rect innerRect = {(int)playerX + 12, (int)playerY + 12, (int)playerSize - 24, (int)playerSize - 24};
        SDL_SetRenderDrawColor(renderer, paletaColores[colorSecundario].r, paletaColores[colorSecundario].g, paletaColores[colorSecundario].b, 255);
        SDL_RenderFillRect(renderer, &innerRect);
    }
}

void update_player_physics() {
    if (!isGrounded) {
        playerVelocityY += gravity;
    }
    playerY += playerVelocityY;

    if (playerY >= 550.0f - playerSize) {
        playerY = 550.0f - playerSize;
        playerVelocityY = 0.0f;
        isGrounded = true;
    }
}

void player_jump() {
    if (isGrounded) {
        playerVelocityY = jumpForce;
        isGrounded = false;
    }
}

bool game_loop() {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) {
            return true;
        }
        if (event.type == SDL_FINGERDOWN || event.type == SDL_KEYDOWN) {
            player_jump();
        }
        if (event.type == SDL_CONTROLLERBUTTONDOWN) {
            if (event.cbutton.button == SDL_CONTROLLER_BUTTON_A) {
                player_jump();
            }
            if (event.cbutton.button == SDL_CONTROLLER_BUTTON_X) {
                cuboActual = (cuboActual + 1) % TOTAL_CUBOS;
            }
            if (event.cbutton.button == SDL_CONTROLLER_BUTTON_Y) {
                colorPrimario = (colorPrimario + 1) % totalColores;
            }
            if (event.cbutton.button == SDL_CONTROLLER_BUTTON_B) {
                colorSecundario = (colorSecundario + 1) % totalColores;
            }
        }
    }

    update_player_physics();

    SDL_SetRenderDrawColor(renderer, 0, 120, 255, 255);
    SDL_RenderClear(renderer);

    SDL_Rect floorRect = {0, 550, 1280, 170};
    SDL_SetRenderDrawColor(renderer, 0, 200, 80, 255);
    SDL_RenderFillRect(renderer, &floorRect);

    dibujar_jugador();

    SDL_RenderPresent(renderer);
    SDL_Delay(16);

    return false;
}

int main(int argc, char **argv) {
    WHBProcInit();
    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_AUDIO);
    IMG_Init(IMG_INIT_PNG);
    Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048);

    window = SDL_CreateWindow("Geometry Dash Wii U", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, 0);
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);

    cargar_icon_kit();

    if (SDL_NumJoysticks() > 0 && SDL_IsGameController(0)) {
        controller = SDL_GameControllerOpen(0);
    }

    while (WHBProcIsRunning()) {
        if (game_loop()) {
            break;
        }
    }

    if (controller) SDL_GameControllerClose(controller);
    Mix_CloseAudio();
    IMG_Quit();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    WHBProcShutdown();
    return 0;
}
