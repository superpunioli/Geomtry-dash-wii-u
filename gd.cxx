#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_mixer.h>
#include <vector>
#include <cmath>

#ifdef __WIIU__
#include <romfs-wiiu.h>
#define ASSET_PATH "romfs:/"
#else
#define ASSET_PATH " "
#endif
// --- CONFIGURACION GENERAL ---
const int SCREEN_WIDTH = 1280;
const int SCREEN_HEIGHT = 720;
const float GROUND_Y = 550.0f;
const float GRID_SIZE = 60.0f;

// --- FISICAS (60 FPS) ---
const float MOVE_SPEED = 10.4f;
const float GRAVITY = 0.85f;
const float JUMP_FORCE = -15.5f;
const float PAD_FORCE = -21.5f;
const float ROTATION_SPEED = 7.2f;

// --- TIPOS DE OBJETOS ---
enum ObjectType {
    OBJ_BLOCK = 1,
    OBJ_SPIKE = 2,
    OBJ_PAD = 3,
    OBJ_ORB = 4,
    OBJ_SHIP_PORTAL = 5,
    OBJ_CUBE_PORTAL = 6
};

struct LevelObject {
    float x, y;
    ObjectType type;
    bool triggered = false;
};

// --- VARIABLES DEL JUGADOR ---
float playerX = 300.0f;
float playerY = GROUND_Y - GRID_SIZE;
float playerVelY = 0.0f;
float playerAngle = 0.0f;
bool isGrounded = true;
bool isShipMode = false;
float cameraX = 0.0f;

// --- TEXTURAS Y MUSICA ---
SDL_Texture* texCubo1 = nullptr;
SDL_Texture* texCubo2 = nullptr;
SDL_Texture* texNave1 = nullptr;
SDL_Texture* texNave2 = nullptr;
SDL_Texture* texBloque = nullptr;
SDL_Texture* texPincho = nullptr;
SDL_Texture* texPad = nullptr;
SDL_Texture* texOrbe = nullptr;
SDL_Texture* texPortal = nullptr;
Mix_Music* musicaNivel = nullptr;

std::vector<LevelObject> nivel;

SDL_Texture* cargarTextura(SDL_Renderer* renderer, const char* ruta) {
    SDL_Surface* surf = IMG_Load(ruta);
    if (!surf) return nullptr;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
    SDL_FreeSurface(surf);
    return tex;
}

