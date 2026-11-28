#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>
#include <math.h>
#include <time.h>

#ifdef __WIIU__
#include <coreinit/coreinit.h>
#include <whb/proc.h>
#endif

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>

SDL_Window* window = NULL;
SDL_Renderer* renderer = NULL;

SDL_Texture* texCuboBase = NULL;
SDL_Texture* texCuboDetalle = NULL;

float playerX = 250.0f;
float playerY = 490.0f;
float playerSize = 65.0f;
float playerVelocityY = 0.0f;
float playerAngle = 0.0f;
float gravity = 0.70f;
float jumpForce = -14.0f;
bool isGrounded = true;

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

void cargar_texturas() {
#ifdef __WIIU__
    texCuboBase    = IMG_LoadTexture(renderer, "sd:/wiiu/apps/GeometryDash/player_01_001.png");
    texCuboDetalle = IMG_LoadTexture(renderer, "sd:/wiiu/apps/GeometryDash/player_01_2_001.png");
#else
    texCuboBase    = IMG_LoadTexture(renderer, "/storage/emulated/0/iconos/player_01_001.png");
    texCuboDetalle = IMG_LoadTexture(renderer, "/storage/emulated/0/iconos/player_01_2_001.png");
#endif
}

void dibujar_jugador() {
    SDL_Rect playerRect = {(int)playerX, (int)playerY, (int)playerSize, (int)playerSize};

    if (texCuboBase != NULL && texCuboDetalle != NULL) {
        SDL_SetTextureColorMod(texCuboBase, paletaColores[colorPrimario].r, paletaColores[colorPrimario].g, paletaColores[colorPrimario].b);
        SDL_RenderCopyEx(renderer, texCuboBase, NULL, &playerRect, playerAngle, NULL, SDL_FLIP_NONE);

        SDL_SetTextureColorMod(texCuboDetalle, paletaColores[colorSecundario].r, paletaColores[colorSecundario].g, paletaColores[colorSecundario].b);
        SDL_RenderCopyEx(renderer, texCuboDetalle, NULL, &playerRect, playerAngle, NULL, SDL_FLIP_NONE);
    } else {
        SDL_SetRenderDrawColor(renderer, paletaColores[colorPrimario].r, paletaColores[colorPrimario].g, paletaColores[colorPrimario].b, 255);
        SDL_RenderFillRect(renderer, &playerRect);
    }
}

void update_player_physics() {
    if (!isGrounded) {
        playerVelocityY += gravity;
        playerAngle += 7.2f;
    }
    playerY += playerVelocityY;

    if (playerY >= 550.0f - playerSize) {
        playerY = 550.0f - playerSize;
        playerVelocityY = 0.0f;
        isGrounded = true;
        playerAngle = roundf(playerAngle / 90.0f) * 90.0f;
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
        if (event.type == SDL_QUIT) return true;
        if (event.type == SDL_FINGERDOWN) {
            if (event.tfinger.x > 0.8f && event.tfinger.y < 0.2f) {
                colorPrimario = (colorPrimario + 1) % totalColores;
                colorSecundario = (colorSecundario + 1) % totalColores;
            } else {
                player_jump();
            }
        }
        if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_SPACE) {
            player_jump();
        }
    }

    update_player_physics();

    SDL_SetRenderDrawColor(renderer, 0, 102, 255, 255);
    SDL_RenderClear(renderer);

    SDL_Rect floorRect = {0, 550, 1280, 170};
    SDL_SetRenderDrawColor(renderer, 0, 60, 180, 255);
    SDL_RenderFillRect(renderer, &floorRect);

    SDL_Rect lineRect = {0, 550, 1280, 4};
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderFillRect(renderer, &lineRect);

    dibujar_jugador();

    SDL_RenderPresent(renderer);
    SDL_Delay(16);
    return false;
}

int main(int argc, char **argv) {
#ifdef __WIIU__
    WHBProcInit();
#endif
    SDL_Init(SDL_INIT_VIDEO);
    IMG_Init(IMG_INIT_PNG);

    window = SDL_CreateWindow("Geometry Dash", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_FULLSCREEN);
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);

    cargar_texturas();

#ifdef __WIIU__
    while (WHBProcIsRunning()) {
#else
    while (true) {
#endif
        if (game_loop()) break;
    }

    if (texCuboBase) SDL_DestroyTexture(texCuboBase);
    if (texCuboDetalle) SDL_DestroyTexture(texCuboDetalle);
    IMG_Quit();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
#ifdef __WIIU__
    WHBProcShutdown();
#endif
    return 0;
    }
