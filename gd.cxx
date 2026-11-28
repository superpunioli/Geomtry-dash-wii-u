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

SDL_Window* window = NULL;
SDL_Renderer* renderer = NULL;

float playerX = 250.0f;
float playerY = 490.0f;
float playerSize = 60.0f;
float playerVelocityY = 0.0f;
float gravity = 0.65f;
float jumpForce = -13.5f;
bool isGrounded = true;

SDL_Color paletaColores[] = {
    {125, 255, 0, 255},   // Verde
    {0, 255, 255, 255},   // Cian
    {255, 220, 0, 255},   // Amarillo
    {255, 50, 50, 255},   // Rojo
    {180, 0, 255, 255},   // Morado
    {255, 255, 255, 255}  // Blanco
};
int totalColores = 6;
int colorPrimario = 0;
int colorSecundario = 1;

void dibujar_jugador() {
    SDL_Rect playerRect = {(int)playerX, (int)playerY, (int)playerSize, (int)playerSize};
    SDL_SetRenderDrawColor(renderer, paletaColores[colorPrimario].r, paletaColores[colorPrimario].g, paletaColores[colorPrimario].b, 255);
    SDL_RenderFillRect(renderer, &playerRect);

    SDL_Rect innerRect = {(int)playerX + 12, (int)playerY + 12, (int)playerSize - 24, (int)playerSize - 24};
    SDL_SetRenderDrawColor(renderer, paletaColores[colorSecundario].r, paletaColores[colorSecundario].g, paletaColores[colorSecundario].b, 255);
    SDL_RenderFillRect(renderer, &innerRect);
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
        // Tocar la pantalla salta; tocar arriba a la derecha cambia colores
        if (event.type == SDL_FINGERDOWN) {
            if (event.tfinger.x > 0.8f && event.tfinger.y < 0.2f) {
                colorPrimario = (colorPrimario + 1) % totalColores;
                colorSecundario = (colorSecundario + 1) % totalColores;
            } else {
                player_jump();
            }
        }
        if (event.type == SDL_KEYDOWN) {
            if (event.key.keysym.sym == SDLK_SPACE) player_jump();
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
#ifdef __WIIU__
    WHBProcInit();
#endif
    SDL_Init(SDL_INIT_VIDEO);

    window = SDL_CreateWindow("Geometry Dash", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_FULLSCREEN);
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);

#ifdef __WIIU__
    while (WHBProcIsRunning()) {
#else
    while (true) {
#endif
        if (game_loop()) break;
    }

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
#ifdef __WIIU__
    WHBProcShutdown();
#endif
    return 0;
}