// --- MAPA COMPLETO DE BACK ON TRACK (0% A 100%) ---
void cargar_mapa_back_on_track() {
    nivel.clear();
    auto add = [](int col, int row, ObjectType t) {
        nivel.push_back({col * GRID_SIZE, GROUND_Y - (row + 1) * GRID_SIZE, t, false});
    };

    // === FASE 1: CUBO INICIAL (0% - 25%) ===
    add(16, 0, OBJ_SPIKE);
    add(24, 0, OBJ_SPIKE);
    
    // Primer Pad Amarillo y plataformas elevadas
    add(32, 0, OBJ_BLOCK); add(33, 0, OBJ_BLOCK);
    add(33, 1, OBJ_PAD);
    add(38, 3, OBJ_BLOCK); add(39, 3, OBJ_BLOCK); add(40, 3, OBJ_BLOCK);
    add(44, 2, OBJ_BLOCK); add(45, 2, OBJ_BLOCK);
    add(49, 1, OBJ_BLOCK); add(50, 1, OBJ_BLOCK);

    // Segundo tramo con Pads en cadena
    add(58, 0, OBJ_SPIKE); add(59, 0, OBJ_SPIKE);
    add(66, 0, OBJ_PAD);
    add(71, 2, OBJ_BLOCK); add(72, 2, OBJ_BLOCK);
    add(72, 3, OBJ_PAD);
    add(77, 5, OBJ_BLOCK); add(78, 5, OBJ_BLOCK); add(79, 5, OBJ_BLOCK);
    add(84, 3, OBJ_BLOCK); add(85, 3, OBJ_BLOCK);
    add(90, 0, OBJ_SPIKE); add(91, 0, OBJ_SPIKE);

    // === FASE 2: ENTRADA A LA NAVE (25% - 45%) ===
    add(100, 0, OBJ_SHIP_PORTAL);

    // Pilares superior e inferior de la nave
    add(110, 0, OBJ_BLOCK); add(110, 1, OBJ_BLOCK);
    add(116, 6, OBJ_BLOCK); add(116, 7, OBJ_BLOCK);
    add(122, 0, OBJ_BLOCK); add(122, 1, OBJ_BLOCK); add(122, 2, OBJ_BLOCK);
    add(128, 5, OBJ_BLOCK); add(128, 6, OBJ_BLOCK); add(128, 7, OBJ_BLOCK);
    add(135, 0, OBJ_BLOCK); add(135, 1, OBJ_BLOCK);
    add(135, 6, OBJ_BLOCK); add(135, 7, OBJ_BLOCK);
    add(143, 2, OBJ_BLOCK); add(144, 2, OBJ_BLOCK);
    add(151, 5, OBJ_BLOCK); add(152, 5, OBJ_BLOCK);

    // === FASE 3: CUBO CON ORBES Y ESCALERAS (45% - 75%) ===
    add(162, 0, OBJ_CUBE_PORTAL);

    add(170, 0, OBJ_SPIKE);
    add(176, 0, OBJ_BLOCK); add(177, 0, OBJ_BLOCK);
    add(181, 1, OBJ_BLOCK); add(182, 1, OBJ_BLOCK);
    add(186, 2, OBJ_BLOCK); add(187, 2, OBJ_BLOCK);
    
    // Salto con Orbe Amarillo
    add(192, 2, OBJ_ORB);
    add(196, 2, OBJ_BLOCK); add(197, 2, OBJ_BLOCK); add(198, 2, OBJ_BLOCK);
    add(198, 3, OBJ_SPIKE);

    // Doble Orbe
    add(205, 1, OBJ_ORB);
    add(210, 2, OBJ_ORB);
    add(215, 3, OBJ_BLOCK); add(216, 3, OBJ_BLOCK);
    add(221, 1, OBJ_BLOCK); add(222, 1, OBJ_BLOCK);
    add(222, 2, OBJ_PAD);
    add(228, 4, OBJ_BLOCK); add(229, 4, OBJ_BLOCK); add(230, 4, OBJ_BLOCK);

    // === FASE 4: SEGUNDA NAVE FINAL (75% - 90%) ===
    add(240, 0, OBJ_SHIP_PORTAL);

    add(248, 0, OBJ_BLOCK); add(248, 1, OBJ_BLOCK); add(248, 2, OBJ_BLOCK);
    add(255, 5, OBJ_BLOCK); add(255, 6, OBJ_BLOCK); add(255, 7, OBJ_BLOCK);
    add(262, 1, OBJ_BLOCK); add(263, 1, OBJ_BLOCK);
    add(269, 4, OBJ_BLOCK); add(270, 4, OBJ_BLOCK);
    add(276, 0, OBJ_BLOCK); add(276, 1, OBJ_BLOCK);
    add(276, 6, OBJ_BLOCK); add(276, 7, OBJ_BLOCK);

    // === FASE 5: RECTA FINAL CUBO (90% - 100%) ===
    add(286, 0, OBJ_CUBE_PORTAL);

    add(294, 0, OBJ_SPIKE); add(295, 0, OBJ_SPIKE);
    add(302, 0, OBJ_PAD);
    add(307, 2, OBJ_BLOCK); add(308, 2, OBJ_BLOCK);
    add(312, 3, OBJ_ORB);
    add(317, 4, OBJ_BLOCK); add(318, 4, OBJ_BLOCK); add(319, 4, OBJ_BLOCK);
    add(326, 0, OBJ_SPIKE); add(327, 0, OBJ_SPIKE);
    add(335, 0, OBJ_PAD);
    // Portal final (meta)
    add(345, 0, OBJ_CUBE_PORTAL);
}

void reiniciar_nivel() {
    cameraX = 0.0f;
    playerY = GROUND_Y - GRID_SIZE;
    playerVelY = 0.0f;
    playerAngle = 0.0f;
    isGrounded = true;
    isShipMode = false;

    for (auto& obj : nivel) obj.triggered = false;

    if (musicaNivel != nullptr) {
        Mix_RewindMusic();
        Mix_PlayMusic(musicaNivel, 0);
    }
}

