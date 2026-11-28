cpp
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
#include <SDL2/SDL_mixer.h>

SDL_Window* window = NULL;
SDL_Renderer* renderer = NULL;

SDL_Texture* texCuboBase = NULL;
SDL_Texture* texCuboDetalle = NULL;
Mix_Music* musicaNivel = NULL;

float playerX = 250.0f;
float playerY = 490.0f;
float playerSize = 65.0f;
float playerVelocityY = 0.0f;
float playerAngle = 0.0f;
float gravity = 0.72f;
float jumpForce = -14.2f;
bool isGrounded = true;
bool holdingJump = false;

#define NUM_PINCHOS 4
float pinchosX[NUM_PINCHOS] = {1000.0f, 1550.0f, 2100.0f, 2650.0f};
float velocidadNivel = 9.5f;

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

void cargar_recursos() {
#ifdef __WIIU__
    texCuboBase    = IMG_LoadTexture(renderer, "sd:/wiiu/apps/GeometryDash/player_01_001.png");
    texCuboDetalle = IMG_LoadTexture(renderer, "sd:/wiiu/apps/GeometryDash/player_01_2_001.png");
    musicaNivel    = Mix_LoadMUS("sd:/wiiu/apps/GeometryDash/BackOnTrack.mp3");
#else
    texCuboBase    = IMG_LoadTexture(renderer, "/storage/emulated/0/iconos/player_01_001.png");
    texCuboDetalle = IMG_LoadTexture(renderer, "/storage/emulated/0/iconos/player_01_2_001.png");
    musicaNivel    = Mix_LoadMUS("/storage/emulated/0/songs/BackOnTrack.mp3");
#endif
    if (musicaNivel != NULL) {
        Mix_PlayMusic(musicaNivel, -1);
    }
}

void reiniciar_nivel() {
    playerY = 550.0f - playerSize;
    playerVelocityY = 0.0f;
    playerAngle = 0.0f;
    isGrounded = true;

    pinchosX = 1000.0f;
    pinchosX = 1550.0f;
    pinchosX = 2100.0f;
    pinchosX = 2650.0f;

    if (musicaNivel != NULL) {
        Mix_RewindMusic();
        Mix_PlayMusic(musicaNivel, -1);
    }
}

void dibujar_pincho(int x, int y, int ancho, int alto) {
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    for (int fila = 0; fila < alto; fila++) {
        int margen = (ancho / 2) * (alto - fila) / alto;
        SDL_RenderDrawLine(renderer, x + margen, y + fila, x + ancho - margen, y + fila);
    }
    SDL_SetRenderDrawColor(renderer, 15, 15, 20, 255);
    for (int fila = 6; fila < alto - 3; fila++) {
        int margen = ((ancho / 2) * (alto - fila) / alto) + 4;
        if (x + margen < x + ancho - margen) {
            SDL_RenderDrawLine(renderer, x + margen, y + fila, x + ancho - margen, y + fila);
        }
    }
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

void update_game() {
    if (holdingJump && isGrounded) {
        playerVelocityY = jumpForce;
        isGrounded = false;
    }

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

    SDL_Rect hitboxJugador = {(int)playerX + 14, (int)playerY + 14, (int)playerSize - 28, (int)playerSize - 28};

    for (int i = 0; i < NUM_PINCHOS; i++) {
        pinchosX[i] -= velocidadNivel;
        if (pinchosX[i] < -80.0f) {
            pinchosX[i] = 2200.0f;
        }

        SDL_Rect hitboxPincho = {(int)pinchosX[i] + 20, 550 - 42, 20, 38};
        if (SDL_HasIntersection(&hitboxJugador, &hitboxPincho)) {
            reiniciar_nivel();
            break;
        }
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
                holdingJump = true;
            }
        }
        if (event.type == SDL_FINGERUP) {
            holdingJump = false;
        }
        if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_SPACE) holdingJump = true;
        if (event.type == SDL_KEYUP && event.key.keysym.sym == SDLK_SPACE) holdingJump = false;
    }

    update_game();

    SDL_SetRenderDrawColor(renderer, 0, 115, 255, 255);
    SDL_RenderClear(renderer);

    SDL_Rect floorRect = {0, 550, 1280, 170};
    SDL_SetRenderDrawColor(renderer, 0, 65, 190, 255);
    SDL_RenderFillRect(renderer, &floorRect);

    SDL_Rect lineRect = {0, 550, 1280, 4};
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderFillRect(renderer, &lineRect);

    for (int i = 0; i < NUM_PINCHOS; i++) {
        dibujar_pincho((int)pinchosX[i], 550 - 60, 60, 60);
    }

    dibujar_jugador();

    SDL_RenderPresent(renderer);
    SDL_Delay(16);
    return false;
}

int main(int argc, char **argv) {
#ifdef __WIIU__
    WHBProcInit();
#endif
    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
    IMG_Init(IMG_INIT_PNG);
    Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048);

    window = SDL_CreateWindow("Geometry Dash - Back on Track", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_FULLSCREEN);
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);

    cargar_recursos();

#ifdef __WIIU__
    while (WHBProcIsRunning()) {
#else
    while (true) {
#endif
        if (game_loop()) break;
    }

    if (musicaNivel) Mix_FreeMusic(musicaNivel);
    if (texCuboBase) SDL_DestroyTexture(texCuboBase);
    if (texCuboDetalle) SDL_DestroyTexture(texCuboDetalle);
    Mix_CloseAudio();
    IMG_Quit();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
#ifdef __WIIU__
    WHBProcShutdown();
#endif
    return 0;
}