bool hayColision(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh) {
    return (ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by);
}

int main(int argc, char* argv[]) {
    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
    IMG_Init(IMG_INIT_PNG);
    Mix_Init(MIX_INIT_MP3 | MIX_INIT_OGG);
    Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048);

    SDL_Window* window = SDL_CreateWindow("GD - Back on Track", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, SCREEN_WIDTH, SCREEN_HEIGHT, 0);
    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);

    // 1. CARGAR CUBO Y NAVE (2 CAPAS)
    texCubo1 = cargarTextura(renderer, "/storage/emulated/0/iconos/player_01_001.png");
    texCubo2 = cargarTextura(renderer, "/storage/emulated/0/iconos/player_01_2_001.png");
    texNave1 = cargarTextura(renderer, "/storage/emulated/0/iconos/ship_01_001.png");
    texNave2 = cargarTextura(renderer, "/storage/emulated/0/iconos/ship_01_2_001.png");

    if (texCubo1) SDL_SetTextureColorMod(texCubo1, 0, 255, 0);
    if (texCubo2) SDL_SetTextureColorMod(texCubo2, 0, 210, 255);
    if (texNave1) SDL_SetTextureColorMod(texNave1, 0, 255, 0);
    if (texNave2) SDL_SetTextureColorMod(texNave2, 0, 210, 255);

    texBloque = cargarTextura(renderer, "/storage/emulated/0/iconos/bloque.png");
    texPincho = cargarTextura(renderer, "/storage/emulated/0/iconos/pincho.png");
    texPad    = cargarTextura(renderer, "/storage/emulated/0/iconos/pad.png");
    texOrbe   = cargarTextura(renderer, "/storage/emulated/0/iconos/orbe.png");
    texPortal = cargarTextura(renderer, "/storage/emulated/0/iconos/portal.png");

    // 2. CARGAR MUSICA
    musicaNivel = Mix_LoadMUS("/storage/emulated/0/songs/BackOnTrack.mp3");

    cargar_mapa_back_on_track();
    reiniciar_nivel();

    bool running = true;
    bool holdingJump = false;
    bool justPressedJump = false;

    while (running) {
        justPressedJump = false;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            if (e.type == SDL_FINGERDOWN || e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_KEYDOWN) {
                if (!holdingJump) justPressedJump = true;
                holdingJump = true;
            }
            if (e.type == SDL_FINGERUP || e.type == SDL_MOUSEBUTTONUP || e.type == SDL_KEYUP) {
                holdingJump = false;
            }
        }

        // --- AVANCE ---
        cameraX += MOVE_SPEED;
        float worldPlayerX = cameraX + playerX;

        // Reiniciar al llegar al final del nivel (columna 350)
        if (worldPlayerX > 350 * GRID_SIZE) {
            reiniciar_nivel();
            continue;
        }

        // --- FISICAS DEL JUGADOR ---
        if (!isShipMode) {
            if (holdingJump && isGrounded) {
                playerVelY = JUMP_FORCE;
                isGrounded = false;
            }
            playerVelY += GRAVITY;
            playerY += playerVelY;

            if (!isGrounded) {
                playerAngle += ROTATION_SPEED;
            }
        } else {
            if (holdingJump) playerVelY -= 0.75f;
            else playerVelY += 0.65f;

            if (playerVelY < -9.0f) playerVelY = -9.0f;
            if (playerVelY > 9.0f) playerVelY = 9.0f;

            playerY += playerVelY;
            playerAngle = playerVelY * 2.5f;

            if (playerY < 50.0f) {
                playerY = 50.0f;
                playerVelY = 0.0f;
            }
        }

        // Suelo principal
        if (playerY >= GROUND_Y - GRID_SIZE) {
            playerY = GROUND_Y - GRID_SIZE;
            playerVelY = 0.0f;
            isGrounded = true;
            if (!isShipMode) {
                playerAngle = std::round(playerAngle / 90.0f) * 90.0f;
            }
        } else {
            isGrounded = false;
        }

        // --- COLISIONES ---
        for (auto& obj : nivel) {
            if (obj.x < worldPlayerX - 200 || obj.x > worldPlayerX + 200) continue;

            if (obj.type == OBJ_SPIKE) {
                if (hayColision(worldPlayerX + 12, playerY + 12, GRID_SIZE - 24, GRID_SIZE - 24,
                                obj.x + 18, obj.y + 18, GRID_SIZE - 36, GRID_SIZE - 24)) {
                    reiniciar_nivel();
                    break;
                }
            }
            else if (obj.type == OBJ_BLOCK) {
                if (hayColision(worldPlayerX, playerY, GRID_SIZE, GRID_SIZE, obj.x, obj.y, GRID_SIZE, GRID_SIZE)) {
                    if (playerVelY >= 0 && (playerY + GRID_SIZE - playerVelY) <= obj.y + 15) {
                        playerY = obj.y - GRID_SIZE;
                        playerVelY = 0.0f;
                        isGrounded = true;

if (!isShipMode) playerAngle = std::round(playerAngle / 90.0f) * 90.0f;
} else if (!isShipMode) {
reiniciar_nivel();
break;
}
}
}
else if (obj.type == OBJ_PAD && !obj.triggered) {
if (hayColision(worldPlayerX, playerY, GRID_SIZE, GRID_SIZE, obj.x, obj.y + 30, GRID_SIZE, 30)) {
playerVelY = PAD_FORCE;
isGrounded = false;
obj.triggered = true;
}
}
else if (obj.type == OBJ_ORB && !obj.triggered && justPressedJump) {
if (hayColision(worldPlayerX - 10, playerY - 10, GRID_SIZE + 20, GRID_SIZE + 20,
obj.x, obj.y, GRID_SIZE, GRID_SIZE)) {
playerVelY = JUMP_FORCE;
isGrounded = false;
obj.triggered = true;
}
}
else if (obj.type == OBJ_SHIP_PORTAL) {
if (hayColision(worldPlayerX, playerY, GRID_SIZE, GRID_SIZE, obj.x, obj.y - 60, GRID_SIZE, GRID_SIZE * 3)) {
isShipMode = true;
}
}
else if (obj.type == OBJ_CUBE_PORTAL) {
if (hayColision(worldPlayerX, playerY, GRID_SIZE, GRID_SIZE, obj.x, obj.y - 60, GRID_SIZE, GRID_SIZE * 3)) {
isShipMode = false;
}
}
}
// --- DIBUJADO CON CAMBIO DE COLOR POR FASE ---
int colActual = (int)(worldPlayerX / GRID_SIZE);
if (colActual < 100) {
SDL_SetRenderDrawColor(renderer, 30, 110, 220, 255);  // Fase 1: Azul clasico
} else if (colActual < 162) {
SDL_SetRenderDrawColor(renderer, 110, 40, 190, 255);  // Fase 2 (Nave): Morado
} else if (colActual < 240) {
SDL_SetRenderDrawColor(renderer, 210, 80, 40, 255);   // Fase 3 (Orbes): Naranja
} else {
SDL_SetRenderDrawColor(renderer, 25, 130, 180, 255);  // Fase Final: Azul turquesa
}
SDL_RenderClear(renderer);
// Suelo
SDL_SetRenderDrawColor(renderer, 15, 45, 110, 255);
SDL_Rect groundRect = {0, (int)GROUND_Y, SCREEN_WIDTH, SCREEN_HEIGHT - (int)GROUND_Y};
SDL_RenderFillRect(renderer, &groundRect);
SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
SDL_RenderDrawLine(renderer, 0, (int)GROUND_Y, SCREEN_WIDTH, (int)GROUND_Y);
// Objetos del nivel
for (const auto& obj : nivel) {
float screenX = obj.x - cameraX;
if (screenX < -GRID_SIZE || screenX > SCREEN_WIDTH) continue;
SDL_Rect dst = {(int)screenX, (int)obj.y, (int)GRID_SIZE, (int)GRID_SIZE};
SDL_Texture* texActual = nullptr;
switch (obj.type) {
case OBJ_BLOCK: texActual = texBloque; break;
case OBJ_SPIKE: texActual = texPincho; break;
case OBJ_PAD:   texActual = texPad;    break;
case OBJ_ORB:   texActual = texOrbe;   break;
case OBJ_SHIP_PORTAL:
case OBJ_CUBE_PORTAL:
texActual = texPortal;
dst.y -= GRID_SIZE;
dst.h = GRID_SIZE * 3;
break;
}
if (texActual != nullptr) {
SDL_RenderCopy(renderer, texActual, nullptr, &dst);
} else {
if (obj.type == OBJ_SPIKE) {
int x1 = dst.x, y1 = dst.y + dst.h;
int x2 = dst.x + dst.w / 2, y2 = dst.y;
int x3 = dst.x + dst.w, y3 = dst.y + dst.h;
SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
SDL_RenderDrawLine(renderer, x1, y1, x2, y2);
SDL_RenderDrawLine(renderer, x2, y2, x3, y3);
SDL_RenderDrawLine(renderer, x1, y1, x3, y3);
}
else if (obj.type == OBJ_BLOCK) {
SDL_SetRenderDrawColor(renderer, 10, 15, 35, 255);
SDL_RenderFillRect(renderer, &dst);
SDL_SetRenderDrawColor(renderer, 180, 220, 255, 255);
SDL_RenderDrawRect(renderer, &dst);
}
else if (obj.type == OBJ_PAD) {
SDL_Rect padRect = {dst.x + 8, dst.y + dst.h - 15, dst.w - 16, 15};
SDL_SetRenderDrawColor(renderer, 255, 230, 0, 255);
SDL_RenderFillRect(renderer, &padRect);
}
else if (obj.type == OBJ_ORB) {
SDL_Rect orbeOut = {dst.x + 10, dst.y + 10, dst.w - 20, dst.h - 20};
SDL_SetRenderDrawColor(renderer, 255, 230, 0, 255);
SDL_RenderDrawRect(renderer, &dst);
SDL_RenderFillRect(renderer, &orbeOut);
}
else {
SDL_SetRenderDrawColor(renderer, obj.type == OBJ_SHIP_PORTAL ? 255 : 50, 80, 200, 255);
SDL_RenderFillRect(renderer, &dst);
}
}
}
// Jugador (Cubo o Nave de 2 capas)
SDL_Rect playerRect = {(int)playerX, (int)playerY, (int)GRID_SIZE, (int)GRID_SIZE};
if (!isShipMode && texCubo1 != nullptr) {
SDL_RenderCopyEx(renderer, texCubo1, nullptr, &playerRect, playerAngle, nullptr, SDL_FLIP_NONE);
if (texCubo2 != nullptr) {
SDL_RenderCopyEx(renderer, texCubo2, nullptr, &playerRect, playerAngle, nullptr, SDL_FLIP_NONE);
}
} else if (isShipMode && texNave1 != nullptr) {
SDL_Rect shipRect = {(int)playerX - 15, (int)playerY + 6, 90, 56};
SDL_RenderCopyEx(renderer, texNave1, nullptr, &shipRect, playerAngle, nullptr, SDL_FLIP_NONE);
if (texNave2 != nullptr) {
SDL_RenderCopyEx(renderer, texNave2, nullptr, &shipRect, playerAngle, nullptr, SDL_FLIP_NONE);
}
} else {
SDL_SetRenderDrawColor(renderer, isShipMode ? 255 : 50, isShipMode ? 100 : 255, 50, 255);
SDL_RenderFillRect(renderer, &playerRect);
}
SDL_RenderPresent(renderer);
}
// Limpieza
Mix_FreeMusic(musicaNivel);
SDL_DestroyTexture(texCubo1);
SDL_DestroyTexture(texCubo2);
SDL_DestroyTexture(texNave1);
SDL_DestroyTexture(texNave2);
SDL_DestroyTexture(texBloque);
SDL_DestroyTexture(texPincho);
SDL_DestroyTexture(texPad);
SDL_DestroyTexture(texOrbe);
SDL_DestroyTexture(texPortal);
SDL_DestroyRenderer(renderer);
SDL_DestroyWindow(window);
Mix_CloseAudio();
Mix_Quit();
IMG_Quit();
SDL_Quit();
return 0;
}
