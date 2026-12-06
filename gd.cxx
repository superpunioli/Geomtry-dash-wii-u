#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_mixer.h>
#include <vector>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <utility>
#include <unordered_map>
#include <dirent.h>
#include <zlib.h>

#ifdef __WIIU__
#include <romfs-wiiu.h>
#define ASSET_PATH  "romfs:/iconos/"
#define PORTAL_PATH "romfs:/portales/"
#define OBJECT_PATH "romfs:/objetos/"
#define SONG_PATH   "romfs:/songs/"
#define LEVEL_PATH  "romfs:/niveles/"
#define FACE_PATH   "romfs:/caras/"
#define BACKGROUND_PATH "romfs:/fondos/"
#define EFFECT_PATH "romfs:/efectos/"
#define LOGO_PATH   "romfs:/logo/"
#define BOTON_PATH  "romfs:/botones/"
#else
#define ASSET_PATH  "/storage/emulated/0/romfs/iconos/"
#define PORTAL_PATH "/storage/emulated/0/romfs/portales/"
#define OBJECT_PATH "/storage/emulated/0/romfs/objetos/"
#define SONG_PATH   "/storage/emulated/0/romfs/songs/"
#define LEVEL_PATH  "/storage/emulated/0/romfs/niveles/"
#define FACE_PATH   "/storage/emulated/0/romfs/caras/"
#define BACKGROUND_PATH "/storage/emulated/0/romfs/fondos/"
#define EFFECT_PATH "/storage/emulated/0/romfs/efectos/"
#define LOGO_PATH   "/storage/emulated/0/romfs/logo/"
#define BOTON_PATH  "/storage/emulated/0/romfs/botones/"
#endif

const int SCREEN_WIDTH = 1280;
const int SCREEN_HEIGHT = 720;
const float GROUND_Y = 550.0f;
const float CEILING_Y = 15.0f; // techo del modo nave (antes 50: ahora hay 35 px mas de espacio)
const float GRID_SIZE = 60.0f;
// Con la gravedad invertida la física corre "en espejo" respecto al centro del pasillo
// (entre el suelo y el techo): y_espejo = ESPEJO_Y - y - alto.
const float ESPEJO_Y = CEILING_Y + GROUND_Y;
float LEVEL_END_X = 345.0f * GRID_SIZE;
// Espacio de salida después del último objeto para evitar finales prematuros.
const float LEVEL_END_MARGIN = 50.0f * GRID_SIZE;

const float MOVE_SPEED = 10.4f;
const float GRAVITY = 1.65f;
const float JUMP_FORCE = -21.2f;
const float PAD_FORCE = -30.0f; // Impulso fuerte de pad amarillo, distinto al salto normal.
// Nave estilo 2.2 (valores de GD en unidades/tick pasados a pixeles; ver boomlings.dev):
// velocidad maxima 8 hacia arriba (pulsando) y 6.4 hacia abajo (soltando), con aceleracion
// proporcional (subir = gravedad, bajar = 0.8 x gravedad). Los ajustes finos van aqui.
const float SHIP_MAX_UP    = 10.5f;
const float SHIP_MAX_DOWN  = 8.4f;
const float SHIP_ACCEL_UP  = 1.25f;
const float SHIP_ACCEL_DOWN = 0.85f;
// La bola mide lo mismo que el cubo: el PNG de la bola tiene un margen transparente, asi que
// se dibuja un poco mas grande para que el circulo visible ocupe los 60 px del cubo.
const float BOLA_ESCALA = 68.0f / 60.0f;
// Bola: subida/bajada mas controlada y respuesta inmediata al cambiar gravedad.
const float BALL_GRAVITY_MULT = 0.55f;
const float BALL_MAX_VEL = 14.0f;
const float BALL_SWITCH_IMPULSE = 4.5f;
const float BALL_ORB_FORCE = -13.0f;      // impulso moderado de orbe en modo bola para no salir disparada
const float BLUE_PAD_FORCE = 10.0f; // Pad azul: velocidad inicial hacia donde cae el jugador tras invertir la gravedad.
const float ROTATION_SPEED = 7.2f;

enum GameState {
    STATE_MENU = 0,
    STATE_PLAYING = 1,
    STATE_GARAGE = 2,
    STATE_LEVELS = 3      // seleccion de nivel (se entra con JUGAR desde el menu principal)
};

enum ObjectType {
    OBJ_BLOCK = 1,
    OBJ_SPIKE = 2,
    OBJ_PAD = 3,
    OBJ_ORB = 4,
    OBJ_SHIP_PORTAL = 5,
    OBJ_CUBE_PORTAL = 6,
    OBJ_ROBOT_PORTAL = 7,
    OBJ_THORN = 8,         // Suelo de espinas que mata (ID 9 y 103), textura ThornPit01.png.
    OBJ_GRAV_NORMAL_PORTAL = 9,   // Portal azul: gravedad normal (ID 10).
    OBJ_GRAV_INV_PORTAL = 10,     // Portal amarillo: gravedad invertida (ID 11).
    OBJ_BALL_PORTAL = 11,         // Portal naranja: modo bola (ID 47).
    OBJ_MIRROR_ON_PORTAL = 12,    // Portal espejo (ID 45): voltea la pantalla.
    OBJ_MIRROR_OFF_PORTAL = 13,   // Portal espejo (ID 46): vuelve la pantalla a la normalidad.
    OBJ_GRAV_PAD = 14,            // Pad azul (ID 67): invierte / normaliza la gravedad.
    OBJ_COIN = 15                 // Moneda secreta (ID 1329) o moneda de usuario (ID 142).
};

// Margen extra de la colision de los portales de gravedad, bola y espejo (antes eran
// justos y a veces se atravesaban sin activarse).
const float PORTAL_MARGEN_X = 22.0f;
const float PORTAL_MARGEN_Y = 30.0f;

struct LevelObject {
    float x, y;
    ObjectType type;
    bool triggered = false;
    bool invertido = false; // Pincho/espinas boca abajo (espinas del techo).
    bool pequeno = false;   // Pincho pequeño (ID 39) o espinas bajas (ID 103).
    int rotacion = 0;       // Hacia dónde apunta el pincho: 0 arriba, 90 derecha, 180 abajo, 270 izquierda.
    bool soporte = false;   // Bloque con otro bloque encima: se dibuja con la textura de soporte.
    bool losa = false;      // Plataforma fina (ID 40). El resto de bloques son siempre bloques enteros.
};

struct LevelInfo {
    std::string nombre;
    std::string rutaArchivo;
    std::string rutaCancion;
    bool esIntegrado;
};

GameState gameState = STATE_MENU;
std::vector<LevelInfo> listaNiveles;
int nivelSeleccionado = 0;

float playerX = 300.0f;
float playerY = GROUND_Y - GRID_SIZE;
float playerVelY = 0.0f;
float playerAngle = 0.0f;
bool isGrounded = true;
bool isShipMode = false;
bool gravedadInvertida = false; // true tras cruzar el portal de gravedad invertida
bool isRobotMode = false;       // (modo robot: aun sin usar, pero el codigo lo consulta)
int  robotJumpFrames = 0;
bool isBallMode = false;        // modo bola: al tocar se invierte la gravedad
bool espejoPantalla = false;    // true tras cruzar el portal espejo
float espejoAnim = 0.0f;        // 0 = normal, 1 = pantalla volteada (animacion del giro)

const int MAX_ROBOT_FRAMES = 14;
float cameraX = 0.0f;
int monedasRecogidas = 0;   // monedas cogidas en este intento (se pierden al morir, como en GD)
int monedasTotal = 0;       // monedas que tiene el nivel
float techoProgreso = 0.0f; // 0 = techo oculto, 1 = techo en su sitio (modo nave)
float cameraY = 0.0f; // desplazamiento vertical de la cámara (>= 0 sube la vista)

bool isPaused = false;
bool levelCompleted = false;
int intentos = 1;
int delayMuerte = 0;
Mix_Chunk* sfxExplosion = nullptr;

SDL_Rect btnMenuPrev     = { 18, 270, 100, 140 };
SDL_Rect btnMenuPlay     = { SCREEN_WIDTH / 2 - 305, 112, 610, 172 };
SDL_Rect btnMenuNext     = { SCREEN_WIDTH - 118, 270, 100, 140 };

// Menu principal (como el del juego original): iconos - jugar - creador y 5 botones abajo.
SDL_Rect btnMainJugar    = { SCREEN_WIDTH / 2 - 110, 235, 220, 220 };
SDL_Rect btnMainIconos   = { SCREEN_WIDTH / 2 - 255, 270, 140, 140 };
SDL_Rect btnMainCreador  = { SCREEN_WIDTH / 2 + 115, 270, 140, 140 };
SDL_Rect rectBotonAbajo(int i) { return SDL_Rect{ SCREEN_WIDTH / 2 + (i - 2) * 118 - 48, 585, 96, 96 }; }
const char* TEXTO_BOTON_ABAJO[5] = { "LOGROS - PROXIMAMENTE", "AJUSTES - PROXIMAMENTE", "ESTADISTICAS - PROXIMAMENTE",
                                     "MUSICA - PROXIMAMENTE", "NOTICIAS - PROXIMAMENTE" };
std::string toastTexto;
int toastFrames = 0;
void mostrarToast(const std::string& t) { toastTexto = t; toastFrames = 100; }

SDL_Rect btnPauseRect    = { SCREEN_WIDTH - 80, 20, 56, 56 };
SDL_Rect btnResumeRect   = { SCREEN_WIDTH / 2 - 210, SCREEN_HEIGHT / 2 - 40, 110, 110 };
SDL_Rect btnRestartRect  = { SCREEN_WIDTH / 2 - 55,  SCREEN_HEIGHT / 2 - 40, 110, 110 };
SDL_Rect btnMenuExitRect = { SCREEN_WIDTH / 2 + 100, SCREEN_HEIGHT / 2 - 40, 110, 110 };

SDL_Texture* texCubo1 = nullptr;
SDL_Texture* texCubo2 = nullptr;
SDL_Texture* texCubo3 = nullptr;          // capa extra sin teñir (nombre_3.png), se dibuja encima
bool cuboSecundariaDetras = false;        // true: la capa _2 va DETRÁS de la principal (orden del GD original)

// Dibuja el cubo con todas sus capas. Si existe nombre_3.png, el icono usa el orden
// original: secundaria (color 2) detrás, principal (color 1, semitransparente) encima
// y la capa extra blanca al final. Sin _3 se mantiene el orden anterior.
void dibujarCuboCapas(SDL_Renderer* r, const SDL_Rect* dst, double angulo) {
    if (!texCubo1) return;
    if (cuboSecundariaDetras) {
        if (texCubo2) SDL_RenderCopyEx(r, texCubo2, nullptr, dst, angulo, nullptr, SDL_FLIP_NONE);
        SDL_RenderCopyEx(r, texCubo1, nullptr, dst, angulo, nullptr, SDL_FLIP_NONE);
    } else {
        SDL_RenderCopyEx(r, texCubo1, nullptr, dst, angulo, nullptr, SDL_FLIP_NONE);
        if (texCubo2) SDL_RenderCopyEx(r, texCubo2, nullptr, dst, angulo, nullptr, SDL_FLIP_NONE);
    }
    if (texCubo3) SDL_RenderCopyEx(r, texCubo3, nullptr, dst, angulo, nullptr, SDL_FLIP_NONE);
}
SDL_Texture* texNave1 = nullptr;
SDL_Texture* texNave2 = nullptr;
SDL_Texture* texBola1 = nullptr;   // bola: capa principal (se tiñe con el color 1)
SDL_Texture* texBola2 = nullptr;   // bola: capa secundaria (color 2)
SDL_Texture* texEscena = nullptr;  // escena completa, para voltearla con el portal espejo
SDL_Texture* texRobTop = nullptr;
// Botones del menu principal (romfs/botones). Si faltan, se dibujan por codigo.
SDL_Texture *texBtnCruz = nullptr, *texBtnJugar = nullptr, *texBtnCreador = nullptr;
SDL_Texture* texBtnAbajo[5] = { nullptr, nullptr, nullptr, nullptr, nullptr };
SDL_Texture* texRobot1 = nullptr;
SDL_Texture* texRobot2 = nullptr;

SDL_Texture* texFondo = nullptr;
SDL_Texture* texSuelo = nullptr;
SDL_Texture* texBloque = nullptr;
SDL_Texture* texPincho = nullptr;
SDL_Texture* texEspinas = nullptr;  // romfs/objetos/ThornPit01.png (suelo que mata)
SDL_Texture* texSoporte = nullptr;  // romfs/objetos/images.png (bloque de soporte)
SDL_Texture* texPad = nullptr;
SDL_Texture* texMoneda = nullptr;    // romfs/objetos/SecretCoin.png (sacada de GJ_GameSheet02)
SDL_Texture* texPadAzul = nullptr;   // YellowJumpPad.png recoloreado a azul (se genera al cargar)
SDL_Texture* texOrbe = nullptr;
SDL_Texture* texCarasDificultad = nullptr; // Spritesheet de caras y etiquetas de dificultad.

SDL_Texture* texPortalCubo = nullptr;   // romfs/portales/CubePortal.png (portal verde, imagen completa)
SDL_Texture* texPortalNave = nullptr;   // romfs/portales/ShipPortal.png (portal rosa, imagen completa)
SDL_Texture* texLogo       = nullptr;   // romfs/logo/GeometryDash.png
SDL_Texture* texNivelFondo = nullptr;  // romfs/menu de niveles/game_bg_13_001.png
SDL_Texture* texNivelFlecha = nullptr; // romfs/menu de niveles/arrow.png
SDL_Texture* texNivelEsquinas = nullptr; // romfs/menu de niveles/corner_squares.png
SDL_Texture* texNivelBarra = nullptr;  // romfs/menu de niveles/top_bar.png

Mix_Music* musicaNivel = nullptr;
Mix_Chunk* sfxMoneda = nullptr;      // efecto al coger una moneda (romfs/efectos/playSound_01.ogg)
Mix_Music* musicaMenu  = nullptr;   // romfs/efectos/menuLoop.mp3
std::vector<LevelObject> nivel;

SDL_Window* window = NULL;
SDL_Renderer* renderer = NULL;

// Posición del toque en píxeles reales de la pantalla. Los eventos de dedo vienen
// normalizados (0..1) respecto al tamaño real de la pantalla, no a SCREEN_WIDTH:
// multiplicar por 1280 en una pantalla más ancha desplazaba todos los botones.
void posicionToque(const SDL_Event& e, int& x, int& y) {
    if (e.type == SDL_FINGERDOWN) {
        int w = SCREEN_WIDTH, h = SCREEN_HEIGHT;
        if (renderer) SDL_GetRendererOutputSize(renderer, &w, &h);
        x = (int)(e.tfinger.x * w);
        y = (int)(e.tfinger.y * h);
    } else {
        x = e.button.x;
        y = e.button.y;
    }
}

SDL_Texture* cargarTextura(SDL_Renderer* renderer, const char* ruta) {
    SDL_Surface* surf = IMG_Load(ruta);
    if (!surf) {
        SDL_Log("No se pudo cargar textura %s: %s", ruta, IMG_GetError());
        return nullptr;
    }
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
    SDL_FreeSurface(surf);
    return tex;
}

// Pad azul: no hay PNG propio, asi que se recolorea el del pad amarillo permutando canales
// (amarillo 255,235,70 -> azul 70,152,255; el blanco sigue siendo blanco).
SDL_Texture* crearTexturaPadAzul(SDL_Renderer* renderer, const char* ruta) {
    SDL_Surface* orig = IMG_Load(ruta);
    if (!orig) return nullptr;
    SDL_Surface* surf = SDL_ConvertSurfaceFormat(orig, SDL_PIXELFORMAT_RGBA32, 0);
    SDL_FreeSurface(orig);
    if (!surf) return nullptr;
    if (SDL_MUSTLOCK(surf)) SDL_LockSurface(surf);
    for (int y = 0; y < surf->h; ++y) {
        Uint8* fila = (Uint8*)surf->pixels + y * surf->pitch;
        for (int x = 0; x < surf->w; ++x) {
            Uint8* px = fila + x * 4;                    // orden de bytes: R, G, B, A
            const Uint8 r = px[0], g = px[1], b = px[2];
            px[0] = b;
            px[1] = (Uint8)((g + b) / 2);
            px[2] = r;
        }
    }
    if (SDL_MUSTLOCK(surf)) SDL_UnlockSurface(surf);
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
    SDL_FreeSurface(surf);
    return tex;
}

bool puntoEnRect(int px, int py, const SDL_Rect& r) {
    return (px >= r.x && px <= r.x + r.w && py >= r.y && py <= r.y + r.h);
}

bool hayColision(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh) {
    return (ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by);
}

// ---------------------------------------------------------------------------
// Texturas generadas por codigo: bola y particula
// ---------------------------------------------------------------------------
// La bola se genera como dos capas blancas (se tiñen con los colores del jugador):
//   capa 1 = aro exterior con contorno negro, capa 2 = centro y radios.
SDL_Texture* crearTexturaBola(SDL_Renderer* r, bool capaPrincipal) {
    const int N = 128;
    SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, N, N, 32, SDL_PIXELFORMAT_RGBA32);
    if (!surf) return nullptr;
    const float c = N * 0.5f;
    const float R = 61.0f, RIN = 28.0f, GROSOR = 5.0f, RADIO_HALF = 8.0f;
    const float PI_F = 3.14159265f;
    for (int y = 0; y < N; ++y) {
        Uint8* fila = (Uint8*)surf->pixels + y * surf->pitch;
        for (int x = 0; x < N; ++x) {
            float acumA = 0.0f, acumV = 0.0f;
            for (int sy = 0; sy < 3; ++sy) for (int sx = 0; sx < 3; ++sx) {
                const float dx = x + (sx + 0.5f) / 3.0f - c;
                const float dy = y + (sy + 0.5f) / 3.0f - c;
                const float d = std::sqrt(dx * dx + dy * dy);
                const float ang = std::atan2(dy, dx);
                // distancia perpendicular al radio mas cercano (4 radios en diagonal)
                float perp = 1000.0f;
                for (int k = 0; k < 4; ++k) {
                    const float eje = PI_F * 0.25f + k * PI_F * 0.5f;
                    const float along = d * std::cos(ang - eje);
                    if (along > 0.0f) perp = std::min(perp, std::fabs(d * std::sin(ang - eje)));
                }
                float alfa = 0.0f, valor = 0.0f; // valor: 0 = negro, 1 = blanco
                const float sombra = 0.80f + 0.20f * (-dy / R);
                if (capaPrincipal) {
                    if (d <= R && d > R - GROSOR)             { alfa = 1.0f; valor = 0.0f; }
                    else if (d <= R - GROSOR && d > RIN)      { alfa = 1.0f; valor = sombra; }
                    else if (d <= RIN && d > RIN - GROSOR)    { alfa = 1.0f; valor = 0.0f; }
                } else {
                    if (d <= RIN - GROSOR)                    { alfa = 1.0f; valor = sombra; }
                    else if (d > RIN - GROSOR && d <= R - GROSOR) {
                        if (perp <= RADIO_HALF)               { alfa = 1.0f; valor = sombra; }
                        else if (perp <= RADIO_HALF + 4.0f)   { alfa = 1.0f; valor = 0.0f; }
                    }
                }
                acumA += alfa; acumV += alfa * valor;
            }
            const float a = acumA / 9.0f;
            const float v = (acumA > 0.0f) ? (acumV / acumA) : 0.0f;
            Uint8* px = fila + x * 4;
            const Uint8 g = (Uint8)std::max(0.0f, std::min(255.0f, v * 255.0f));
            px[0] = g; px[1] = g; px[2] = g; px[3] = (Uint8)(a * 255.0f);
        }
    }
    SDL_Texture* t = SDL_CreateTextureFromSurface(r, surf);
    SDL_FreeSurface(surf);
    if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    return t;
}

// ---------------------------------------------------------------------------
// Particulas de portales, orbes y pads
// ---------------------------------------------------------------------------
struct Particula { float x, y, vx, vy, vida, vidaMax, tam; Uint8 r, g, b; };
std::vector<Particula> particulas;
std::vector<int> especiales;                 // indices de portales / orbes / pads del nivel
const size_t MAX_PARTICULAS = 900;

float aleatorio(float a, float b) { return a + (b - a) * ((float)std::rand() / (float)RAND_MAX); }

bool esPortal(ObjectType t) {
    return t == OBJ_SHIP_PORTAL || t == OBJ_CUBE_PORTAL || t == OBJ_ROBOT_PORTAL ||
           t == OBJ_GRAV_NORMAL_PORTAL || t == OBJ_GRAV_INV_PORTAL || t == OBJ_BALL_PORTAL ||
           t == OBJ_MIRROR_ON_PORTAL || t == OBJ_MIRROR_OFF_PORTAL;
}

void colorPortal(ObjectType t, Uint8& r, Uint8& g, Uint8& b) {
    switch (t) {
        case OBJ_SHIP_PORTAL:        r = 235; g = 60;  b = 190; break;
        case OBJ_CUBE_PORTAL:        r = 50;  g = 230; b = 90;  break;
        case OBJ_ROBOT_PORTAL:       r = 230; g = 60;  b = 60;  break;
        case OBJ_GRAV_NORMAL_PORTAL: r = 60;  g = 150; b = 255; break;
        case OBJ_GRAV_INV_PORTAL:    r = 255; g = 220; b = 40;  break;
        case OBJ_BALL_PORTAL:        r = 255; g = 100; b = 30;  break;
        case OBJ_MIRROR_ON_PORTAL:   r = 255; g = 170; b = 20;  break;
        default:                     r = 80;  g = 170; b = 255; break;   // espejo apagado
    }
}

void nuevaParticula(float x, float y, float vx, float vy, float vida, float tam, Uint8 r, Uint8 g, Uint8 b) {
    if (particulas.size() >= MAX_PARTICULAS) return;
    particulas.push_back({ x, y, vx, vy, vida, vida, tam, r, g, b });
}

// Estallido radial (al activar un pad, una orbe o un portal).
void explosionParticulas(float cx, float cy, int n, float vel, float vida, float tam, Uint8 r, Uint8 g, Uint8 b) {
    for (int i = 0; i < n; ++i) {
        const float ang = aleatorio(0.0f, 6.2831853f);
        const float v = aleatorio(vel * 0.35f, vel);
        nuevaParticula(cx, cy, std::cos(ang) * v, std::sin(ang) * v,
                       vida * aleatorio(0.7f, 1.2f), tam * aleatorio(0.6f, 1.3f), r, g, b);
    }
}

// Se llama cada frame para los objetos especiales visibles.
void emitirParticulasObjeto(const LevelObject& o) {
    if (esPortal(o.type)) {
        // Chispas que nacen en el aro del portal y se absorben hacia el centro.
        Uint8 r, g, b;
        colorPortal(o.type, r, g, b);
        const float cx = o.x + GRID_SIZE * 0.5f;
        const float cy = o.y - GRID_SIZE * 0.5f;       // el portal abarca de y-120 a y+60
        for (int k = 0; k < 2; ++k) {
            const float ang = aleatorio(0.0f, 6.2831853f);
            const float px = cx + std::cos(ang) * 30.0f, py = cy + std::sin(ang) * 92.0f;
            const float vida = aleatorio(22.0f, 34.0f);
            nuevaParticula(px, py, (cx - px) / vida, (cy - py) / vida + aleatorio(-0.4f, 0.4f),
                           vida, aleatorio(6.0f, 11.0f), r, g, b);
        }
        // Algun destello que sube por dentro del portal.
        if (std::rand() % 4 == 0)
            nuevaParticula(cx + aleatorio(-14.0f, 14.0f), cy + aleatorio(-70.0f, 70.0f),
                           0.0f, aleatorio(-1.6f, -0.6f), aleatorio(16.0f, 26.0f), aleatorio(5.0f, 9.0f), 255, 255, 255);
    } else if (o.type == OBJ_ORB) {
        // Anillo de particulas que converge sobre la orbe.
        const float cx = o.x + GRID_SIZE * 0.5f, cy = o.y + GRID_SIZE * 0.5f;
        for (int k = 0; k < 2; ++k) {
            const float ang = aleatorio(0.0f, 6.2831853f);
            const float rad = aleatorio(46.0f, 62.0f);
            const float vida = 22.0f;
            const float px = cx + std::cos(ang) * rad, py = cy + std::sin(ang) * rad;
            nuevaParticula(px, py, (cx - px) / vida, (cy - py) / vida, vida, aleatorio(6.0f, 10.0f), 255, 230, 60);
        }
    } else if (o.type == OBJ_GRAV_PAD) {
        // Chispas azules que salen hacia donde apunta el pad (arriba, o abajo si esta volteado).
        if (std::rand() % 10 < 7) {
            const float dir = o.invertido ? 1.0f : -1.0f;
            nuevaParticula(o.x + aleatorio(8.0f, GRID_SIZE - 8.0f), o.y + GRID_SIZE * 0.5f,
                           aleatorio(-0.4f, 0.4f), dir * aleatorio(1.4f, 3.6f), aleatorio(18.0f, 30.0f),
                           aleatorio(6.0f, 11.0f), 60, 150, 255);
        }
    } else if (o.type == OBJ_PAD) {
        // Chispas amarillas que salen hacia arriba desde el pad.
        if (std::rand() % 10 < 7)
            nuevaParticula(o.x + aleatorio(8.0f, GRID_SIZE - 8.0f), o.y + GRID_SIZE - 10.0f,
                           aleatorio(-0.4f, 0.4f), -aleatorio(1.4f, 3.6f), aleatorio(18.0f, 30.0f),
                           aleatorio(6.0f, 11.0f), 255, 235, 70);
    }
}

void actualizarParticulas() {
    for (size_t i = 0; i < particulas.size();) {
        Particula& p = particulas[i];
        p.x += p.vx; p.y += p.vy; p.vida -= 1.0f;
        if (p.vida <= 0.0f) { particulas[i] = particulas.back(); particulas.pop_back(); }
        else ++i;
    }
}

void dibujarParticulas(SDL_Renderer* r, float camX, float camY) {
    // Particulas cuadradas: un cuadrado de color con un nucleo mas claro, mezcla aditiva.
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_ADD);
    for (const auto& p : particulas) {
        const float sx = p.x - camX;
        if (sx < -40.0f || sx > SCREEN_WIDTH + 40.0f) continue;
        const float t = p.vida / p.vidaMax;
        const int lado = std::max(2, (int)(p.tam * (0.35f + 0.65f * t)));
        const int x = (int)(sx - lado * 0.5f), y = (int)(p.y + camY - lado * 0.5f);
        const Uint8 alfa = (Uint8)(255.0f * std::min(1.0f, t * 1.5f));
        SDL_SetRenderDrawColor(r, p.r, p.g, p.b, alfa);
        SDL_Rect q = { x, y, lado, lado };
        SDL_RenderFillRect(r, &q);
        if (lado >= 5) {                                   // nucleo claro
            SDL_SetRenderDrawColor(r, 255, 255, 255, (Uint8)(alfa / 2));
            SDL_Rect n = { x + lado / 4, y + lado / 4, lado - lado / 2, lado - lado / 2 };
            SDL_RenderFillRect(r, &n);
        }
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
}

void construirEspeciales() {
    especiales.clear();
    monedasTotal = 0;
    for (int i = 0; i < (int)nivel.size(); ++i) {
        const ObjectType t = nivel[i].type;
        if (t == OBJ_PAD || t == OBJ_GRAV_PAD || t == OBJ_ORB || esPortal(t)) especiales.push_back(i);
        if (t == OBJ_COIN) ++monedasTotal;
    }
}

// Los bloques elevados aislados o alineados horizontalmente son plataformas
// delgadas. Si forman una estructura con bloques encima/debajo, son bloques enteros.
bool esPlataformaFina(const LevelObject& obj) {
    // Solo las losas (ID 40) son finas. Antes cualquier bloque elevado y aislado
    // se achataba, también los que sostienen pinchos colgantes.
    return obj.type == OBJ_BLOCK && obj.losa;
}

// ---------------------------------------------------------------------------
// Pinchos, suelo de espinas y bloques de soporte
// ---------------------------------------------------------------------------
const float PINCHO_ESCALA_PEQUENO = 0.5f;                 // el pincho pequeño mide la mitad
const float ESPINAS_ALTO = GRID_SIZE * 106.0f / 122.0f;   // proporción de ThornPit01.png (122x106)

struct RectF { float x, y, w, h; };

// Vector unitario hacia donde apunta la punta (0 arriba, 90 derecha, 180 abajo, 270 izquierda).
void direccionPincho(int rotacion, float& dx, float& dy) {
    switch (((rotacion % 360) + 360) % 360) {
        case 90:  dx = 1.0f;  dy = 0.0f;  break;
        case 180: dx = 0.0f;  dy = 1.0f;  break;
        case 270: dx = -1.0f; dy = 0.0f;  break;
        default:  dx = 0.0f;  dy = -1.0f; break;
    }
}

// Rectángulo (sin rotar) donde se dibuja el pincho; luego se gira sobre su centro.
// El pincho se ancla por su BASE: el grande ocupa toda la casilla y el pequeño queda
// apoyado donde estaría la base del grande (antes los pequeños se hundían en el suelo).
RectF rectPincho(const LevelObject& o, float x, float y) {
    const float tam = o.pequeno ? GRID_SIZE * PINCHO_ESCALA_PEQUENO : GRID_SIZE;
    const float baseDesdeCentro = o.pequeno ? GRID_SIZE * 0.20f : GRID_SIZE * 0.5f;
    float dx, dy;
    direccionPincho(o.rotacion, dx, dy);
    const float desp = tam * 0.5f - baseDesdeCentro;   // del centro de la casilla al del sprite, hacia la punta
    const float cx = x + GRID_SIZE * 0.5f + dx * desp;
    const float cy = y + GRID_SIZE * 0.5f + dy * desp;
    return { cx - tam * 0.5f, cy - tam * 0.5f, tam, tam };
}

// Zona mortal del pincho: rectángulo estrecho cerca de la base, girado igual que el sprite.
RectF hitboxPincho(const LevelObject& o, float x, float y) {
    const RectF d = rectPincho(o, x, y);
    const float tam = d.w;
    float dx, dy;
    direccionPincho(o.rotacion, dx, dy);
    const float ancho = tam * 0.26f;
    const float largo = tam * 0.38f;
    const float desp = tam * 0.5f - tam * 0.29f;       // del centro del sprite hacia la base
    const float cx = d.x + tam * 0.5f - dx * desp;
    const float cy = d.y + tam * 0.5f - dy * desp;
    const bool horizontal = (dx != 0.0f);
    const float w = horizontal ? largo : ancho;
    const float h = horizontal ? ancho : largo;
    return { cx - w * 0.5f, cy - h * 0.5f, w, h };
}

// Espinas del suelo (o del techo si están invertidas). Las pequeñas (ID 103) son más bajas.
RectF rectEspinas(const LevelObject& o, float x, float y) {
    const float alto = o.pequeno ? ESPINAS_ALTO * 0.6f : ESPINAS_ALTO;
    const float cy = y + GRID_SIZE * 0.5f;
    const float top = o.invertido ? (cy - ESPINAS_ALTO * 0.5f)
                                  : (cy + ESPINAS_ALTO * 0.5f - alto);
    return { x, top, GRID_SIZE, alto };
}

// Solo las puntas matan, no el degradado de la parte baja de la textura.
RectF hitboxEspinas(const LevelObject& o, float x, float y) {
    const RectF d = rectEspinas(o, x, y);
    const float zona = d.h * 0.5f;
    const float ancho = d.w * 0.76f;
    const float top = o.invertido ? (d.y + d.h - zona) : d.y;
    return { d.x + (d.w - ancho) * 0.5f, top, ancho, zona };
}

// Respaldo por código si falta ThornPit01.png.
void dibujarEspinasGD(SDL_Renderer* r, const RectF& d, bool invertido) {
    SDL_SetRenderDrawColor(r, 5, 5, 8, 255);
    const int picos = 4;
    const float anchoPico = d.w / picos;
    const int alto = (int)d.h;
    for (int i = 0; i < picos; ++i) {
        const float cx = d.x + anchoPico * (i + 0.5f);
        for (int row = 0; row < alto; ++row) {
            const float half = (row * anchoPico * 0.5f) / alto;
            const int yy = invertido ? (int)(d.y + d.h - 1 - row) : (int)(d.y + row);
            SDL_RenderDrawLine(r, (int)(cx - half), yy, (int)(cx + half), yy);
        }
    }
}

// Decide qué bloques son "soporte" (la parte de rejilla de images.png) y cuáles son
// la tapa (RegularBlock01.png), como en el juego original: en un pilar la tapa es el
// extremo libre (arriba si el pilar está en el suelo, abajo si cuelga del techo) y
// todo lo demás es rejilla. Un bloque suelto es solo tapa.
void calcularSoportes() {
    std::unordered_map<long long, std::vector<int>> columnas;
    for (int i = 0; i < (int)nivel.size(); ++i) {
        nivel[i].soporte = false;
        if (nivel[i].type == OBJ_BLOCK && !nivel[i].losa)
            columnas[(long long)std::floor(nivel[i].x / GRID_SIZE)].push_back(i);
    }
    auto hayBloque = [&](int i, float dy) {
        const long long col = (long long)std::floor(nivel[i].x / GRID_SIZE);
        for (long long c = col - 1; c <= col + 1; ++c) {
            auto it = columnas.find(c);
            if (it == columnas.end()) continue;
            for (int j : it->second) {
                if (j != i &&
                    std::fabs(nivel[j].x - nivel[i].x) < 2.0f &&
                    std::fabs(nivel[j].y - (nivel[i].y + dy)) < 2.0f) return true;
            }
        }
        return false;
    };
    for (int i = 0; i < (int)nivel.size(); ++i) {
        if (nivel[i].type != OBJ_BLOCK || nivel[i].losa) continue;
        const bool arriba = hayBloque(i, -GRID_SIZE);
        const bool abajo  = hayBloque(i,  GRID_SIZE);
        const bool enSuelo = nivel[i].y >= GROUND_Y - GRID_SIZE - 2.0f;
        nivel[i].soporte = arriba && (abajo || enSuelo);
    }
}

#define SKIN_PATH ASSET_PATH "cubos/"

struct SkinInfo {
    std::string nombre;
    std::string ruta1;   // capa base
    std::string ruta2;   // capa secundaria opcional (nombre_2.png)
    std::string ruta3;   // capa extra opcional sin teñir (nombre_3.png)
};

std::vector<SkinInfo> listaSkins;
int skinSeleccionada = 0;

struct ColorGD { Uint8 r, g, b; };
const ColorGD PALETA[] = {
    {0, 255, 0},     // verde
    {0, 210, 255},   // cian
    {255, 255, 255}, // blanco (colores originales del PNG)
    {255, 230, 0},   // amarillo
    {255, 128, 0},   // naranja
    {255, 40, 40},   // rojo
    {255, 60, 160},  // rosa
    {170, 60, 255},  // morado
    {40, 80, 255},   // azul
    {120, 120, 120}, // gris
    {150, 255, 0},   // lima
    {0, 255, 150},   // menta
    {0, 140, 140},   // verde azulado
    {0, 160, 255},   // azul cielo
    {0, 0, 255},     // azul puro
    {0, 0, 150},     // azul marino
    {110, 0, 200},   // violeta
    {255, 0, 255},   // magenta
    {200, 0, 100},   // fucsia oscuro
    {255, 0, 0},     // rojo puro
    {160, 0, 0},     // rojo oscuro
    {255, 150, 120}, // salmon
    {255, 200, 150}, // durazno
    {160, 100, 40},  // marron
    {200, 160, 0},   // dorado
    {255, 255, 150}, // amarillo palido
    {190, 190, 190}, // gris claro
    {70, 70, 70},    // gris oscuro
    {20, 20, 20}     // casi negro
};
const int NUM_COLORES = (int)(sizeof(PALETA) / sizeof(PALETA[0]));
int colorPrimario = 0;
int colorSecundario = 1;

SDL_Rect btnSkinPrev = { SCREEN_WIDTH / 2 - 125, 492, 70, 50 };
SDL_Rect btnSkinNext = { SCREEN_WIDTH / 2 + 55,  492, 70, 50 };
SDL_Rect btnColor1   = { SCREEN_WIDTH / 2 + 150, 492, 50, 50 };
SDL_Rect btnColor2   = { SCREEN_WIDTH / 2 + 210, 492, 50, 50 };

void aplicarColores() {
    const ColorGD& c1 = PALETA[colorPrimario];
    const ColorGD& c2 = PALETA[colorSecundario];
    SDL_Texture* capa1[] = { texCubo1, texNave1, texRobot1, texBola1 };
    SDL_Texture* capa2[] = { texCubo2, texNave2, texRobot2, texBola2 };
    for (SDL_Texture* t : capa1) if (t) SDL_SetTextureColorMod(t, c1.r, c1.g, c1.b);
    for (SDL_Texture* t : capa2) if (t) SDL_SetTextureColorMod(t, c2.r, c2.g, c2.b);
}

void cambiarColor(int cual, int delta) {
    if (cual == 0) colorPrimario = (colorPrimario + delta + NUM_COLORES) % NUM_COLORES;
    else colorSecundario = (colorSecundario + delta + NUM_COLORES) % NUM_COLORES;
    aplicarColores();
}

void escanearSkins() {
    listaSkins.clear();
    // La skin 0 es siempre el icono original del juego
    listaSkins.push_back({ "Default", ASSET_PATH "player_01_001.png", ASSET_PATH "player_01_2_001.png" });

    // Pares (carpeta, nombre sin extension)
    std::vector<std::pair<std::string, std::string>> archivos;

    // Se buscan PNG en iconos/ que empiecen por "cube_" y en iconos/cubos/ (cualquier PNG)
    auto escanear = [&](const char* carpeta, const std::string& prefijo) {
        DIR* dir = opendir(carpeta);
        if (!dir) return;
        struct dirent* ent;
        while ((ent = readdir(dir)) != nullptr) {
            std::string n = ent->d_name;
            if (n.size() <= 4 || n.substr(n.size() - 4) != ".png") continue;
            if (!prefijo.empty() && n.rfind(prefijo, 0) != 0) continue;
            std::string base = n.substr(0, n.size() - 4);
            if (base.size() > 2 && (base.substr(base.size() - 2) == "_2" || base.substr(base.size() - 2) == "_3")) continue;
            archivos.push_back({ std::string(carpeta), base });
        }
        closedir(dir);
    };
    escanear(ASSET_PATH, "cube_");
    escanear(SKIN_PATH, "");

    std::sort(archivos.begin(), archivos.end(),
        [](const std::pair<std::string, std::string>& x, const std::pair<std::string, std::string>& y) {
            return x.second < y.second;
        });

    for (const auto& a : archivos) {
        std::string r1 = a.first + a.second + ".png";
        std::string r2 = a.first + a.second + "_2.png";
        std::ifstream f(r2.c_str(), std::ios::binary);
        std::string r3 = a.first + a.second + "_3.png";
        std::ifstream f3(r3.c_str(), std::ios::binary);
        listaSkins.push_back({ a.second, r1, f.is_open() ? r2 : std::string(), f3.is_open() ? r3 : std::string() });
    }
}

void cargarSkinSeleccionada() {
    if (texCubo1) { SDL_DestroyTexture(texCubo1); texCubo1 = nullptr; }
    if (texCubo2) { SDL_DestroyTexture(texCubo2); texCubo2 = nullptr; }
    if (texCubo3) { SDL_DestroyTexture(texCubo3); texCubo3 = nullptr; }
    if (listaSkins.empty()) return;

    const SkinInfo& s = listaSkins[skinSeleccionada];
    texCubo1 = cargarTextura(renderer, s.ruta1.c_str());
    if (!s.ruta2.empty()) texCubo2 = cargarTextura(renderer, s.ruta2.c_str());
    if (!s.ruta3.empty()) texCubo3 = cargarTextura(renderer, s.ruta3.c_str());
    cuboSecundariaDetras = (texCubo3 != nullptr);

    // Si una skin personalizada no carga, volvemos a la original
    if (!texCubo1 && skinSeleccionada != 0) {
        skinSeleccionada = 0;
        cargarSkinSeleccionada();
        return;
    }

    aplicarColores();
}

// ---- Naves y bolas: mismas reglas que los cubos ----
//   naves:  iconos/nave_*.png (+ _2) y cualquier PNG de iconos/naves/
//   bolas:  iconos/bola_*.png (+ _2) y cualquier PNG de iconos/bolas/
// La nave 0 es la original; la bola 0 es la que genera el propio juego.
std::vector<SkinInfo> listaNaves, listaBolas;
int naveSeleccionada = 0, bolaSeleccionada = 0;

void escanearModo(std::vector<SkinInfo>& lista, const SkinInfo& defecto, const char* prefijo, const std::string& carpeta) {
    lista.clear();
    lista.push_back(defecto);
    std::vector<std::pair<std::string, std::string>> archivos;
    auto escanear = [&](const std::string& dirRuta, const std::string& pref) {
        DIR* dir = opendir(dirRuta.c_str());
        if (!dir) return;
        struct dirent* ent;
        while ((ent = readdir(dir)) != nullptr) {
            std::string n = ent->d_name;
            if (n.size() <= 4 || n.substr(n.size() - 4) != ".png") continue;
            if (!pref.empty() && n.rfind(pref, 0) != 0) continue;
            std::string base = n.substr(0, n.size() - 4);
            if (base.size() > 2 && (base.substr(base.size() - 2) == "_2" || base.substr(base.size() - 2) == "_3")) continue;
            archivos.push_back({ dirRuta, base });
        }
        closedir(dir);
    };
    escanear(ASSET_PATH, prefijo);
    escanear(carpeta, "");
    std::sort(archivos.begin(), archivos.end(),
        [](const std::pair<std::string, std::string>& x, const std::pair<std::string, std::string>& y) {
            return x.second < y.second;
        });
    for (const auto& a : archivos) {
        const std::string r1 = a.first + a.second + ".png";
        const std::string r2 = a.first + a.second + "_2.png";
        std::ifstream f(r2.c_str(), std::ios::binary);
        lista.push_back({ a.second, r1, f.is_open() ? r2 : std::string(), std::string() });
    }
}

void escanearNaves() {
    escanearModo(listaNaves, SkinInfo{ "Default", ASSET_PATH "ship_01_001.png", ASSET_PATH "ship_01_2_001.png", "" },
                 "nave_", ASSET_PATH "naves/");
}
void escanearBolas() {
    // Las bolas originales están en romfs/iconos/ y usan el nombre
    // player_ball_01_001.png + player_ball_01_2_001.png.
    listaBolas.clear();

    const std::string bolaBase = ASSET_PATH "player_ball_01_001.png";
    const std::string bolaCapa2 = ASSET_PATH "player_ball_01_2_001.png";
    std::ifstream fBase(bolaBase.c_str(), std::ios::binary);
    std::ifstream fCapa2(bolaCapa2.c_str(), std::ios::binary);

    if (fBase.is_open()) {
        listaBolas.push_back({
            "Bola 1",
            bolaBase,
            fCapa2.is_open() ? bolaCapa2 : std::string(),
            ""
        });
    } else {
        // Si el PNG no está disponible, se conserva la bola generada por código.
        listaBolas.push_back({ "Default", "", "", "" });
    }

    // Añade otras bolas con el mismo patrón de nombres:
    // player_ball_XX_001.png y player_ball_XX_2_001.png.
    DIR* dir = opendir(ASSET_PATH);
    if (!dir) return;
    struct dirent* ent;
    while ((ent = readdir(dir)) != nullptr) {
        std::string nombre = ent->d_name;
        const std::string prefijo = "player_ball_";
        const std::string sufijo = "_001.png";
        if (nombre.rfind(prefijo, 0) != 0 ||
            nombre.size() <= prefijo.size() + sufijo.size() ||
            nombre.substr(nombre.size() - sufijo.size()) != sufijo ||
            nombre == "player_ball_01_001.png") continue;

        std::string ruta1 = ASSET_PATH + nombre;
        std::string nombre2 = nombre;
        // Convierte player_ball_XX_001.png en player_ball_XX_2_001.png.
        const size_t pos = nombre2.rfind("_001.png");
        nombre2.insert(pos, "_2");
        std::string ruta2 = ASSET_PATH + nombre2;
        std::ifstream f2(ruta2.c_str(), std::ios::binary);
        listaBolas.push_back({
            nombre.substr(0, nombre.size() - 4),
            ruta1,
            f2.is_open() ? ruta2 : std::string(),
            ""
        });
    }
    closedir(dir);
}

void cargarNaveSeleccionada() {
    if (texNave1) { SDL_DestroyTexture(texNave1); texNave1 = nullptr; }
    if (texNave2) { SDL_DestroyTexture(texNave2); texNave2 = nullptr; }
    if (listaNaves.empty()) return;
    const SkinInfo& k = listaNaves[naveSeleccionada];
    texNave1 = cargarTextura(renderer, k.ruta1.c_str());
    if (!k.ruta2.empty()) texNave2 = cargarTextura(renderer, k.ruta2.c_str());
    if (!texNave1 && naveSeleccionada != 0) { naveSeleccionada = 0; cargarNaveSeleccionada(); return; }
    aplicarColores();
}

void cargarBolaSeleccionada() {
    if (texBola1) { SDL_DestroyTexture(texBola1); texBola1 = nullptr; }
    if (texBola2) { SDL_DestroyTexture(texBola2); texBola2 = nullptr; }
    if (listaBolas.empty()) return;
    const SkinInfo& k = listaBolas[bolaSeleccionada];
    if (k.ruta1.empty()) {                                   // bola original generada por codigo
        texBola1 = crearTexturaBola(renderer, true);
        texBola2 = crearTexturaBola(renderer, false);
    } else {
        texBola1 = cargarTextura(renderer, k.ruta1.c_str());
        if (!k.ruta2.empty()) texBola2 = cargarTextura(renderer, k.ruta2.c_str());
        if (!texBola1 && bolaSeleccionada != 0) { bolaSeleccionada = 0; cargarBolaSeleccionada(); return; }
    }
    aplicarColores();
}

void cambiarSkin(int delta) {
    if (listaSkins.empty()) return;
    int n = (int)listaSkins.size();
    skinSeleccionada = (skinSeleccionada + delta + n) % n;
    cargarSkinSeleccionada();
}


void alternarPausa() {
    if (levelCompleted) return;
    isPaused = !isPaused;
    if (isPaused) Mix_PauseMusic();
    else Mix_ResumeMusic();
}

void reiniciar_nivel() {
    playerY = GROUND_Y - GRID_SIZE;
    playerVelY = 0.0f;
    playerAngle = 0.0f;
    isGrounded = true;
    isShipMode = false;
    isRobotMode = false;
    isBallMode = false;
    gravedadInvertida = false;
    espejoPantalla = false;
    espejoAnim = 0.0f;
    particulas.clear();
    robotJumpFrames = 0;
    cameraX = 0.0f;
    cameraY = 0.0f;
    techoProgreso = 0.0f;
    delayMuerte = 0;
    isPaused = false;
    levelCompleted = false;

    for (auto& obj : nivel) obj.triggered = false;
    monedasRecogidas = 0;

    if (musicaNivel) {
        if (Mix_PlayingMusic()) {
            Mix_RewindMusic();
            Mix_ResumeMusic();
        } else {
            // Una sola pasada (sin bucle): si la cancion se repetia, volvia a empezar
            // antes de que acabara el nivel. El nivel termina cuando acaba la cancion.
            Mix_PlayMusic(musicaNivel, 0);
        }
    }
}

void activarExplosionJugador() {
    if (delayMuerte > 0) return;
    delayMuerte = 28;

    const float playerYDib = gravedadInvertida ? (ESPEJO_Y - GRID_SIZE - playerY) : playerY;
    const float cx = cameraX + playerX + GRID_SIZE * 0.5f;
    const float cy = playerYDib + GRID_SIZE * 0.5f;

    const ColorGD& c1 = PALETA[colorPrimario];
    const ColorGD& c2 = PALETA[colorSecundario];
    explosionParticulas(cx, cy, 38, 8.5f, 28.0f, 11.0f, c1.r, c1.g, c1.b);
    explosionParticulas(cx, cy, 22, 6.0f, 24.0f, 8.0f,  c2.r, c2.g, c2.b);
    explosionParticulas(cx, cy, 14, 4.5f, 18.0f, 7.0f,  255, 255, 255);

    if (sfxExplosion) {
        Mix_PlayChannel(-1, sfxExplosion, 0);
    }
}

std::string decodificarBase64GD(const std::string& in) {
    std::string out;
    std::vector<int> T(256, -1);
    const std::string chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (int i = 0; i < 64; i++) T[(unsigned char)chars[i]] = i;

    int val = 0, valb = -8;
    for (unsigned char c : in) {
        if (c == '-') c = '+';
        else if (c == '_') c = '/';
        if (T[c] == -1) continue;
        val = (val << 6) + T[c];
        valb += 6;
        if (valb >= 0) {
            out.push_back(char((val >> valb) & 0xFF));
            valb -= 8;
        }
    }
    return out;
}

std::string descomprimirGzipGD(const std::string& comprimido) {
    z_stream zs{};
    if (inflateInit2(&zs, 16 + MAX_WBITS) != Z_OK) return "";

    zs.next_in = (Bytef*)comprimido.data();
    zs.avail_in = (uInt)comprimido.size();

    int ret;
    char buffer[4096];
    std::string salida;

    do {
        zs.next_out = reinterpret_cast<Bytef*>(buffer);
        zs.avail_out = sizeof(buffer);
        ret = inflate(&zs, 0);
        if (salida.size() < zs.total_out) {
            salida.append(buffer, zs.total_out - salida.size());
        }
    } while (ret == Z_OK);

    inflateEnd(&zs);
    if (ret != Z_STREAM_END) return "";
    return salida;
}

void mapearObjetoGD(int gdId, float gdX, float gdY, bool volteadoY = false, int rotacionGD = 0) {
    float worldX = (gdX / 30.0f) * GRID_SIZE;
    float worldY = GROUND_Y - ((gdY / 30.0f) * GRID_SIZE) - (GRID_SIZE * 0.5f);

    ObjectType tipo = OBJ_BLOCK;
    bool valido = true;

    switch (gdId) {
        case 1: case 2: case 3: case 4: case 5: case 6: case 7:
        case 40: case 62: case 63: case 64: case 65: case 66: case 68:
        case 69: case 70: case 71: case 72: case 73: case 74: case 75: case 76:
        case 77: case 78: case 81: case 82: case 83: case 91: case 92: case 93:
            tipo = OBJ_BLOCK; break;
        case 67: tipo = OBJ_GRAV_PAD; break;           // pad azul (gravedad)
        case 1329: case 142: tipo = OBJ_COIN; break;   // monedas
        case 8: case 39: case 144: case 145: case 205: case 216:
            tipo = OBJ_SPIKE; break;
        // ID 9 y 103 son el suelo de espinas (ThornPit01.png): matan al tocarlas.
        case 9: case 103:
            tipo = OBJ_THORN; break;
        case 35: case 140: case 1332:
            tipo = OBJ_PAD; break;
        case 36: case 84: case 141: case 1022: case 1333:
            tipo = OBJ_ORB; break;
        case 10: tipo = OBJ_GRAV_NORMAL_PORTAL; break;
        case 11: tipo = OBJ_GRAV_INV_PORTAL; break;
        case 12: tipo = OBJ_CUBE_PORTAL; break;
        case 45: tipo = OBJ_MIRROR_ON_PORTAL; break;    // portal espejo (activar)
        case 46: tipo = OBJ_MIRROR_OFF_PORTAL; break;   // portal espejo (desactivar)
        case 47: tipo = OBJ_BALL_PORTAL; break;         // portal de la bola
        case 13: tipo = OBJ_SHIP_PORTAL; break;
        case 747: tipo = OBJ_ROBOT_PORTAL; break;
        default: valido = false; break;
    }

    if (valido) {
        // Las pads tienen su base alineada con el suelo; el resto de objetos
        // conserva la conversión vertical original.
        if (tipo == OBJ_PAD) worldY -= GRID_SIZE * 0.5f;

        // Pinchos: ID 39 = pequeño; la orientación sale de la rotación y el volteo
        // vertical guardados en el nivel (antes se suponía que el ID 9 era el invertido).
        bool invertido = false;
        bool pequeno = false;
        int rot = 0;
        if (tipo == OBJ_SPIKE) {
            pequeno = (gdId == 39);
            int grados = (volteadoY ? 180 : 0) + rotacionGD;
            grados = (int)std::lround(grados / 90.0) * 90;
            rot = ((grados % 360) + 360) % 360;
            invertido = (rot == 180);
        } else if (tipo == OBJ_THORN) {
            pequeno = (gdId == 103);
            invertido = volteadoY;                // espinas colgando del techo
            rot = invertido ? 180 : 0;
            // El techo del modo nave está en CEILING_Y (más bajo que en GD):
            // las espinas del techo se pegan a él para que se vean y maten.
            if (invertido) worldY = CEILING_Y + 4.0f - GRID_SIZE * 0.5f;
        } else if (tipo == OBJ_GRAV_PAD) {
            invertido = volteadoY;                // pad colgando del techo: apunta hacia abajo
        }
        // Losas (plataformas finas): el ID 40 y la familia 62/65/66 (extremos y centro de las
        // plataformas de xStep) cuando estan colocadas a media altura de la rejilla.
        const float gdMod = std::fmod(std::fabs(gdY), 30.0f);
        const bool familiaLosa = (gdId == 62 || gdId == 65 || gdId == 66) && gdMod > 4.0f && gdMod < 26.0f;
        const bool esLosa = (gdId == 40) || familiaLosa;
        nivel.push_back({ worldX, worldY, tipo, false, invertido, pequeno, rot, false, esLosa });
        if (worldX + LEVEL_END_MARGIN > LEVEL_END_X) {
            LEVEL_END_X = worldX + LEVEL_END_MARGIN;
        }
    }
}

bool cargar_nivel_gmd(const char* rutaArchivo) {
    std::ifstream file(rutaArchivo, std::ios::binary);
    if (!file.is_open()) return false;

    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string contenido = buffer.str();
    file.close();

    std::string levelData = contenido;
    size_t k4Pos = contenido.find("<k>k4</k>");
    if (k4Pos != std::string::npos) {
        size_t sStart = contenido.find("<s>", k4Pos);
        size_t sEnd   = contenido.find("</s>", sStart);
        if (sStart != std::string::npos && sEnd != std::string::npos) {
            levelData = contenido.substr(sStart + 3, sEnd - (sStart + 3));
        }
    }

    size_t firstChar = levelData.find_first_not_of(" \t\r\n");
    if (firstChar != std::string::npos) {
        levelData = levelData.substr(firstChar);
    }

    if (levelData.rfind("H4sI", 0) == 0) {
        std::string bin = decodificarBase64GD(levelData);
        std::string dec = descomprimirGzipGD(bin);
        if (!dec.empty()) levelData = dec;
    }

    nivel.clear();
    LEVEL_END_X = 60.0f * GRID_SIZE;

    std::stringstream ss(levelData);
    std::string objStr;

    while (std::getline(ss, objStr, ';')) {
        if (objStr.empty()) continue;
        if (objStr.find("kA") != std::string::npos || objStr.find("kS") != std::string::npos) continue;

        std::stringstream objStream(objStr);
        std::string token;
        std::vector<std::string> partes;
        while (std::getline(objStream, token, ',')) partes.push_back(token);

        int id = 0;
        float x = 0.0f, y = 0.0f;
        bool volteadoY = false;
        int rotacion = 0;
        for (size_t i = 0; i + 1 < partes.size(); i += 2) {
            int key = std::atoi(partes[i].c_str());
            if (key == 1) id = std::atoi(partes[i + 1].c_str());
            else if (key == 2) x = (float)std::atof(partes[i + 1].c_str());
            else if (key == 3) y = (float)std::atof(partes[i + 1].c_str());
            else if (key == 5) volteadoY = (std::atoi(partes[i + 1].c_str()) != 0);
            else if (key == 6) rotacion = (int)std::lround(std::atof(partes[i + 1].c_str()));
        }

        if (id > 0) mapearObjetoGD(id, x, y, volteadoY, rotacion);
    }

    calcularSoportes();
    return !nivel.empty();
}

void cargar_mapa_back_on_track() {
    nivel.clear();
    LEVEL_END_X = 115.0f * GRID_SIZE;
    auto add = [](float gx, float gy, ObjectType t) {
        nivel.push_back({ gx * GRID_SIZE, GROUND_Y - gy * GRID_SIZE, t, false });
    };

    add(12, 1, OBJ_PAD);
    add(16, 2, OBJ_BLOCK); add(17, 2, OBJ_BLOCK); add(18, 2, OBJ_BLOCK);
    add(24, 1, OBJ_SPIKE);
    add(30, 1, OBJ_BLOCK); add(31, 2, OBJ_BLOCK); add(32, 3, OBJ_BLOCK);
    add(35, 3, OBJ_ORB);
    add(38, 3, OBJ_BLOCK);
    add(50, 1, OBJ_SHIP_PORTAL);
    add(60, 1, OBJ_BLOCK); add(60, 6, OBJ_BLOCK);
    add(70, 2, OBJ_BLOCK); add(70, 7, OBJ_BLOCK);
    add(85, 1, OBJ_CUBE_PORTAL);
    add(95, 1, OBJ_SPIKE); add(96, 1, OBJ_SPIKE);
    calcularSoportes();
}

void escanearNiveles() {
    listaNiveles.clear();

    DIR* dir = opendir(LEVEL_PATH);
    if (dir) {
        struct dirent* ent;
        while ((ent = readdir(dir)) != nullptr) {
            std::string nombreArchivo = ent->d_name;
            if (nombreArchivo.size() > 4 &&
                nombreArchivo.substr(nombreArchivo.size() - 4) == ".gmd") {
                std::string base = nombreArchivo.substr(0, nombreArchivo.size() - 4);
                listaNiveles.push_back({
                    base,
                    std::string(LEVEL_PATH) + nombreArchivo,
                    std::string(SONG_PATH) + base + ".mp3",
                    false
                });
            }
        }
        closedir(dir);
    }
    // Orden original de los primeros niveles de Geometry Dash.
    // Los niveles que no estén en esta lista se colocan después, por nombre.
    const std::vector<std::string> ordenOriginal = {
        "StereoMadness",
        "BackOnTrack",
        "Polargeist",
        "DryOut",
        "BaseAfterBase",
        "CantLetGo",
        "Jumper",
        "TimeMachine",
        "Cycles",
        "xStep"
    };

    auto prioridadNivel = [&](const LevelInfo& nivel) {
        for (size_t i = 0; i < ordenOriginal.size(); ++i) {
            if (nivel.nombre == ordenOriginal[i]) return (int)i;
        }
        return (int)ordenOriginal.size();
    };

    std::sort(listaNiveles.begin(), listaNiveles.end(),
        [&](const LevelInfo& a, const LevelInfo& b) {
            int pa = prioridadNivel(a);
            int pb = prioridadNivel(b);
            if (pa != pb) return pa < pb;
            return a.nombre < b.nombre;
        });

    // Siempre anadimos el nivel integrado al final como opcion segura
    listaNiveles.push_back({
        "Back On Track (Demo)",
        "",
        std::string(SONG_PATH) + "BackOnTrack.mp3",
        true
    });
}

void iniciarNivelSeleccionado() {
    const LevelInfo& info = listaNiveles[nivelSeleccionado];

    Mix_HaltMusic(); // para la musica del menu (si no, reiniciar_nivel creeria que ya suena la del nivel)
    if (musicaNivel) {
        Mix_FreeMusic(musicaNivel);
        musicaNivel = nullptr;
    }

    // Los recursos del romfs nuevo son MP3: cargar primero la cancion exacta del nivel.
    musicaNivel = Mix_LoadMUS(info.rutaCancion.c_str());
    if (!musicaNivel) {
        SDL_Log("No se pudo cargar la musica %s: %s", info.rutaCancion.c_str(), Mix_GetError());
        musicaNivel = Mix_LoadMUS(SONG_PATH "BackOnTrack.mp3");
        if (!musicaNivel) SDL_Log("Tampoco se pudo cargar BackOnTrack.mp3: %s", Mix_GetError());
    }

    if (info.esIntegrado || !cargar_nivel_gmd(info.rutaArchivo.c_str())) {
        cargar_mapa_back_on_track();
    }

    if (!sfxExplosion) {
        sfxExplosion = Mix_LoadWAV(EFFECT_PATH "explode_11.ogg");
        if (!sfxExplosion) SDL_Log("No se pudo cargar el sonido de explosion: %s", Mix_GetError());
    }

    intentos = 1;
    construirEspeciales();
    reiniciar_nivel();
    gameState = STATE_PLAYING;
}

// Si fondoColorFijo es true, el fondo usa siempre ese color (menu principal naranja).
bool fondoColorFijo = false;
Uint8 fondoR = 255, fondoG = 130, fondoB = 20;

void dibujarFondoYSuelo(SDL_Renderer* renderer, float camX, bool enNave, float progreso = 0.0f, float camY = 0.0f, float techoP = 0.0f) {
    // El PNG es una textura en escala de grises: ColorMod la tiñe como en GD original.
    struct ColorFondo { Uint8 r, g, b; };
    const ColorFondo paleta[] = {
        { 150, 0, 255  }, // morado (como el GD original)
        { 40, 90, 255  }, // azul
        { 20, 210, 255 }, // celeste
        { 30, 230, 100 }, // verde
        { 255, 220, 30 }, // amarillo
        { 255, 110, 20 }, // naranja
        { 255, 30, 80  }, // rojo/rosa
        { 150, 0, 255  }  // vuelve a morado al final
    };
    const int cantidadColores = (int)(sizeof(paleta) / sizeof(paleta[0]));
    progreso = std::max(0.0f, std::min(1.0f, progreso));

    float tramo = progreso * (cantidadColores - 1);
    int indice = (int)tramo;
    if (indice >= cantidadColores - 1) indice = cantidadColores - 2;
    float mezcla = tramo - indice;

    ColorFondo color;
    color.r = (Uint8)(paleta[indice].r + (paleta[indice + 1].r - paleta[indice].r) * mezcla);
    color.g = (Uint8)(paleta[indice].g + (paleta[indice + 1].g - paleta[indice].g) * mezcla);
    color.b = (Uint8)(paleta[indice].b + (paleta[indice + 1].b - paleta[indice].b) * mezcla);

    if (fondoColorFijo) { color.r = fondoR; color.g = fondoG; color.b = fondoB; }

    // Relleno de respaldo: color liso y brillante (sin oscurecer ni degradado negro).
    SDL_SetRenderDrawColor(renderer, color.r / 8, color.g / 8, color.b / 8, 255);
    SDL_RenderClear(renderer);
    const int sueloY = (int)(GROUND_Y + camY); // el suelo baja cuando la cámara sube

    if (texFondo) {
        // Mosaico cuadrado y grande, como en GD original. Ajusta tileSize si quieres
        // paneles más grandes o más pequeños.
        const int tileSize = 1024; // textura 512x512 a escala 2x, como GD
        const int offset = ((int)(camX * 0.25f) % tileSize + tileSize) % tileSize;
        const int yTop = sueloY - tileSize;

        Uint8 modR = color.r, modG = color.g, modB = color.b;
        if (enNave) {
            modR = (Uint8)std::min(255, (int)modR + 20);
            modG = (Uint8)std::min(255, (int)modG + 20);
            modB = (Uint8)std::min(255, (int)modB + 20);
        }
        SDL_SetTextureColorMod(texFondo, modR, modG, modB);
        SDL_SetTextureAlphaMod(texFondo, 255);
        for (int x = -offset - tileSize; x < SCREEN_WIDTH + tileSize; x += tileSize) {
            SDL_Rect dst = { x, yTop, tileSize, tileSize };
            SDL_RenderCopy(renderer, texFondo, nullptr, &dst);
        }
        SDL_SetTextureColorMod(texFondo, 255, 255, 255);
    } else {
        SDL_SetRenderDrawColor(renderer, color.r * 3 / 4, color.g * 3 / 4, color.b * 3 / 4, 255);
        SDL_Rect bg = { 0, 0, SCREEN_WIDTH, sueloY };
        SDL_RenderFillRect(renderer, &bg);
    }

    // Suelo: textura propia (distinta a la pared), teñida con el color del nivel.
    SDL_Rect groundRect = { 0, sueloY, SCREEN_WIDTH, std::max(0, SCREEN_HEIGHT - sueloY) };
    int altoSuelo = std::max(0, SCREEN_HEIGHT - sueloY);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    if (texSuelo) {
        int tw = 0, th = 0;
        SDL_QueryTexture(texSuelo, nullptr, nullptr, &tw, &th);
        const int tileG = 512; // tamaño en pantalla de cada mosaico del suelo
        const int offG = ((int)camX % tileG + tileG) % tileG;
        SDL_SetTextureColorMod(texSuelo, color.r * 3 / 4, color.g * 3 / 4, color.b * 3 / 4);
        SDL_RenderSetClipRect(renderer, &groundRect);
        for (int x = -offG; x < SCREEN_WIDTH + tileG; x += tileG) {
            SDL_Rect dst = { x, sueloY, tileG, tileG * th / std::max(1, tw) };
            SDL_RenderCopy(renderer, texSuelo, nullptr, &dst);
        }
        SDL_RenderSetClipRect(renderer, nullptr);
        SDL_SetTextureColorMod(texSuelo, 255, 255, 255);
    } else {
        SDL_SetRenderDrawColor(renderer, color.r * 11 / 20, color.g * 11 / 20, color.b * 11 / 20, 255);
        SDL_RenderFillRect(renderer, &groundRect);
        // Paneles del suelo con borde claro, distintos a los de la pared.
        const int panel = 120;
        int offsetGround = (int)camX % panel;
        if (offsetGround < 0) offsetGround += panel;
        SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, 90);
        for (int x = -offsetGround; x < SCREEN_WIDTH + panel; x += panel) {
            SDL_Rect sq = { x + 4, sueloY + 8, panel - 8, panel - 8 };
            SDL_RenderDrawRect(renderer, &sq);
        }
    }

    // Resplandor sobre la línea del suelo.
    for (int i = 1; i <= 6; i++) {
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 30 - i * 4);
        SDL_Rect glow = { 0, sueloY - 2 - i * 2, SCREEN_WIDTH, 2 };
        SDL_RenderFillRect(renderer, &glow);
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_Rect lineRect = { 0, sueloY - 2, SCREEN_WIDTH, 4 };
    SDL_RenderFillRect(renderer, &lineRect);

    // Techo del modo nave: baja desde arriba al entrar y sube al salir.
    if (techoP > 0.01f) {
        const int bordeY = (int)(CEILING_Y + camY - (1.0f - techoP) * 260.0f); // borde inferior del techo
        if (bordeY > 0) {
            SDL_Rect techoRect = { 0, 0, SCREEN_WIDTH, bordeY };
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            if (texSuelo) {
                int tw = 0, th = 0;
                SDL_QueryTexture(texSuelo, nullptr, nullptr, &tw, &th);
                const int tileG = 512;
                const int offG = ((int)camX % tileG + tileG) % tileG;
                const int altoTile = tileG * th / std::max(1, tw);
                SDL_SetTextureColorMod(texSuelo, color.r * 3 / 4, color.g * 3 / 4, color.b * 3 / 4);
                SDL_RenderSetClipRect(renderer, &techoRect);
                for (int x = -offG; x < SCREEN_WIDTH + tileG; x += tileG) {
                    SDL_Rect dst = { x, bordeY - altoTile, tileG, altoTile };
                    SDL_RenderCopyEx(renderer, texSuelo, nullptr, &dst, 0.0, nullptr, SDL_FLIP_VERTICAL);
                }
                SDL_RenderSetClipRect(renderer, nullptr);
                SDL_SetTextureColorMod(texSuelo, 255, 255, 255);
            } else {
                SDL_SetRenderDrawColor(renderer, color.r * 11 / 20, color.g * 11 / 20, color.b * 11 / 20, 255);
                SDL_RenderFillRect(renderer, &techoRect);
                const int panel = 120;
                int offT = (int)camX % panel;
                if (offT < 0) offT += panel;
                SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, 90);
                for (int x = -offT; x < SCREEN_WIDTH + panel; x += panel) {
                    SDL_Rect sq = { x + 4, bordeY - panel + 4, panel - 8, panel - 12 };
                    SDL_RenderDrawRect(renderer, &sq);
                }
            }
            // Resplandor hacia abajo y línea blanca en el borde del techo.
            for (int i = 1; i <= 6; i++) {
                SDL_SetRenderDrawColor(renderer, 255, 255, 255, 30 - i * 4);
                SDL_Rect glow = { 0, bordeY + 2 + (i - 1) * 2, SCREEN_WIDTH, 2 };
                SDL_RenderFillRect(renderer, &glow);
            }
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
            SDL_Rect lineaTecho = { 0, bordeY - 2, SCREEN_WIDTH, 4 };
            SDL_RenderFillRect(renderer, &lineaTecho);
        }
    }
}

void dibujarBloqueGD(SDL_Renderer* renderer, int x, int y, int size) {
    SDL_SetRenderDrawColor(renderer, 12, 18, 35, 255);
    SDL_Rect outer = { x, y, size, size };
    SDL_RenderFillRect(renderer, &outer);

    SDL_SetRenderDrawColor(renderer, 25, 65, 150, 255);
    SDL_Rect inner = { x + 6, y + 6, size - 12, size - 12 };
    SDL_RenderFillRect(renderer, &inner);

    SDL_SetRenderDrawColor(renderer, 12, 18, 35, 255);
    SDL_Rect center = { x + 14, y + 14, size - 28, size - 28 };
    SDL_RenderFillRect(renderer, &center);

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderDrawRect(renderer, &outer);
    SDL_Rect border2 = { x + 1, y + 1, size - 2, size - 2 };
    SDL_RenderDrawRect(renderer, &border2);
}

void dibujarPinchoGD(SDL_Renderer* renderer, float x, float y, float size, bool invertido = false) {
    int ix = (int)x;
    int iy = (int)y;
    int isize = (int)size;
    int half = isize / 2;

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    for (int row = 0; row < isize; ++row) {
        int forma = invertido ? (isize - 1 - row) : row;
        int span = (forma * half) / isize;
        SDL_RenderDrawLine(renderer, ix + half - span, iy + row, ix + half + span, iy + row);
    }

    SDL_SetRenderDrawColor(renderer, 10, 12, 22, 255);
    int innerH = isize - 8;
    for (int row = 0; row < innerH; ++row) {
        int forma = invertido ? (innerH - 1 - row) : row;
        int span = (forma * (half - 4)) / innerH;
        int drawY = invertido ? iy + isize - 6 - row : iy + 6 + row;
        SDL_RenderDrawLine(renderer, ix + half - span, drawY, ix + half + span, drawY);
    }
}

void dibujarPadGD(SDL_Renderer* renderer, int x, int y, int size) {
    SDL_SetRenderDrawColor(renderer, 255, 230, 0, 255);
    SDL_Rect padBase = { x + 6, y + size - 14, size - 12, 14 };
    SDL_RenderFillRect(renderer, &padBase);

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_Rect padGlow = { x + 12, y + size - 10, size - 24, 6 };
    SDL_RenderFillRect(renderer, &padGlow);
}

void dibujarOrbeGD(SDL_Renderer* renderer, int x, int y, int size) {
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_Rect ring = { x + 8, y + 8, size - 16, size - 16 };
    SDL_RenderDrawRect(renderer, &ring);

    SDL_SetRenderDrawColor(renderer, 255, 220, 0, 255);
    SDL_Rect core = { x + 14, y + 14, size - 28, size - 28 };
    SDL_RenderFillRect(renderer, &core);
}

// Portales de gravedad (azul = normal, amarillo = invertida), dibujados por código.
void dibujarPortalGravedad(SDL_Renderer* renderer, float screenX, int drawY, int totalH, bool invertida) {
    const Uint8 cr = invertida ? 255 : 60;
    const Uint8 cg = invertida ? 220 : 150;
    const Uint8 cb = invertida ? 40  : 255;
    const int w = 44;
    const int x = (int)(screenX + GRID_SIZE * 0.5f - w * 0.5f);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, cr, cg, cb, 70);
    SDL_Rect cuerpo = { x, drawY, w, totalH };
    SDL_RenderFillRect(renderer, &cuerpo);
    SDL_SetRenderDrawColor(renderer, cr, cg, cb, 255);
    for (int i = 0; i < 4; ++i) {
        SDL_Rect borde = { x - i, drawY - i, w + 2 * i, totalH + 2 * i };
        SDL_RenderDrawRect(renderer, &borde);
    }
    // Flechas que indican hacia dónde cae el jugador.
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 230);
    const int cx = x + w / 2;
    for (int k = 0; k < 3; ++k) {
        const int baseY = drawY + totalH / 4 + k * (totalH / 4);
        for (int r = 0; r < 12; ++r) {
            const int yy = invertida ? baseY - r : baseY + r;
            SDL_RenderDrawLine(renderer, cx - (12 - r), yy, cx + (12 - r), yy);
        }
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
}

void rellenarCirculo(SDL_Renderer* r, int cx, int cy, int radio);

// Portal de aro eliptico (bola y espejo). simbolo: 1 bola, 2 espejo activar (flechas hacia
// fuera), 3 espejo desactivar (flechas hacia dentro).
void dibujarPortalElipse(SDL_Renderer* r, float screenX, int drawY, int totalH,
                         Uint8 cr, Uint8 cg, Uint8 cb, int simbolo) {
    const float cx = screenX + GRID_SIZE * 0.5f;
    const float cy = drawY + totalH * 0.5f;
    const float a = 24.0f, b = totalH * 0.5f;
    const float pulso = 0.5f + 0.5f * std::sin(SDL_GetTicks() * 0.008f);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    // Relleno translucido.
    SDL_SetRenderDrawColor(r, cr, cg, cb, (Uint8)(55 + 35 * pulso));
    for (int dy = (int)-b; dy <= (int)b; ++dy) {
        float k = 1.0f - (dy * dy) / (b * b);
        if (k < 0.0f) k = 0.0f;
        const int dx = (int)(a * std::sqrt(k));
        SDL_RenderDrawLine(r, (int)cx - dx, (int)cy + dy, (int)cx + dx, (int)cy + dy);
    }

    // Aro grueso (y un segundo aro blanco mas fino por dentro).
    auto aro = [&](float aa, float bb, Uint8 rr, Uint8 gg, Uint8 bl, Uint8 al) {
        SDL_SetRenderDrawColor(r, rr, gg, bl, al);
        const int seg = 56;
        int px = (int)(cx + aa), py = (int)cy;
        for (int i = 1; i <= seg; ++i) {
            const float ang = i * 6.2831853f / seg;
            const int nx = (int)(cx + aa * std::cos(ang)), ny = (int)(cy + bb * std::sin(ang));
            SDL_RenderDrawLine(r, px, py, nx, ny);
            px = nx; py = ny;
        }
    };
    for (int g = -2; g <= 2; ++g) aro(a + g, b + g, cr, cg, cb, 255);
    aro(a - 7.0f, b - 7.0f, 255, 255, 255, (Uint8)(110 + 100 * pulso));

    // Simbolo central.
    SDL_SetRenderDrawColor(r, 255, 255, 255, 235);
    const int icx = (int)cx, icy = (int)cy;
    if (simbolo == 1) {
        rellenarCirculo(r, icx, icy, 12);
        SDL_SetRenderDrawColor(r, cr, cg, cb, 255);
        rellenarCirculo(r, icx, icy, 7);
    } else {
        // linea central discontinua
        for (int y = -30; y <= 30; y += 12) SDL_RenderDrawLine(r, icx, icy + y, icx, icy + y + 6);
        const bool fuera = (simbolo == 2);
        for (int row = -9; row <= 9; ++row) {
            const int len = (int)(11.0f * (1.0f - std::abs(row) / 9.0f));
            if (fuera) {
                SDL_RenderDrawLine(r, icx - 4 - len, icy + row, icx - 4, icy + row);   // apunta a la izquierda
                SDL_RenderDrawLine(r, icx + 4, icy + row, icx + 4 + len, icy + row);   // apunta a la derecha
            } else {
                SDL_RenderDrawLine(r, icx - 15, icy + row, icx - 15 + len, icy + row); // apunta a la derecha
                SDL_RenderDrawLine(r, icx + 15 - len, icy + row, icx + 15, icy + row); // apunta a la izquierda
            }
        }
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
}

void dibujarPortalUnido(SDL_Renderer* renderer, float screenX, float objY, ObjectType type) {
    const int totalH = (int)(GRID_SIZE * 3.0f);
    const int drawY  = (int)(objY - GRID_SIZE * 2.0f);
    if (type == OBJ_GRAV_NORMAL_PORTAL || type == OBJ_GRAV_INV_PORTAL) {
        dibujarPortalGravedad(renderer, screenX, drawY, totalH, type == OBJ_GRAV_INV_PORTAL);
        return;
    }
    if (type == OBJ_BALL_PORTAL || type == OBJ_MIRROR_ON_PORTAL || type == OBJ_MIRROR_OFF_PORTAL) {
        Uint8 cr, cg, cb;
        colorPortal(type, cr, cg, cb);
        dibujarPortalElipse(renderer, screenX, drawY, totalH, cr, cg, cb,
                            type == OBJ_BALL_PORTAL ? 1 : (type == OBJ_MIRROR_ON_PORTAL ? 2 : 3));
        return;
    }
    SDL_Texture* tex = (type == OBJ_SHIP_PORTAL) ? texPortalNave : texPortalCubo;

    if (tex && type != OBJ_ROBOT_PORTAL) {
        // La imagen del portal ya viene completa (aro + cilindro): se escala a 3 bloques
        // de alto manteniendo su proporcion y se centra sobre la columna del portal.
        int tw = 0, th = 0;
        SDL_QueryTexture(tex, nullptr, nullptr, &tw, &th);
        int totalW = (th > 0) ? (int)(totalH * (float)tw / (float)th) : (int)(GRID_SIZE * 1.15f);
        int drawX  = (int)(screenX + GRID_SIZE * 0.5f - totalW * 0.5f);
        SDL_Rect dst = { drawX, drawY, totalW, totalH };
        SDL_RenderCopy(renderer, tex, nullptr, &dst);
    } else {
        int totalW = (int)(GRID_SIZE * 1.15f);
        if (type == OBJ_SHIP_PORTAL) SDL_SetRenderDrawColor(renderer, 235, 60, 190, 255);
        else if (type == OBJ_ROBOT_PORTAL) SDL_SetRenderDrawColor(renderer, 230, 60, 60, 255);
        else SDL_SetRenderDrawColor(renderer, 50, 230, 90, 255);

        SDL_Rect fullPortal = { (int)screenX, drawY, totalW, totalH };
        SDL_RenderFillRect(renderer, &fullPortal);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_RenderDrawRect(renderer, &fullPortal);
    }
}

SDL_Rect obtenerCaraDificultad(const std::string& nombreNivel) {
    std::string n = nombreNivel;
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    // Recortes del spritesheet de caras: Easy, Normal, Hard, Harder, Insane y Demon.
    if (n.find("stereo") != std::string::npos || n.find("backontrack") != std::string::npos || n.find("back on track") != std::string::npos)
        return SDL_Rect{ 0, 0, 120, 120 };       // Easy
    if (n.find("polargeist") != std::string::npos)
        return SDL_Rect{ 122, 0, 120, 120 };     // Normal
    if (n.find("dryout") != std::string::npos || n.find("dry out") != std::string::npos)
        return SDL_Rect{ 244, 0, 120, 120 };     // Hard
    if (n.find("baseafterbase") != std::string::npos || n.find("base after base") != std::string::npos || n.find("jumper") != std::string::npos)
        return SDL_Rect{ 366, 0, 120, 120 };     // Harder
    if (n.find("cantletgo") != std::string::npos || n.find("can't let go") != std::string::npos)
        return SDL_Rect{ 488, 0, 120, 120 };     // Insane-ish placeholder: fifth face
    return SDL_Rect{ 0, 0, 120, 120 };
}

SDL_Rect obtenerEtiquetaDificultad(const std::string& nombreNivel) {
    std::string n = nombreNivel;
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    if (n.find("polargeist") != std::string::npos) return SDL_Rect{ 0, 542, 116, 34 }; // Normal
    if (n.find("dryout") != std::string::npos || n.find("dry out") != std::string::npos) return SDL_Rect{ 0, 398, 116, 34 }; // Hard
    if (n.find("baseafterbase") != std::string::npos || n.find("base after base") != std::string::npos || n.find("jumper") != std::string::npos) return SDL_Rect{ 0, 470, 116, 34 }; // Harder
    if (n.find("cantletgo") != std::string::npos || n.find("can't let go") != std::string::npos) return SDL_Rect{ 0, 614, 116, 34 }; // Insane
    return SDL_Rect{ 0, 578, 116, 34 }; // Easy
}

// ===================================================================
//  MENU ESTILO GEOMETRY DASH + SELECTOR DE ICONOS (GARAJE)
// ===================================================================

// ---- Fuente de bitmap 5x7 (no hace falta SDL_ttf) ----
static const char* FUENTE_CHARS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-/().:'!_";
static const unsigned char FUENTE[][7] = {
    {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, // A B
    {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E}, // C D
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, // E F
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, // G H
    {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, // I J
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, // K L
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, {0x11,0x19,0x15,0x13,0x11,0x11,0x11}, // M N
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, // O P
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, // Q R
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, // S T
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, // U V
    {0x11,0x11,0x11,0x15,0x15,0x15,0x0A}, {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, // W X
    {0x11,0x11,0x11,0x0A,0x04,0x04,0x04}, {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, // Y Z
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, // 0 1
    {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}, // 2 3
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, // 4 5
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, // 6 7
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, // 8 9
    {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, {0x01,0x01,0x02,0x04,0x08,0x10,0x10}, // - /
    {0x02,0x04,0x08,0x08,0x08,0x04,0x02}, {0x08,0x04,0x02,0x02,0x02,0x04,0x08}, // ( )
    {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}, {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00}, // . :
    {0x04,0x04,0x08,0x00,0x00,0x00,0x00}, {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, // ' !
    {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}                                         // _
};

int anchoTexto(const std::string& s, int escala) {
    if (s.empty()) return 0;
    return (int)s.size() * 6 * escala - escala;
}

static void pasadaTexto(SDL_Renderer* r, const std::string& s, int x, int y, int escala, SDL_Color c) {
    std::vector<SDL_Rect> rects;
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    int cx = x;
    for (char ch : s) {
        char u = (char)std::toupper((unsigned char)ch);
        const char* p = (u == ' ') ? nullptr : std::strchr(FUENTE_CHARS, u);
        if (p && *p) {
            const unsigned char* g = FUENTE[p - FUENTE_CHARS];
            for (int fila = 0; fila < 7; ++fila)
                for (int col = 0; col < 5; ++col)
                    if (g[fila] & (0x10 >> col))
                        rects.push_back({ cx + col * escala, y + fila * escala, escala, escala });
        }
        cx += 6 * escala;
    }
    if (!rects.empty()) SDL_RenderFillRects(r, rects.data(), (int)rects.size());
}

// Texto con contorno negro, como en el juego original.
void dibujarTexto(SDL_Renderer* r, const std::string& s, int x, int y, int escala, SDL_Color c = { 255, 255, 255, 255 }) {
    const SDL_Color negro = { 0, 0, 0, 255 };
    const int e = std::max(1, escala / 2);
    pasadaTexto(r, s, x - e, y, escala, negro);
    pasadaTexto(r, s, x + e, y, escala, negro);
    pasadaTexto(r, s, x, y - e, escala, negro);
    pasadaTexto(r, s, x, y + e, escala, negro);
    pasadaTexto(r, s, x, y, escala, c);
}

void dibujarTextoCentrado(SDL_Renderer* r, const std::string& s, int cx, int y, int escala, SDL_Color c = { 255, 255, 255, 255 }) {
    dibujarTexto(r, s, cx - anchoTexto(s, escala) / 2, y, escala, c);
}

// "StereoMadness" -> "Stereo Madness"
std::string nombreBonito(const std::string& n) {
    std::string out;
    for (size_t i = 0; i < n.size(); ++i) {
        if (i > 0 && std::isupper((unsigned char)n[i]) && std::islower((unsigned char)n[i - 1])) out.push_back(' ');
        out.push_back(n[i] == '_' ? ' ' : n[i]);
    }
    return out;
}

void rellenarCirculo(SDL_Renderer* r, int cx, int cy, int radio) {
    for (int dy = -radio; dy <= radio; ++dy) {
        int dx = (int)std::sqrt((float)(radio * radio - dy * dy));
        SDL_RenderDrawLine(r, cx - dx, cy + dy, cx + dx, cy + dy);
    }
}

// Triangulo (flecha) centrado en (cx, cy). dir = +1 derecha, -1 izquierda.
void dibujarFlecha(SDL_Renderer* r, int cx, int cy, int tam, int dir, SDL_Color relleno) {
    auto trazar = [&](int t, SDL_Color c) {
        SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
        const int alto = t * 2;
        for (int row = 0; row <= alto; ++row) {
            int len = (row < t) ? row : (alto - row);
            int y = cy - t + row;
            if (dir > 0) SDL_RenderDrawLine(r, cx - t / 2, y, cx - t / 2 + len, y);
            else         SDL_RenderDrawLine(r, cx + t / 2 - len, y, cx + t / 2, y);
        }
    };
    trazar(tam + 5, SDL_Color{ 0, 0, 0, 255 });
    trazar(tam, relleno);
}

// ---- Cache de texturas de todos los iconos (solo mientras el garaje esta abierto) ----
struct SkinTex { SDL_Texture* t1 = nullptr; SDL_Texture* t2 = nullptr; SDL_Texture* t3 = nullptr; };
std::vector<SkinTex> cacheSkins;

void liberarCacheSkins() {
    for (auto& s : cacheSkins) {
        if (s.t1) SDL_DestroyTexture(s.t1);
        if (s.t2) SDL_DestroyTexture(s.t2);
        if (s.t3) SDL_DestroyTexture(s.t3);
    }
    cacheSkins.clear();
}

// Dibuja un icono de la lista con los colores elegidos (mismo orden de capas que en juego).
void dibujarSkinCapas(SDL_Renderer* r, int idx, const SDL_Rect* dst, double angulo) {
    if (idx < 0 || idx >= (int)cacheSkins.size()) return;
    SkinTex& s = cacheSkins[idx];
    if (!s.t1) return;
    const ColorGD& c1 = PALETA[colorPrimario];
    const ColorGD& c2 = PALETA[colorSecundario];
    SDL_SetTextureColorMod(s.t1, c1.r, c1.g, c1.b);
    if (s.t2) SDL_SetTextureColorMod(s.t2, c2.r, c2.g, c2.b);
    // Se ajusta al cuadro sin deformar (la nave es mas ancha que alta).
    SDL_Rect ajustado = *dst;
    int tw = 0, th = 0;
    if (SDL_QueryTexture(s.t1, nullptr, nullptr, &tw, &th) == 0 && tw > 0 && th > 0 && tw != th) {
        if (tw > th) { ajustado.h = dst->w * th / tw; ajustado.y = dst->y + (dst->h - ajustado.h) / 2; }
        else         { ajustado.w = dst->h * tw / th; ajustado.x = dst->x + (dst->w - ajustado.w) / 2; }
    }
    dst = &ajustado;
    if (s.t3) {
        if (s.t2) SDL_RenderCopyEx(r, s.t2, nullptr, dst, angulo, nullptr, SDL_FLIP_NONE);
        SDL_RenderCopyEx(r, s.t1, nullptr, dst, angulo, nullptr, SDL_FLIP_NONE);
        SDL_RenderCopyEx(r, s.t3, nullptr, dst, angulo, nullptr, SDL_FLIP_NONE);
    } else {
        SDL_RenderCopyEx(r, s.t1, nullptr, dst, angulo, nullptr, SDL_FLIP_NONE);
        if (s.t2) SDL_RenderCopyEx(r, s.t2, nullptr, dst, angulo, nullptr, SDL_FLIP_NONE);
    }
}

// ---- Geometria del garaje ----
// El garaje tiene tres pestanas: 0 = cubo, 1 = nave, 2 = bola.
int garageModo = 0;
std::vector<SkinInfo>& listaModo(int m) { return m == 0 ? listaSkins : (m == 1 ? listaNaves : listaBolas); }
int& seleccionModo(int m) { return m == 0 ? skinSeleccionada : (m == 1 ? naveSeleccionada : bolaSeleccionada); }
const char* NOMBRE_MODO[3] = { "CUBO", "NAVE", "BOLA" };
SDL_Rect rectTabGarage(int i) { return SDL_Rect{ SCREEN_WIDTH / 2 - 235 + i * 160, 94, 150, 32 }; }

const int SKINS_POR_PAGINA = 8;
const int COLORES_POR_FILA = 15;
int garagePagina = 0;

SDL_Rect btnGarageOpen  = { SCREEN_WIDTH / 2 - 55, 500, 110, 110 };   // boton del menu
SDL_Rect btnGarageBack  = { 10, 5, 85, 100 };
SDL_Rect btnGarageLeft  = { 46, 295, 56, 80 };
SDL_Rect btnGarageRight = { SCREEN_WIDTH - 102, 295, 56, 80 };

SDL_Rect celdaSkin(int slot) {
    const int celda = 120, sep = 12;
    const int total = SKINS_POR_PAGINA * (celda + sep) - sep;
    return SDL_Rect{ (SCREEN_WIDTH - total) / 2 + slot * (celda + sep), 270, celda, celda };
}

SDL_Rect rectColor(int selector, int idx) {
    const int fila = idx / COLORES_POR_FILA, col = idx % COLORES_POR_FILA;
    const int y0 = (selector == 0) ? 412 : 542;
    return SDL_Rect{ 250 + col * 56, y0 + fila * 56, 48, 48 };
}

int totalPaginasGarage() {
    return std::max(1, ((int)listaModo(garageModo).size() + SKINS_POR_PAGINA - 1) / SKINS_POR_PAGINA);
}

// Carga las miniaturas de la pestana actual.
void recargarCacheGarage() {
    liberarCacheSkins();
    std::vector<SkinInfo>& lista = listaModo(garageModo);
    cacheSkins.resize(lista.size());
    for (size_t i = 0; i < lista.size(); ++i) {
        if (garageModo == 2 && lista[i].ruta1.empty()) {     // bola original generada por codigo
            cacheSkins[i].t1 = crearTexturaBola(renderer, true);
            cacheSkins[i].t2 = crearTexturaBola(renderer, false);
            continue;
        }
        cacheSkins[i].t1 = cargarTextura(renderer, lista[i].ruta1.c_str());
        if (!lista[i].ruta2.empty()) cacheSkins[i].t2 = cargarTextura(renderer, lista[i].ruta2.c_str());
        if (!lista[i].ruta3.empty()) cacheSkins[i].t3 = cargarTextura(renderer, lista[i].ruta3.c_str());
    }
    garagePagina = seleccionModo(garageModo) / SKINS_POR_PAGINA;
}

void cambiarModoGarage(int nuevo) {
    garageModo = (nuevo % 3 + 3) % 3;
    recargarCacheGarage();
}

// Aplica la seleccion de la pestana actual al juego.
void aplicarSeleccionGarage() {
    if (garageModo == 0) cargarSkinSeleccionada();
    else if (garageModo == 1) cargarNaveSeleccionada();
    else cargarBolaSeleccionada();
}

void abrirGarage() {
    recargarCacheGarage();
    gameState = STATE_GARAGE;
}

void cerrarGarage() {
    liberarCacheSkins();
    gameState = STATE_MENU;
}

void cambiarSkinGarage(int delta) {
    const int n = (int)listaModo(garageModo).size();
    if (n == 0) return;
    int& sel = seleccionModo(garageModo);
    sel = (sel + delta + n) % n;
    aplicarSeleccionGarage();
    garagePagina = sel / SKINS_POR_PAGINA;
}

void cambiarPaginaGarage(int delta) {
    const int n = totalPaginasGarage();
    garagePagina = (garagePagina + delta + n) % n;
}

// ---- Musica del menu ----
void iniciarMusicaMenu() {
    if (!musicaMenu) return;
    Mix_HaltMusic();
    Mix_PlayMusic(musicaMenu, -1);
}

void volverAlMenu() {
    Mix_HaltMusic();
    isPaused = false;
    gameState = STATE_LEVELS;      // como en el original, se vuelve a la seleccion de nivel
    iniciarMusicaMenu();
}

// ---- Dibujo del menu principal ----
// Helper definido junto a los controles del menu principal.
static void circuloContorno(SDL_Renderer* r, int cx, int cy, int rad, SDL_Color c);

// Color del selector: cada nivel recibe un tono distinto siguiendo una paleta.
static SDL_Color colorFondoSelector(int indice) {
    static const SDL_Color paleta[] = {
        { 18, 42, 220, 255 },   // azul
        { 15, 155, 70, 255 },  // verde
        { 190, 35, 38, 255 },  // rojo
        { 105, 35, 185, 255 }, // morado
        { 220, 105, 18, 255 }, // naranja
        { 0, 145, 180, 255 },  // cyan
        { 170, 45, 115, 255 }, // rosa
        { 75, 105, 35, 255 }   // verde oliva
    };
    const int n = (int)(sizeof(paleta) / sizeof(paleta[0]));
    return paleta[(indice < 0 ? 0 : indice) % n];
}

static void dibujarBarraProgreso(SDL_Renderer* r, int x, int y, int w, int h,
                                 int porcentaje, SDL_Color color) {
    porcentaje = std::max(0, std::min(100, porcentaje));
    SDL_Rect sombra = { x, y + 3, w, h };
    SDL_SetRenderDrawColor(r, 0, 0, 25, 190);
    SDL_RenderFillRect(r, &sombra);

    SDL_Rect fondo = { x, y, w, h };
    SDL_SetRenderDrawColor(r, 4, 5, 75, 235);
    SDL_RenderFillRect(r, &fondo);

    if (porcentaje > 0) {
        SDL_Rect relleno = { x, y, std::max(1, w * porcentaje / 100), h };
        SDL_SetRenderDrawColor(r, color.r, color.g, color.b, 255);
        SDL_RenderFillRect(r, &relleno);
    }
}

void dibujarMenuNiveles(SDL_Renderer* renderer, float menuScroll) {
    const SDL_Color color = colorFondoSelector(nivelSeleccionado);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    // Fondo teñido: el PNG blanco se colorea en tiempo real, como en Geometry Dash.
    SDL_SetRenderDrawColor(renderer, color.r / 5, color.g / 5, color.b / 4, 255);
    SDL_RenderClear(renderer);

    if (texNivelFondo) {
        SDL_SetTextureColorMod(texNivelFondo, color.r, color.g, color.b);
        SDL_SetTextureAlphaMod(texNivelFondo, 255);
        SDL_Rect fondo = { 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT };
        SDL_RenderCopy(renderer, texNivelFondo, nullptr, &fondo);
        SDL_SetTextureColorMod(texNivelFondo, 255, 255, 255);
    }

    // Degradado azul/oscuro hacia la parte inferior y paneles geométricos sutiles.
    for (int i = 0; i < 18; ++i) {
        const int y = SCREEN_HEIGHT - 190 + i * 11;
        SDL_Rect banda = { 0, y, SCREEN_WIDTH, 12 };
        SDL_SetRenderDrawColor(renderer, 0, 0, 35, (Uint8)(10 + i * 4));
        SDL_RenderFillRect(renderer, &banda);
    }
    SDL_SetRenderDrawColor(renderer, 0, 15, 90, 55);
    for (int x = 0; x < SCREEN_WIDTH; x += 120) {
        SDL_Rect panel = { x + 5, 585, 112, 135 };
        SDL_RenderDrawRect(renderer, &panel);
    }

    // Barra decorativa superior.
    if (texNivelBarra) {
        int bw = 612, bh = 72;
        SDL_Rect top = { (SCREEN_WIDTH - bw) / 2, -8, bw, bh };
        SDL_RenderCopy(renderer, texNivelBarra, nullptr, &top);
    }

    // Flecha de volver, arriba a la izquierda.
    if (texNivelFlecha) {
        SDL_Rect back = { 22, 10, 52, 82 };
        SDL_RenderCopy(renderer, texNivelFlecha, nullptr, &back);
    } else {
        dibujarFlecha(renderer, 52, 52, 28, -1, SDL_Color{ 90, 255, 70, 255 });
    }

    // Botones informativos de la parte superior derecha.
    circuloContorno(renderer, SCREEN_WIDTH - 42, 150, 21, SDL_Color{ 0, 205, 245, 255 });
    dibujarTextoCentrado(renderer, "i", SCREEN_WIDTH - 42, 134, 5);
    circuloContorno(renderer, SCREEN_WIDTH - 42, 238, 21, SDL_Color{ 90, 220, 65, 255 });
    dibujarTextoCentrado(renderer, "!", SCREEN_WIDTH - 42, 222, 5);

    if (listaNiveles.empty()) {
        dibujarTextoCentrado(renderer, "NO HAY NIVELES", SCREEN_WIDTH / 2, 300, 6);
        return;
    }

    const LevelInfo& nivelInfo = listaNiveles[nivelSeleccionado];
    const std::string nombre = nombreBonito(nivelInfo.nombre);

    // Tarjeta principal del nivel.
    SDL_Rect tarjeta = btnMenuPlay;
    SDL_Rect sombra = { tarjeta.x + 5, tarjeta.y + 7, tarjeta.w, tarjeta.h };
    SDL_SetRenderDrawColor(renderer, 0, 0, 30, 150);
    SDL_RenderFillRect(renderer, &sombra);
    SDL_SetRenderDrawColor(renderer, 3, 5, 72, 235);
    SDL_RenderFillRect(renderer, &tarjeta);

    // Cara de dificultad del spritesheet existente.
    SDL_Rect caraDestino = { tarjeta.x + 34, tarjeta.y + 45, 68, 68 };
    if (texCarasDificultad) {
        SDL_Rect caraOrigen = obtenerCaraDificultad(nivelInfo.nombre);
        SDL_RenderCopy(renderer, texCarasDificultad, &caraOrigen, &caraDestino);
    } else {
        circuloContorno(renderer, caraDestino.x + 34, caraDestino.y + 34, 30,
                        SDL_Color{ 0, 210, 245, 255 });
    }

    // Nombre del nivel y datos disponibles.
    int escalaNombre = 7;
    while (escalaNombre > 3 && anchoTexto(nombre, escalaNombre) > tarjeta.w - 180)
        --escalaNombre;
    dibujarTexto(renderer, nombre, tarjeta.x + 125, tarjeta.y + 58, escalaNombre);

    // El codigo actual aun no guarda monedas ni estrellas; no mostramos valores inventados.

    // Modo normal y práctica.
    dibujarTextoCentrado(renderer, "NORMAL MODE", SCREEN_WIDTH / 2, 325, 5);
    dibujarBarraProgreso(renderer, tarjeta.x, 365, tarjeta.w, 36, 0,
                         SDL_Color{ 0, 245, 25, 255 });
    dibujarTextoCentrado(renderer, "0%", SCREEN_WIDTH / 2, 371, 5);

    dibujarTextoCentrado(renderer, "PRACTICE MODE", SCREEN_WIDTH / 2, 435, 5);
    dibujarBarraProgreso(renderer, tarjeta.x, 475, tarjeta.w, 36, 0,
                         SDL_Color{ 0, 245, 25, 255 });
    dibujarTextoCentrado(renderer, "0%", SCREEN_WIDTH / 2, 481, 5);

    // Flechas grandes para cambiar entre niveles.
    if (texNivelFlecha) {
        SDL_Rect izquierda = { 24, 290, 48, 104 };
        SDL_Rect derecha = { SCREEN_WIDTH - 72, 290, 48, 104 };
        SDL_RenderCopy(renderer, texNivelFlecha, nullptr, &izquierda);
        SDL_RenderCopyEx(renderer, texNivelFlecha, nullptr, &derecha, 0.0,
                         nullptr, SDL_FLIP_HORIZONTAL);
    } else {
        dibujarFlecha(renderer, 58, 342, 34, -1, SDL_Color{ 255, 255, 255, 255 });
        dibujarFlecha(renderer, SCREEN_WIDTH - 58, 342, 34, +1,
                      SDL_Color{ 255, 255, 255, 255 });
    }

    // Separador inferior y zona de soundtrack.
    SDL_SetRenderDrawColor(renderer, 80, 110, 255, 210);
    SDL_RenderDrawLine(renderer, 0, 565, SCREEN_WIDTH, 565);
    dibujarTextoCentrado(renderer, "DOWNLOAD THE SOUNDTRACK", SCREEN_WIDTH / 2, 585, 4);

    // Indicadores de páginas/niveles (máximo 20 puntos visibles).
    const int total = (int)listaNiveles.size();
    const int visibles = std::min(total, 20);
    const int spacing = 25;
    const int startX = SCREEN_WIDTH / 2 - (visibles - 1) * spacing / 2;
    for (int i = 0; i < visibles; ++i) {
        int indice = i;
        if (total > visibles) {
            const int inicio = std::max(0, std::min(total - visibles, nivelSeleccionado - visibles / 2));
            indice = inicio + i;
        }
        SDL_SetRenderDrawColor(renderer, indice == nivelSeleccionado ? 255 : 135,
                               indice == nivelSeleccionado ? 255 : 145,
                               indice == nivelSeleccionado ? 255 : 155, 255);
        rellenarCirculo(renderer, startX + i * spacing, 654, 7);
    }

    // Decoraciones originales de las esquinas inferiores.
    if (texNivelEsquinas) {
        SDL_Rect izq = { -4, SCREEN_HEIGHT - 145, 150, 150 };
        SDL_Rect der = { SCREEN_WIDTH - 146, SCREEN_HEIGHT - 145, 150, 150 };
        SDL_RenderCopy(renderer, texNivelEsquinas, nullptr, &izq);
        SDL_RenderCopyEx(renderer, texNivelEsquinas, nullptr, &der, 0.0,
                         nullptr, SDL_FLIP_HORIZONTAL);
    }

    // La zona de la tarjeta es también el botón de entrar al nivel;
    // flechas y volver conservan sus controles existentes.
}

// ---- Menu principal (como el del juego original) ----
static void rectContorno(SDL_Renderer* r, SDL_Rect q, SDL_Color c, int borde = 2) {
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    SDL_Rect o = { q.x - borde, q.y - borde, q.w + 2 * borde, q.h + 2 * borde };
    SDL_RenderFillRect(r, &o);
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
    SDL_RenderFillRect(r, &q);
}

static void circuloContorno(SDL_Renderer* r, int cx, int cy, int rad, SDL_Color c) {
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    rellenarCirculo(r, cx, cy, rad + 3);
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
    rellenarCirculo(r, cx, cy, rad);
}

static void lineaGruesa(SDL_Renderer* r, int x1, int y1, int x2, int y2, int g, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
    const float dx = (float)(x2 - x1), dy = (float)(y2 - y1);
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1.0f) return;
    const float nx = -dy / len, ny = dx / len;
    for (int k = -g / 2; k <= g / 2; ++k) {
        const int ox = (int)std::lround(nx * k), oy = (int)std::lround(ny * k);
        SDL_RenderDrawLine(r, x1 + ox, y1 + oy, x2 + ox, y2 + oy);
        SDL_RenderDrawLine(r, x1 + ox + 1, y1 + oy, x2 + ox + 1, y2 + oy);
    }
}

static void trianguloPlay(SDL_Renderer* r, int cx, int cy, int alto, SDL_Color c) {
    const int w = (int)(alto * 0.9f);
    const int x0 = cx - w / 3;
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
    for (int row = 0; row <= alto; ++row) {
        const int d = (row <= alto / 2) ? row : (alto - row);
        const int len = (int)((float)d * w / (alto * 0.5f));
        SDL_RenderDrawLine(r, x0, cy - alto / 2 + row, x0 + len, cy - alto / 2 + row);
    }
}

// Boton en forma de cruz verde con las esquinas cian, como los del menu original.
static void dibujarBotonCruz(SDL_Renderer* r, int cx, int cy, int tam) {
    const int h = tam / 2;
    const int brazo = (int)(tam * 0.29f);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 90);                       // sombra
    SDL_Rect sh = { cx - h + 7, cy - h + 9, tam, tam };
    SDL_RenderFillRect(r, &sh);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);

    // Cuadrado cian (las esquinas se quedan a la vista entre los brazos).
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    SDL_Rect ob = { cx - h - 4, cy - h - 4, tam + 8, tam + 8 };
    SDL_RenderFillRect(r, &ob);
    SDL_SetRenderDrawColor(r, 45, 225, 225, 255);
    SDL_Rect cian = { cx - h, cy - h, tam, tam };
    SDL_RenderFillRect(r, &cian);
    SDL_SetRenderDrawColor(r, 150, 255, 255, 255);
    SDL_Rect cianBrillo = { cx - h, cy - h, tam, tam / 10 };
    SDL_RenderFillRect(r, &cianBrillo);

    // Brazos verdes con contorno negro.
    const SDL_Rect horiz = { cx - h, cy - brazo, tam, 2 * brazo };
    const SDL_Rect vert  = { cx - brazo, cy - h, 2 * brazo, tam };
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    SDL_Rect oh = { horiz.x - 4, horiz.y - 4, horiz.w + 8, horiz.h + 8 };
    SDL_Rect ov = { vert.x - 4, vert.y - 4, vert.w + 8, vert.h + 8 };
    SDL_RenderFillRect(r, &oh);
    SDL_RenderFillRect(r, &ov);
    SDL_SetRenderDrawColor(r, 70, 205, 50, 255);
    SDL_RenderFillRect(r, &horiz);
    SDL_RenderFillRect(r, &vert);
    SDL_SetRenderDrawColor(r, 150, 250, 80, 255);                 // brillo superior
    SDL_Rect bh = { horiz.x, horiz.y, horiz.w, horiz.h / 4 };
    SDL_Rect bv = { vert.x, vert.y, vert.w, vert.h / 24 + 2 };
    SDL_RenderFillRect(r, &bh);
    SDL_RenderFillRect(r, &bv);
    SDL_SetRenderDrawColor(r, 40, 150, 40, 255);                  // sombra inferior
    SDL_Rect sh2 = { horiz.x, horiz.y + horiz.h - horiz.h / 6, horiz.w, horiz.h / 6 };
    SDL_RenderFillRect(r, &sh2);
}

static void dibujarBotonRedondo(SDL_Renderer* r, int cx, int cy, int rad) {
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);   rellenarCirculo(r, cx, cy, rad + 3);
    SDL_SetRenderDrawColor(r, 255, 255, 255, 255); rellenarCirculo(r, cx, cy, rad);
    SDL_SetRenderDrawColor(r, 20, 120, 30, 255);   rellenarCirculo(r, cx, cy, rad - 3);
    SDL_SetRenderDrawColor(r, 60, 205, 55, 255);   rellenarCirculo(r, cx, cy + 2, rad - 5);
    SDL_SetRenderDrawColor(r, 130, 255, 100, 255); rellenarCirculo(r, cx, cy - 7, rad - 14);
    SDL_SetRenderDrawColor(r, 60, 205, 55, 255);   rellenarCirculo(r, cx, cy + 4, rad - 14);
}

void dibujarMenuPrincipal(SDL_Renderer* renderer, float scroll) {
    // Fondo naranja como en la captura del juego original.
    fondoColorFijo = true; fondoR = 255; fondoG = 135; fondoB = 25;
    dibujarFondoYSuelo(renderer, scroll, false, 0.0f);
    fondoColorFijo = false;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 60);                 // barra inferior algo mas oscura
    SDL_Rect barra = { 0, (int)GROUND_Y, SCREEN_WIDTH, SCREEN_HEIGHT - (int)GROUND_Y };
    SDL_RenderFillRect(renderer, &barra);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);

    // Logo "Geometry Dash" con un ligero balanceo.
    const int bob = (int)(std::sin(scroll * 0.03f) * 4.0f);
    if (texLogo) {
        int lw = 0, lh = 0;
        SDL_QueryTexture(texLogo, nullptr, nullptr, &lw, &lh);
        const int w = 800, h = (lw > 0) ? (int)(800.0f * lh / lw) : 96;
        SDL_Rect dst = { (SCREEN_WIDTH - w) / 2, 62 + bob, w, h };
        SDL_RenderCopy(renderer, texLogo, nullptr, &dst);
    } else {
        dibujarTextoCentrado(renderer, "GEOMETRY DASH", SCREEN_WIDTH / 2, 70 + bob, 10, SDL_Color{ 150, 255, 40, 255 });
    }

    // Iconos (izquierda)
    {
        const int cx = btnMainIconos.x + btnMainIconos.w / 2, cy = btnMainIconos.y + btnMainIconos.h / 2;
        if (texBtnCruz) { SDL_Rect bq = { cx - btnMainIconos.w / 2, cy - btnMainIconos.h / 2, btnMainIconos.w, btnMainIconos.h }; SDL_RenderCopy(renderer, texBtnCruz, nullptr, &bq); }
        else dibujarBotonCruz(renderer, cx, cy, btnMainIconos.w);
        SDL_Rect ic = { cx - 36, cy - 36, 72, 72 };
        if (texCubo1) dibujarCuboCapas(renderer, &ic, 0.0);
        else { SDL_SetRenderDrawColor(renderer, 255, 220, 0, 255); SDL_RenderFillRect(renderer, &ic); }
    }
    // Jugar (centro, mas grande, con un pequeno latido)
    {
        const int cx = btnMainJugar.x + btnMainJugar.w / 2, cy = btnMainJugar.y + btnMainJugar.h / 2;
        const int tam = btnMainJugar.w - 20 + (int)(4.0f * std::sin(scroll * 0.06f));
        if (texBtnJugar) {
            SDL_Rect bq = { cx - tam / 2, cy - tam / 2, tam, tam };
            SDL_RenderCopy(renderer, texBtnJugar, nullptr, &bq);
        } else {
            dibujarBotonCruz(renderer, cx, cy, tam);
            trianguloPlay(renderer, cx + 3, cy, 112, SDL_Color{ 0, 0, 0, 255 });
            trianguloPlay(renderer, cx + 3, cy, 96, SDL_Color{ 255, 232, 0, 255 });
            trianguloPlay(renderer, cx + 3, cy - 10, 52, SDL_Color{ 255, 250, 120, 255 });
        }
    }
    // Creador (derecha): herramientas cruzadas
    {
        const int cx = btnMainCreador.x + btnMainCreador.w / 2, cy = btnMainCreador.y + btnMainCreador.h / 2;
        if (texBtnCreador) {
            SDL_Rect bq = { cx - btnMainCreador.w / 2, cy - btnMainCreador.h / 2, btnMainCreador.w, btnMainCreador.h };
            SDL_RenderCopy(renderer, texBtnCreador, nullptr, &bq);
        } else {
        dibujarBotonCruz(renderer, cx, cy, btnMainCreador.w);
        lineaGruesa(renderer, cx - 32, cy - 32, cx + 32, cy + 32, 17, SDL_Color{ 0, 0, 0, 255 });
        lineaGruesa(renderer, cx + 32, cy - 32, cx - 32, cy + 32, 17, SDL_Color{ 0, 0, 0, 255 });
        lineaGruesa(renderer, cx - 30, cy - 30, cx + 30, cy + 30, 9, SDL_Color{ 235, 185, 40, 255 });
        lineaGruesa(renderer, cx + 30, cy - 30, cx - 30, cy + 30, 9, SDL_Color{ 235, 185, 40, 255 });
        rectContorno(renderer, SDL_Rect{ cx - 42, cy - 40, 24, 16 }, SDL_Color{ 200, 205, 215, 255 });   // cabeza del martillo
        rectContorno(renderer, SDL_Rect{ cx + 22, cy - 40, 20, 20 }, SDL_Color{ 200, 205, 215, 255 });   // llave
        }
    }

    // Botones redondos de abajo: logros, ajustes, estadisticas, musica y noticias.
    const SDL_Color amarillo = { 255, 215, 30, 255 };
    for (int i = 0; i < 5; ++i) {
        const SDL_Rect q = rectBotonAbajo(i);
        const int cx = q.x + q.w / 2, cy = q.y + q.h / 2;
        if (texBtnAbajo[i]) { SDL_RenderCopy(renderer, texBtnAbajo[i], nullptr, &q); continue; }
        dibujarBotonRedondo(renderer, cx, cy, q.w / 2 - 2);
        if (i == 0) {                                   // trofeo
            rectContorno(renderer, SDL_Rect{ cx - 22, cy - 22, 8, 12 }, amarillo);
            rectContorno(renderer, SDL_Rect{ cx + 14, cy - 22, 8, 12 }, amarillo);
            rectContorno(renderer, SDL_Rect{ cx - 14, cy - 26, 28, 26 }, amarillo);
            rectContorno(renderer, SDL_Rect{ cx - 4, cy, 8, 12 }, amarillo);
            rectContorno(renderer, SDL_Rect{ cx - 14, cy + 12, 28, 7 }, amarillo);
        } else if (i == 1) {                            // engranaje
            for (int k = 0; k < 8; ++k) {
                const float ang = k * 0.7853982f;
                rectContorno(renderer, SDL_Rect{ cx + (int)(std::cos(ang) * 22) - 5, cy + (int)(std::sin(ang) * 22) - 5, 10, 10 }, amarillo);
            }
            circuloContorno(renderer, cx, cy, 18, amarillo);
            SDL_SetRenderDrawColor(renderer, 40, 160, 45, 255);
            rellenarCirculo(renderer, cx, cy, 8);
        } else if (i == 2) {                            // grafica de barras
            rectContorno(renderer, SDL_Rect{ cx - 24, cy - 2, 14, 24 }, amarillo);
            rectContorno(renderer, SDL_Rect{ cx - 7, cy - 18, 14, 40 }, amarillo);
            rectContorno(renderer, SDL_Rect{ cx + 10, cy - 10, 14, 32 }, amarillo);
        } else if (i == 3) {                            // nota musical
            circuloContorno(renderer, cx - 8, cy + 14, 9, amarillo);
            rectContorno(renderer, SDL_Rect{ cx + 0, cy - 20, 5, 36 }, amarillo);
            rectContorno(renderer, SDL_Rect{ cx + 5, cy - 20, 14, 9 }, amarillo);
        } else {                                        // noticias (globo)
            circuloContorno(renderer, cx, cy, 26, SDL_Color{ 40, 130, 235, 255 });
            SDL_SetRenderDrawColor(renderer, 60, 200, 70, 255);
            rellenarCirculo(renderer, cx - 10, cy - 8, 8);
            rellenarCirculo(renderer, cx + 12, cy + 8, 7);
            dibujarTextoCentrado(renderer, "NEWS", cx, cy - 7, 2);
        }
    }

    // Firma RobTop abajo a la izquierda.
    if (texRobTop) {
        int rw = 0, rh = 0;
        SDL_QueryTexture(texRobTop, nullptr, nullptr, &rw, &rh);
        const int w = 150, h = (rw > 0) ? (int)(150.0f * rh / rw) : 50;
        SDL_Rect dst = { 34, SCREEN_HEIGHT - h - 30, w, h };
        SDL_RenderCopy(renderer, texRobTop, nullptr, &dst);
    }
}

// Mensaje corto en pantalla (para los botones que aun no hacen nada).
void dibujarToast(SDL_Renderer* r) {
    if (toastFrames <= 0) return;
    const int alfa = std::min(255, toastFrames * 12);
    const int esc = 3;
    const int w = anchoTexto(toastTexto, esc) + 44, h = 7 * esc + 30;
    SDL_Rect caja = { (SCREEN_WIDTH - w) / 2, 492, w, h };
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 0, 0, 0, (Uint8)(alfa * 3 / 4));
    SDL_RenderFillRect(r, &caja);
    SDL_SetRenderDrawColor(r, 255, 255, 255, (Uint8)alfa);
    SDL_RenderDrawRect(r, &caja);
    dibujarTextoCentrado(r, toastTexto, SCREEN_WIDTH / 2, caja.y + 15, esc, SDL_Color{ 255, 255, 255, (Uint8)alfa });
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    --toastFrames;
}

// ---- Dibujo del garaje (seleccion de icono y colores) ----
void dibujarGarage(SDL_Renderer* renderer, float scroll) {
    dibujarFondoYSuelo(renderer, scroll, false, 1.0f / 7.0f);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    SDL_Rect panel = { 30, 30, SCREEN_WIDTH - 60, SCREEN_HEIGHT - 60 };
    SDL_SetRenderDrawColor(renderer, 6, 18, 60, 225);
    SDL_RenderFillRect(renderer, &panel);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderDrawRect(renderer, &panel);
    SDL_Rect panel2 = { panel.x + 1, panel.y + 1, panel.w - 2, panel.h - 2 };
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderDrawRect(renderer, &panel2);

    // Boton de volver
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_Rect bb = { btnGarageBack.x - 3, btnGarageBack.y - 3, btnGarageBack.w + 6, btnGarageBack.h + 6 };
    SDL_RenderFillRect(renderer, &bb);
    SDL_SetRenderDrawColor(renderer, 30, 190, 60, 255);
    SDL_RenderFillRect(renderer, &btnGarageBack);
    dibujarFlecha(renderer, btnGarageBack.x + 45, btnGarageBack.y + 33, 18, -1, SDL_Color{ 255, 255, 255, 255 });

    dibujarTextoCentrado(renderer, "ELIGE TU ICONO", SCREEN_WIDTH / 2, 48, 6);

    // Pestanas: cubo / nave / bola
    for (int i = 0; i < 3; ++i) {
        SDL_Rect t = rectTabGarage(i);
        const bool activa = (i == garageModo);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_Rect tb = { t.x - 2, t.y - 2, t.w + 4, t.h + 4 };
        SDL_RenderFillRect(renderer, &tb);
        if (activa) SDL_SetRenderDrawColor(renderer, 40, 200, 60, 255);
        else        SDL_SetRenderDrawColor(renderer, 20, 40, 100, 255);
        SDL_RenderFillRect(renderer, &t);
        dibujarTextoCentrado(renderer, NOMBRE_MODO[i], t.x + t.w / 2, t.y + 6, 3,
                             activa ? SDL_Color{ 255, 255, 255, 255 } : SDL_Color{ 150, 170, 220, 255 });
    }

    std::vector<SkinInfo>& listaAct = listaModo(garageModo);
    const int selAct = seleccionModo(garageModo);

    // Vista previa grande del icono elegido
    SDL_Rect previa = { SCREEN_WIDTH / 2 - 55, 130, 110, 110 };
    dibujarSkinCapas(renderer, selAct, &previa, 0.0);
    if (!listaAct.empty())
        dibujarTextoCentrado(renderer, nombreBonito(listaAct[selAct].nombre) + "  " +
            std::to_string(selAct + 1) + "/" + std::to_string((int)listaAct.size()),
            SCREEN_WIDTH / 2, 244, 3);

    // Rejilla de iconos (pagina actual)
    const int n = (int)listaAct.size();
    for (int slot = 0; slot < SKINS_POR_PAGINA; ++slot) {
        const int idx = garagePagina * SKINS_POR_PAGINA + slot;
        SDL_Rect c = celdaSkin(slot);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 140);
        SDL_RenderFillRect(renderer, &c);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 70);
        SDL_RenderDrawRect(renderer, &c);
        if (idx >= n) continue;
        SDL_Rect ic = { c.x + 15, c.y + 15, 90, 90 };
        dibujarSkinCapas(renderer, idx, &ic, 0.0);
        if (idx == selAct) {
            SDL_SetRenderDrawColor(renderer, 255, 255, 0, 255);
            for (int g = 0; g < 4; ++g) {
                SDL_Rect f = { c.x - g, c.y - g, c.w + 2 * g, c.h + 2 * g };
                SDL_RenderDrawRect(renderer, &f);
            }
        }
    }
    if (totalPaginasGarage() > 1) {
        dibujarFlecha(renderer, btnGarageLeft.x + 28,  btnGarageLeft.y + 40,  26, -1, SDL_Color{ 90, 255, 70, 255 });
        dibujarFlecha(renderer, btnGarageRight.x + 28, btnGarageRight.y + 40, 26, +1, SDL_Color{ 90, 255, 70, 255 });
        dibujarTextoCentrado(renderer, std::to_string(garagePagina + 1) + "/" + std::to_string(totalPaginasGarage()),
                             SCREEN_WIDTH / 2, 390, 3);
    }

    // Selectores de color 1 y 2
    const char* etiquetas[2] = { "COLOR 1", "COLOR 2" };
    const int ySeleccion[2] = { 412, 542 };
    const int idxColor[2] = { colorPrimario, colorSecundario };
    for (int s = 0; s < 2; ++s) {
        dibujarTexto(renderer, etiquetas[s], 62, ySeleccion[s] + 40, 3);
        for (int i = 0; i < NUM_COLORES; ++i) {
            SDL_Rect q = rectColor(s, i);
            SDL_SetRenderDrawColor(renderer, PALETA[i].r, PALETA[i].g, PALETA[i].b, 255);
            SDL_RenderFillRect(renderer, &q);
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            SDL_RenderDrawRect(renderer, &q);
            if (i == idxColor[s]) {
                SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                for (int g = 1; g <= 3; ++g) {
                    SDL_Rect f = { q.x - g, q.y - g, q.w + 2 * g, q.h + 2 * g };
                    SDL_RenderDrawRect(renderer, &f);
                }
            }
        }
    }
}

void dibujarHUDyPausa(SDL_Renderer* renderer, float progreso) {
    int barW = 460;
    int barH = 22;
    int barX = (SCREEN_WIDTH - barW) / 2;
    int barY = 26;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 140);
    SDL_Rect barBg = { barX, barY, barW, barH };
    SDL_RenderFillRect(renderer, &barBg);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);

    if (progreso < 0.0f) progreso = 0.0f;
    if (progreso > 1.0f) progreso = 1.0f;

    int fillW = (int)((barW - 6) * progreso);
    if (fillW > 0) {
        SDL_SetRenderDrawColor(renderer, 60, 255, 80, 255);
        SDL_Rect barFill = { barX + 3, barY + 3, fillW, barH - 6 };
        SDL_RenderFillRect(renderer, &barFill);
    }

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderDrawRect(renderer, &barBg);

    dibujarTextoCentrado(renderer, "ATTEMPT " + std::to_string(intentos),
                         SCREEN_WIDTH / 2, barY + barH + 10, 3);

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 130);
    SDL_RenderFillRect(renderer, &btnPauseRect);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderDrawRect(renderer, &btnPauseRect);
    SDL_Rect pauseBar1 = { btnPauseRect.x + 17, btnPauseRect.y + 13, 8, 30 };
    SDL_Rect pauseBar2 = { btnPauseRect.x + 31, btnPauseRect.y + 13, 8, 30 };
    SDL_RenderFillRect(renderer, &pauseBar1);
    SDL_RenderFillRect(renderer, &pauseBar2);

    // Monedas del nivel: doradas las recogidas, apagadas las que faltan.
    for (int i = 0; i < monedasTotal && i < 6; ++i) {
        SDL_Rect r = { 24 + i * 38, 18, 30, 34 };
        if (texMoneda) {
            const bool cogida = i < monedasRecogidas;
            SDL_SetTextureColorMod(texMoneda, cogida ? 255 : 70, cogida ? 255 : 70, cogida ? 255 : 70);
            SDL_SetTextureAlphaMod(texMoneda, cogida ? 255 : 150);
            SDL_RenderCopy(renderer, texMoneda, nullptr, &r);
            SDL_SetTextureColorMod(texMoneda, 255, 255, 255);
            SDL_SetTextureAlphaMod(texMoneda, 255);
        }
    }

    if (isPaused) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 170);
        SDL_Rect overlay = { 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT };
        SDL_RenderFillRect(renderer, &overlay);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);

        // Verde: Reanudar
        SDL_SetRenderDrawColor(renderer, 50, 220, 80, 255);
        SDL_RenderFillRect(renderer, &btnResumeRect);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_RenderDrawRect(renderer, &btnResumeRect);

        // Amarillo: Reiniciar
        SDL_SetRenderDrawColor(renderer, 240, 180, 30, 255);
        SDL_RenderFillRect(renderer, &btnRestartRect);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_RenderDrawRect(renderer, &btnRestartRect);

        // Rojo: Volver al menu de niveles
        SDL_SetRenderDrawColor(renderer, 220, 60, 60, 255);
        SDL_RenderFillRect(renderer, &btnMenuExitRect);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_RenderDrawRect(renderer, &btnMenuExitRect);
    }

    if (levelCompleted) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 160);
        SDL_Rect overlay = { 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT };
        SDL_RenderFillRect(renderer, &overlay);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);

        SDL_SetRenderDrawColor(renderer, 60, 255, 100, 255);
        SDL_Rect winBox = { SCREEN_WIDTH / 2 - 220, SCREEN_HEIGHT / 2 - 70, 440, 140 };
        SDL_RenderFillRect(renderer, &winBox);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_RenderDrawRect(renderer, &winBox);
    }
}

int main(int argc, char* argv[]) {
#ifdef __WIIU__
    romfsInit();
#endif

    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) < 0) {
        return -1;
    }

    IMG_Init(IMG_INIT_PNG);
    int mixFlags = Mix_Init(MIX_INIT_MP3 | MIX_INIT_OGG);
    if ((mixFlags & MIX_INIT_MP3) == 0) {
        SDL_Log("Aviso: SDL_mixer no pudo inicializar soporte MP3: %s", Mix_GetError());
    }
    if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048) < 0) {
        SDL_Log("No se pudo abrir audio: %s", Mix_GetError());
    }

    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) {
            SDL_GameControllerOpen(i);
        }
    }

    window = SDL_CreateWindow("Geometry Dash",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        SCREEN_WIDTH, SCREEN_HEIGHT, SDL_WINDOW_FULLSCREEN);

    renderer = SDL_CreateRenderer(window, -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);

    escanearSkins();
    cargarSkinSeleccionada();
    escanearNaves();
    cargarNaveSeleccionada();
    escanearBolas();
    texRobot1 = cargarTextura(renderer, ASSET_PATH "robot_01_001.png");
    texRobot2 = cargarTextura(renderer, ASSET_PATH "robot_01_2_001.png");

    // Bola y particulas se generan por codigo; la escena se dibuja a una textura solo
    // cuando el portal espejo la voltea.
    cargarBolaSeleccionada();
    texEscena = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET,
                                  SCREEN_WIDTH, SCREEN_HEIGHT);
    if (!texEscena) SDL_Log("Sin textura de escena (el portal espejo no se vera volteado): %s", SDL_GetError());

    aplicarColores();

    texFondo = cargarTextura(renderer, BACKGROUND_PATH "game_bg_01_001.png");
    // Textura del suelo (opcional): si no existe, se dibuja por código.
    texSuelo = cargarTextura(renderer, BACKGROUND_PATH "groundSquare_01_001.png");
    if (!texFondo) SDL_Log("No se pudo cargar el fondo: %s", BACKGROUND_PATH "game_bg_01_001.png");

    texBloque = cargarTextura(renderer, OBJECT_PATH "RegularBlock01.png");
    texPincho = cargarTextura(renderer, OBJECT_PATH "RegularSpike03.png");
    texEspinas = cargarTextura(renderer, OBJECT_PATH "ThornPit01.png");
    texSoporte = cargarTextura(renderer, OBJECT_PATH "images.png");
    texPad    = cargarTextura(renderer, OBJECT_PATH "YellowJumpPad.png");
    texPadAzul = crearTexturaPadAzul(renderer, OBJECT_PATH "YellowJumpPad.png");
    texMoneda = cargarTextura(renderer, OBJECT_PATH "SecretCoin.png");
    sfxMoneda = Mix_LoadWAV(EFFECT_PATH "playSound_01.ogg");
    if (!sfxMoneda) SDL_Log("No se pudo cargar el sonido de la moneda: %s", Mix_GetError());
    texOrbe   = cargarTextura(renderer, OBJECT_PATH "Yellow_Orb.png");
    texCarasDificultad = cargarTextura(renderer, FACE_PATH "PC _ Computer - Geometry Dash - Miscellaneous - Difficulty Faces.png");

    // Portales: una sola imagen por portal (CubePortal.png y ShipPortal.png en romfs/portales)
    texPortalCubo = cargarTextura(renderer, PORTAL_PATH "CubePortal.png");
    texPortalNave = cargarTextura(renderer, PORTAL_PATH "ShipPortal.png");

    texLogo = cargarTextura(renderer, LOGO_PATH "GeometryDash.png");
    // Recursos del selector de niveles (PNG individuales del romfs).
#ifdef __WIIU__
    texNivelFondo = cargarTextura(renderer, "romfs:/menú de niveles/game_bg_13_001.png");
    texNivelFlecha = cargarTextura(renderer, "romfs:/menú de niveles/arrow.png");
    texNivelEsquinas = cargarTextura(renderer, "romfs:/menú de niveles/corner_squares.png");
    texNivelBarra = cargarTextura(renderer, "romfs:/menú de niveles/top_bar.png");
#else
    texNivelFondo = cargarTextura(renderer, "/storage/emulated/0/romfs/menú de niveles/game_bg_13_001.png");
    texNivelFlecha = cargarTextura(renderer, "/storage/emulated/0/romfs/menú de niveles/arrow.png");
    texNivelEsquinas = cargarTextura(renderer, "/storage/emulated/0/romfs/menú de niveles/corner_squares.png");
    texNivelBarra = cargarTextura(renderer, "/storage/emulated/0/romfs/menú de niveles/top_bar.png");
#endif

    texRobTop = cargarTextura(renderer, LOGO_PATH "RobTop.png");
    texBtnCruz    = cargarTextura(renderer, BOTON_PATH "boton_cruz.png");
    texBtnJugar   = cargarTextura(renderer, BOTON_PATH "boton_jugar.png");
    texBtnCreador = cargarTextura(renderer, BOTON_PATH "boton_creador.png");
    {
        const char* nombresBtn[5] = { "boton_logros.png", "boton_ajustes.png", "boton_estadisticas.png",
                                      "boton_musica.png", "boton_noticias.png" };
        for (int i = 0; i < 5; ++i) texBtnAbajo[i] = cargarTextura(renderer, (std::string(BOTON_PATH) + nombresBtn[i]).c_str());
    }

    // Musica del menu (romfs/efectos/menuLoop.mp3)
    musicaMenu = Mix_LoadMUS(EFFECT_PATH "menuLoop.mp3");
    if (!musicaMenu) SDL_Log("No se pudo cargar la musica del menu: %s", Mix_GetError());

    escanearNiveles();
    gameState = STATE_MENU;
    iniciarMusicaMenu();

    bool running = true;
    bool holdingJump = false;
    bool justPressedJump = false;
    int jumpBufferFrames = 0;
    const int JUMP_BUFFER_MAX = 8;
    float menuScroll = 0.0f;

    while (running) {
        // Limitar el juego a 60 FPS para que la velocidad no dependa
        // de si el móvil/pantalla funciona a 90 o 120 Hz.
        Uint32 frameStart = SDL_GetTicks();
        justPressedJump = false;
        SDL_Event e;

        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;

            // Android envía un clic de ratón "falso" además del toque: se ignora
            // para que cada toque cuente una sola vez.
            if (e.type == SDL_MOUSEBUTTONDOWN && e.button.which == SDL_TOUCH_MOUSEID) continue;

            // Mandos que se conectan con el juego ya abierto
            if (e.type == SDL_CONTROLLERDEVICEADDED) {
                SDL_GameControllerOpen(e.cdevice.which);
            }

            // --- CONTROLES EN EL MENU PRINCIPAL ---
            if (gameState == STATE_MENU) {
                if (e.type == SDL_FINGERDOWN || e.type == SDL_MOUSEBUTTONDOWN) {
                    int tapX, tapY;
                    posicionToque(e, tapX, tapY);
                    if (puntoEnRect(tapX, tapY, btnMainJugar)) {
                        gameState = STATE_LEVELS;
                    } else if (puntoEnRect(tapX, tapY, btnMainIconos)) {
                        abrirGarage();
                    } else if (puntoEnRect(tapX, tapY, btnMainCreador)) {
                        mostrarToast("CREADOR - PROXIMAMENTE");
                    } else {
                        for (int i = 0; i < 5; ++i)
                            if (puntoEnRect(tapX, tapY, rectBotonAbajo(i))) mostrarToast(TEXTO_BOTON_ABAJO[i]);
                    }
                } else if (e.type == SDL_KEYDOWN && e.key.repeat == 0) {
                    if (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_SPACE) {
                        gameState = STATE_LEVELS;
                    } else if (e.key.keysym.sym == SDLK_g || e.key.keysym.sym == SDLK_UP || e.key.keysym.sym == SDLK_DOWN) {
                        abrirGarage();
                    } else if (e.key.keysym.sym == SDLK_ESCAPE) {
                        running = false;
                    }
                } else if (e.type == SDL_CONTROLLERBUTTONDOWN) {
                    if (e.cbutton.button == SDL_CONTROLLER_BUTTON_A || e.cbutton.button == SDL_CONTROLLER_BUTTON_START ||
                        e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) {
                        gameState = STATE_LEVELS;
                    } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_X ||
                               e.cbutton.button == SDL_CONTROLLER_BUTTON_Y ||
                               e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_LEFT ||
                               e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP ||
                               e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) {
                        abrirGarage();
                    }
                }
                continue;
            }

            // --- CONTROLES EN LA SELECCION DE NIVEL ---
            if (gameState == STATE_LEVELS) {
                const int nNiveles = (int)listaNiveles.size();
                if (e.type == SDL_FINGERDOWN || e.type == SDL_MOUSEBUTTONDOWN) {
                    int tapX, tapY;
                    posicionToque(e, tapX, tapY);

                    if (puntoEnRect(tapX, tapY, btnGarageBack)) {
                        gameState = STATE_MENU;
                    } else if (puntoEnRect(tapX, tapY, btnMenuPrev)) {
                        nivelSeleccionado = (nivelSeleccionado - 1 + nNiveles) % nNiveles;
                    } else if (puntoEnRect(tapX, tapY, btnMenuNext)) {
                        nivelSeleccionado = (nivelSeleccionado + 1) % nNiveles;
                    } else if (puntoEnRect(tapX, tapY, btnMenuPlay)) {
                        iniciarNivelSeleccionado();
                        holdingJump = false;
                    }
                } else if (e.type == SDL_KEYDOWN && e.key.repeat == 0) {
                    if (e.key.keysym.sym == SDLK_LEFT) {
                        nivelSeleccionado = (nivelSeleccionado - 1 + nNiveles) % nNiveles;
                    } else if (e.key.keysym.sym == SDLK_RIGHT) {
                        nivelSeleccionado = (nivelSeleccionado + 1) % nNiveles;
                    } else if (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_SPACE) {
                        iniciarNivelSeleccionado();
                        holdingJump = false;
                    } else if (e.key.keysym.sym == SDLK_ESCAPE) {
                        gameState = STATE_MENU;
                    }
                } else if (e.type == SDL_CONTROLLERBUTTONDOWN) {
                    if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_LEFT) {
                        nivelSeleccionado = (nivelSeleccionado - 1 + nNiveles) % nNiveles;
                    } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) {
                        nivelSeleccionado = (nivelSeleccionado + 1) % nNiveles;
                    } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_A || e.cbutton.button == SDL_CONTROLLER_BUTTON_START) {
                        iniciarNivelSeleccionado();
                        holdingJump = false;
                    } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_B) {
                        gameState = STATE_MENU;
                    }
                }
                continue;
            }

            // --- CONTROLES EN EL GARAJE (seleccion de icono y colores) ---
            if (gameState == STATE_GARAGE) {
                if (e.type == SDL_FINGERDOWN || e.type == SDL_MOUSEBUTTONDOWN) {
                    int tapX, tapY;
                    posicionToque(e, tapX, tapY);

                    bool tabTocada = false;
                    for (int i = 0; i < 3; ++i) {
                        if (puntoEnRect(tapX, tapY, rectTabGarage(i))) { cambiarModoGarage(i); tabTocada = true; }
                    }
                    if (tabTocada) {
                        // ya se cambio de pestana
                    } else if (puntoEnRect(tapX, tapY, btnGarageBack)) {
                        cerrarGarage();
                    } else if (totalPaginasGarage() > 1 && puntoEnRect(tapX, tapY, btnGarageLeft)) {
                        cambiarPaginaGarage(-1);
                    } else if (totalPaginasGarage() > 1 && puntoEnRect(tapX, tapY, btnGarageRight)) {
                        cambiarPaginaGarage(1);
                    } else {
                        for (int slot = 0; slot < SKINS_POR_PAGINA; ++slot) {
                            const int idx = garagePagina * SKINS_POR_PAGINA + slot;
                            if (idx < (int)listaModo(garageModo).size() && puntoEnRect(tapX, tapY, celdaSkin(slot))) {
                                seleccionModo(garageModo) = idx;
                                aplicarSeleccionGarage();
                            }
                        }
                        for (int s = 0; s < 2; ++s) {
                            for (int i = 0; i < NUM_COLORES; ++i) {
                                if (puntoEnRect(tapX, tapY, rectColor(s, i))) {
                                    if (s == 0) colorPrimario = i; else colorSecundario = i;
                                    aplicarColores();
                                }
                            }
                        }
                    }
                } else if (e.type == SDL_KEYDOWN && e.key.repeat == 0) {
                    if (e.key.keysym.sym == SDLK_LEFT) cambiarSkinGarage(-1);
                    else if (e.key.keysym.sym == SDLK_RIGHT) cambiarSkinGarage(1);
                    else if (e.key.keysym.sym == SDLK_UP) cambiarModoGarage(garageModo - 1);
                    else if (e.key.keysym.sym == SDLK_DOWN) cambiarModoGarage(garageModo + 1);
                    else if (e.key.keysym.sym == SDLK_c) cambiarColor(0, 1);
                    else if (e.key.keysym.sym == SDLK_v) cambiarColor(1, 1);
                    else if (e.key.keysym.sym == SDLK_ESCAPE || e.key.keysym.sym == SDLK_RETURN) cerrarGarage();
                } else if (e.type == SDL_CONTROLLERBUTTONDOWN) {
                    if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_LEFT) cambiarSkinGarage(-1);
                    else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) cambiarSkinGarage(1);
                    else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP) cambiarModoGarage(garageModo - 1);
                    else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) cambiarModoGarage(garageModo + 1);
                    else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_X) cambiarColor(0, 1);
                    else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_Y) cambiarColor(1, 1);
                    else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_B ||
                             e.cbutton.button == SDL_CONTROLLER_BUTTON_A ||
                             e.cbutton.button == SDL_CONTROLLER_BUTTON_START) cerrarGarage();
                }
                continue;
            }

            // --- CONTROLES JUGANDO ---
            if ((e.type == SDL_KEYDOWN && e.key.repeat == 0 && (e.key.keysym.sym == SDLK_p || e.key.keysym.sym == SDLK_ESCAPE)) ||
                (e.type == SDL_CONTROLLERBUTTONDOWN && e.cbutton.button == SDL_CONTROLLER_BUTTON_START)) {
                alternarPausa();
                continue;
            }

            if (e.type == SDL_FINGERDOWN || e.type == SDL_MOUSEBUTTONDOWN) {
                int tapX, tapY;
                posicionToque(e, tapX, tapY);

                if (levelCompleted) {
                    volverAlMenu();
                    holdingJump = false;
                    continue;
                }
                if (isPaused) {
                    if (puntoEnRect(tapX, tapY, btnResumeRect) || puntoEnRect(tapX, tapY, btnPauseRect)) {
                        alternarPausa();
                    } else if (puntoEnRect(tapX, tapY, btnRestartRect)) {
                        reiniciar_nivel();
                        holdingJump = false;
                        jumpBufferFrames = 0;
                    } else if (puntoEnRect(tapX, tapY, btnMenuExitRect)) {
                        volverAlMenu();
                        holdingJump = false;
                    }
                    continue;
                }
                if (puntoEnRect(tapX, tapY, btnPauseRect)) {
                    alternarPausa();
                    continue;
                }

                if (!holdingJump) {
                    justPressedJump = true;
                    jumpBufferFrames = JUMP_BUFFER_MAX;
                }
                holdingJump = true;
            }
            else if ((e.type == SDL_KEYDOWN && e.key.repeat == 0) ||
                     (e.type == SDL_CONTROLLERBUTTONDOWN && e.cbutton.button == SDL_CONTROLLER_BUTTON_A)) {
                if (levelCompleted) {
                    volverAlMenu();
                    holdingJump = false;
                } else if (isPaused) {
                    alternarPausa();
                } else {
                    if (!holdingJump) {
                        justPressedJump = true;
                        jumpBufferFrames = JUMP_BUFFER_MAX;
                    }
                    holdingJump = true;
                }
            }

            if (e.type == SDL_FINGERUP || e.type == SDL_MOUSEBUTTONUP || e.type == SDL_KEYUP ||
                (e.type == SDL_CONTROLLERBUTTONUP && e.cbutton.button == SDL_CONTROLLER_BUTTON_A)) {
                holdingJump = false;
                robotJumpFrames = 0;
            }
        }

        if (gameState == STATE_MENU || gameState == STATE_GARAGE || gameState == STATE_LEVELS) {
            menuScroll += 4.0f;
            if (gameState == STATE_GARAGE) dibujarGarage(renderer, menuScroll);
            else if (gameState == STATE_LEVELS) dibujarMenuNiveles(renderer, menuScroll);
            else dibujarMenuPrincipal(renderer, menuScroll);
            dibujarToast(renderer);
            SDL_RenderPresent(renderer);
            Uint32 menuFrameTime = SDL_GetTicks() - frameStart;
            if (menuFrameTime < 17) SDL_Delay(17 - menuFrameTime);
            continue;
        }

        if (delayMuerte > 0) {
            actualizarParticulas();
            --delayMuerte;
            if (delayMuerte == 0) {
                ++intentos;
                reiniciar_nivel();
            }
        } else if (!isPaused && !levelCompleted) {
            cameraX += MOVE_SPEED;
            float worldPlayerX = cameraX + playerX;

            // El nivel acaba al llegar al final o cuando termina la cancion, siempre que
            // ya se haya pasado el ultimo objeto (asi no se corta ninguna parte jugable).
            const bool cancionTerminada = musicaNivel && !Mix_PlayingMusic() &&
                                          worldPlayerX >= LEVEL_END_X - LEVEL_END_MARGIN;
            if (worldPlayerX >= LEVEL_END_X || cancionTerminada) {
                levelCompleted = true;
                holdingJump = false;
                Mix_HaltMusic();
            }

            if (isShipMode) {
                if (holdingJump) {
                    playerVelY -= SHIP_ACCEL_UP;
                    if (playerVelY < -SHIP_MAX_UP) playerVelY = -SHIP_MAX_UP;
                } else {
                    playerVelY += SHIP_ACCEL_DOWN;
                    if (playerVelY > SHIP_MAX_DOWN) playerVelY = SHIP_MAX_DOWN;
                }
                isGrounded = false;
            } else if (isBallMode) {
                // Bola: al tocar estando en una superficie se invierte la gravedad y rueda
                // hasta la superficie contraria (hace falta un toque nuevo para cada cambio).
                if (isGrounded && jumpBufferFrames > 0) {
                    gravedadInvertida = !gravedadInvertida;
                    playerY = ESPEJO_Y - GRID_SIZE - playerY;   // misma posicion en pantalla, fisica espejada
                    playerVelY = BALL_SWITCH_IMPULSE;           // despega al instante sin necesidad de gravedad excesiva
                    isGrounded = false;
                    jumpBufferFrames = 0;
                    justPressedJump = false;
                    explosionParticulas(cameraX + playerX + GRID_SIZE * 0.5f,
                                        (gravedadInvertida ? GROUND_Y - GRID_SIZE : CEILING_Y) + GRID_SIZE * 0.5f,
                                        8, 3.5f, 14.0f, 7.0f, 255, 255, 255);
                }
                playerVelY += GRAVITY * BALL_GRAVITY_MULT;
                if (playerVelY > BALL_MAX_VEL) playerVelY = BALL_MAX_VEL;
            } else if (isRobotMode) {
                if (isGrounded && holdingJump) {
                    playerVelY = JUMP_FORCE * 0.75f;
                    isGrounded = false;
                    robotJumpFrames = 1;
                } else if (holdingJump && robotJumpFrames > 0 && robotJumpFrames < MAX_ROBOT_FRAMES) {
                    playerVelY -= 0.65f;
                    robotJumpFrames++;
                }
                playerVelY += GRAVITY;
            } else {
                // Salta al pulsar (con un pequeno margen de buffer) y, como en GD,
                // sigue saltando al aterrizar mientras se mantiene pulsado.
                if (isGrounded && (jumpBufferFrames > 0 || holdingJump)) {
                    playerVelY = JUMP_FORCE;
                    isGrounded = false;
                    jumpBufferFrames = 0;
                    justPressedJump = false;
                }
                playerVelY += GRAVITY;
            }

            float prevPlayerY = playerY;
            playerY += playerVelY;
            isGrounded = false;

            // Con el cubo en gravedad invertida no hay techo: el "suelo" espejado no existe y el cubo
            // solo se detiene en bloques (como en GD). En nave y bola el techo sigue en su sitio.
            const bool sinTecho = gravedadInvertida && !isShipMode && !isBallMode;
            if (!sinTecho && playerY + GRID_SIZE >= GROUND_Y) {
                playerY = GROUND_Y - GRID_SIZE;
                playerVelY = 0.0f;
                isGrounded = true;
            }

            if ((isShipMode || isBallMode || sinTecho) && playerY < CEILING_Y) {
                playerY = CEILING_Y;                      // el suelo real de la pantalla sigue ahi
                if (playerVelY < 0.0f) playerVelY = 0.0f;
                if (sinTecho) isGrounded = true;
            }

            bool murio = false;
            // Sin techo, si el cubo se va muy arriba del nivel muere (no hay nada que lo pare).
            if (sinTecho && ESPEJO_Y - GRID_SIZE - playerY < CEILING_Y - 700.0f) murio = true;

            // Convierte la Y de un rectángulo del mundo al espacio de la física: con la
            // gravedad invertida se espeja, así el cubo "cae" hacia el techo con las
            // mismas reglas de siempre (suelo, bloques, saltos...).
            auto fy = [&](float y, float h) { return gravedadInvertida ? (ESPEJO_Y - y - h) : y; };

            for (auto& obj : nivel) {
                if (obj.x < worldPlayerX - 200.0f || obj.x > worldPlayerX + 200.0f) continue;
                const float oy = fy(obj.y, GRID_SIZE);

                if (obj.type == OBJ_BLOCK) {
                    // Solo los bloques elevados se convierten en plataformas
                    // flotantes. Los bloques a nivel del suelo conservan su
                    // colision solida y su sprite cuadrado original.
                    const bool esPlataformaFlotante = esPlataformaFina(obj);
                    if (esPlataformaFlotante) {
                        const float plataformaH = 24.0f;
                        const float plataformaY = fy(obj.y + (GRID_SIZE - 24.0f) * 0.5f, plataformaH);
                        if (hayColision(worldPlayerX + 5.0f, playerY + 4.0f,
                                        GRID_SIZE - 10.0f, GRID_SIZE - 4.0f,
                                        obj.x, plataformaY, GRID_SIZE, plataformaH)) {
                            // Plataforma de una sola cara: se aterriza por arriba.
                            if (prevPlayerY + GRID_SIZE <= plataformaY + 10.0f &&
                                playerVelY >= 0.0f) {
                                playerY = plataformaY - GRID_SIZE;
                                playerVelY = 0.0f;
                                isGrounded = true;
                            }
                            else if (isShipMode && prevPlayerY >= plataformaY + plataformaH - 4.0f &&
                                     playerVelY <= 0.0f) {
                                playerY = plataformaY + plataformaH;
                                playerVelY = 0.0f;
                            }
                        }
                    } else {
                        if (hayColision(worldPlayerX + 4, playerY + 4, GRID_SIZE - 8, GRID_SIZE - 8, obj.x, oy, GRID_SIZE, GRID_SIZE)) {
                            if (prevPlayerY + GRID_SIZE <= oy + 8.0f && playerVelY >= 0.0f) {
                                playerY = oy - GRID_SIZE;
                                playerVelY = 0.0f;
                                isGrounded = true;
                            }
                            else if (isShipMode && prevPlayerY >= oy + GRID_SIZE + playerVelY - 6.0f && playerVelY <= 0.0f) {
                                playerY = oy + GRID_SIZE;
                                playerVelY = 0.0f;
                            }
                            else {
                                murio = true;
                                break;
                            }
                        }
                    }
                }
                else if (obj.type == OBJ_SPIKE) {
                    // La colision sigue el tamaño y la orientación visual del pincho.
                    const RectF hb = hitboxPincho(obj, obj.x, obj.y);
                    const float CUBE_MARGEN = 10.0f;
                    if (hayColision(worldPlayerX + CUBE_MARGEN, playerY + CUBE_MARGEN,
                                    GRID_SIZE - 2 * CUBE_MARGEN, GRID_SIZE - 2 * CUBE_MARGEN,
                                    hb.x, fy(hb.y, hb.h), hb.w, hb.h)) {
                        murio = true;
                        break;
                    }
                }
                else if (obj.type == OBJ_THORN) {
                    // Las espinas del techo solo existen mientras se ve el techo (nave o gravedad invertida).
                    if (obj.invertido && !((isShipMode || isBallMode) && techoProgreso > 0.5f)) continue;
                    const RectF hb = hitboxEspinas(obj, obj.x, obj.y);
                    const float CUBE_MARGEN = 10.0f;
                    if (hayColision(worldPlayerX + CUBE_MARGEN, playerY + CUBE_MARGEN,
                                    GRID_SIZE - 2 * CUBE_MARGEN, GRID_SIZE - 2 * CUBE_MARGEN,
                                    hb.x, fy(hb.y, hb.h), hb.w, hb.h)) {
                        murio = true;
                        break;
                    }
                }
                else if (obj.type == OBJ_COIN) {
                    if (!obj.triggered && hayColision(worldPlayerX + 2.0f, playerY + 2.0f, GRID_SIZE - 4.0f, GRID_SIZE - 4.0f,
                                                      obj.x + 4.0f, fy(obj.y + 2.0f, GRID_SIZE - 4.0f), GRID_SIZE - 8.0f, GRID_SIZE - 4.0f)) {
                        obj.triggered = true;
                        ++monedasRecogidas;
                        explosionParticulas(obj.x + GRID_SIZE * 0.5f, obj.y + GRID_SIZE * 0.5f, 26, 7.0f, 26.0f, 10.0f, 255, 215, 60);
                        if (sfxMoneda) Mix_PlayChannel(-1, sfxMoneda, 0);
                    }
                }
                else if (obj.type == OBJ_GRAV_PAD) {
                    // Pad azul: al tocarlo la gravedad pasa a la direccion hacia la que apunta el pad
                    // (pad en el suelo -> gravedad invertida, pad en el techo -> gravedad normal)
                    // y el jugador sale lanzado hacia ese lado.
                    const float padCentro = obj.y + GRID_SIZE * 0.5f;
                    const float padZonaH = 26.0f;
                    if (!obj.triggered && hayColision(worldPlayerX + 5.0f, playerY, GRID_SIZE - 10.0f, GRID_SIZE,
                                                      obj.x + 4.0f, fy(padCentro - padZonaH * 0.5f, padZonaH),
                                                      GRID_SIZE - 8.0f, padZonaH)) {
                        obj.triggered = true;
                        const bool nuevaInvertida = !obj.invertido;
                        if (nuevaInvertida != gravedadInvertida) {
                            gravedadInvertida = nuevaInvertida;
                            playerY = ESPEJO_Y - GRID_SIZE - playerY;
                            prevPlayerY = ESPEJO_Y - GRID_SIZE - prevPlayerY;
                        }
                        playerVelY = BLUE_PAD_FORCE;          // "hacia abajo" en la fisica ya espejada
                        isGrounded = false;
                        jumpBufferFrames = 0;
                        explosionParticulas(obj.x + GRID_SIZE * 0.5f, padCentro, 18, 6.0f, 22.0f, 9.0f, 60, 150, 255);
                    }
                }
                else if (obj.type == OBJ_PAD) {
                    if (!obj.triggered && hayColision(worldPlayerX + 5.0f, playerY + GRID_SIZE * 0.70f, GRID_SIZE - 10.0f, GRID_SIZE * 0.30f, obj.x + 4.0f, fy(obj.y + GRID_SIZE * 0.80f, GRID_SIZE * 0.18f), GRID_SIZE - 8.0f, GRID_SIZE * 0.18f)) {
                        playerVelY = PAD_FORCE;
                        isGrounded = false;
                        obj.triggered = true;
                        explosionParticulas(obj.x + GRID_SIZE * 0.5f, obj.y + GRID_SIZE - 10.0f, 18, 6.0f, 22.0f, 9.0f, 255, 235, 70);
                        jumpBufferFrames = 0;
                    }
                }
                else if (obj.type == OBJ_ORB) {
                    if (!obj.triggered && (justPressedJump || jumpBufferFrames > 0) && hayColision(worldPlayerX - 15, playerY - 15, GRID_SIZE + 30, GRID_SIZE + 30, obj.x, oy, GRID_SIZE, GRID_SIZE)) {
                        playerVelY = isBallMode ? BALL_ORB_FORCE : (JUMP_FORCE * 1.05f);
                        isGrounded = false;
                        obj.triggered = true;
                        explosionParticulas(obj.x + GRID_SIZE * 0.5f, obj.y + GRID_SIZE * 0.5f, 20, 6.5f, 24.0f, 9.0f, 255, 230, 60);
                        justPressedJump = false;
                        jumpBufferFrames = 0;
                    }
                }
                else if (obj.type == OBJ_SHIP_PORTAL || obj.type == OBJ_CUBE_PORTAL || obj.type == OBJ_ROBOT_PORTAL ||
                         obj.type == OBJ_BALL_PORTAL) {
                    const bool grande = (obj.type == OBJ_BALL_PORTAL);
                    const float mx = grande ? PORTAL_MARGEN_X : 0.0f, my = grande ? PORTAL_MARGEN_Y : 0.0f;
                    float portalH = GRID_SIZE * 3.0f + 2.0f * my;
                    float portalY = fy(obj.y - GRID_SIZE * 2.0f - my, portalH);
                    if (!obj.triggered && hayColision(worldPlayerX, playerY, GRID_SIZE, GRID_SIZE, obj.x - mx, portalY, GRID_SIZE + 2.0f * mx, portalH)) {
                        obj.triggered = true;
                        isShipMode  = (obj.type == OBJ_SHIP_PORTAL);
                        isRobotMode = (obj.type == OBJ_ROBOT_PORTAL);
                        isBallMode  = (obj.type == OBJ_BALL_PORTAL);
                        playerAngle = 0.0f;
                        Uint8 pr, pg, pb;
                        colorPortal(obj.type, pr, pg, pb);
                        explosionParticulas(obj.x + GRID_SIZE * 0.5f, obj.y - GRID_SIZE * 0.5f, 30, 7.0f, 26.0f, 10.0f, pr, pg, pb);
                    }
                }
                else if (obj.type == OBJ_MIRROR_ON_PORTAL || obj.type == OBJ_MIRROR_OFF_PORTAL) {
                    float portalH = GRID_SIZE * 3.0f + 2.0f * PORTAL_MARGEN_Y;
                    float portalY = fy(obj.y - GRID_SIZE * 2.0f - PORTAL_MARGEN_Y, portalH);
                    if (!obj.triggered && hayColision(worldPlayerX, playerY, GRID_SIZE, GRID_SIZE,
                                                      obj.x - PORTAL_MARGEN_X, portalY, GRID_SIZE + 2.0f * PORTAL_MARGEN_X, portalH)) {
                        obj.triggered = true;
                        espejoPantalla = (obj.type == OBJ_MIRROR_ON_PORTAL);   // solo cambia la vista, no la fisica
                        Uint8 pr, pg, pb;
                        colorPortal(obj.type, pr, pg, pb);
                        explosionParticulas(obj.x + GRID_SIZE * 0.5f, obj.y - GRID_SIZE * 0.5f, 30, 7.0f, 26.0f, 10.0f, pr, pg, pb);
                    }
                }
                else if (obj.type == OBJ_GRAV_NORMAL_PORTAL || obj.type == OBJ_GRAV_INV_PORTAL) {
                    // Colision mas grande que el dibujo: antes se podia atravesar sin activarlo.
                    float portalH = GRID_SIZE * 3.0f + 2.0f * PORTAL_MARGEN_Y;
                    float portalY = fy(obj.y - GRID_SIZE * 2.0f - PORTAL_MARGEN_Y, portalH);
                    if (!obj.triggered && hayColision(worldPlayerX, playerY, GRID_SIZE, GRID_SIZE,
                                                      obj.x - PORTAL_MARGEN_X, portalY, GRID_SIZE + 2.0f * PORTAL_MARGEN_X, portalH)) {
                        obj.triggered = true;
                        {
                            Uint8 pr, pg, pb;
                            colorPortal(obj.type, pr, pg, pb);
                            explosionParticulas(obj.x + GRID_SIZE * 0.5f, obj.y - GRID_SIZE * 0.5f, 30, 7.0f, 26.0f, 10.0f, pr, pg, pb);
                        }
                        const bool nuevaInvertida = (obj.type == OBJ_GRAV_INV_PORTAL);
                        if (nuevaInvertida != gravedadInvertida) {
                            // Se pasa al espacio espejado: posición y velocidad cambian de signo
                            // y el jugador sigue moviéndose igual en pantalla.
                            gravedadInvertida = nuevaInvertida;
                            playerY = ESPEJO_Y - GRID_SIZE - playerY;
                            prevPlayerY = ESPEJO_Y - GRID_SIZE - prevPlayerY;
                            playerVelY = -playerVelY;
                            isGrounded = false;
                            jumpBufferFrames = 0;
                        }
                    }
                }
            }

            // Particulas de portales, orbes y pads visibles en pantalla.
            for (int idx : especiales) {
                const LevelObject& o = nivel[idx];
                const float sx = o.x - cameraX;
                if (sx < -80.0f || sx > SCREEN_WIDTH + 80.0f) continue;
                emitirParticulasObjeto(o);
            }
            actualizarParticulas();

            // El buffer de salto caduca: antes nunca bajaba y un toque en el aire
            // (p. ej. para una orbe) hacia saltar al cubo "de la nada" al aterrizar.
            if (jumpBufferFrames > 0) --jumpBufferFrames;

            if (murio) {
                holdingJump = false;
                jumpBufferFrames = 0;
                activarExplosionJugador();
            } else {
                if (isShipMode) {
                    // La nave apunta hacia donde se mueve (arctan de la velocidad vertical / horizontal),
                    // con un suavizado como en 2.2.
                    float objetivo = std::atan2(playerVelY, MOVE_SPEED) * 57.2957795f * 0.8f;
                    if (objetivo > 35.0f) objetivo = 35.0f;
                    if (objetivo < -35.0f) objetivo = -35.0f;
                    playerAngle += (objetivo - playerAngle) * 0.18f;
                } else if (isBallMode) {
                    playerAngle += isGrounded ? 10.5f : 6.5f; // gira mas rapido rodando en superficie que en el aire
                    if (playerAngle >= 360.0f) playerAngle -= 360.0f;
                } else if (isRobotMode) {
                    playerAngle = 0.0f;
                } else {
                    if (!isGrounded) {
                        playerAngle += ROTATION_SPEED;
                    } else {
                        playerAngle = std::round(playerAngle / 90.0f) * 90.0f;
                    }
                }
            }
        }

        // Renderizar a pantalla completa. El zoom anterior reducía también
        // el área visible y dejaba márgenes; la cámara del nivel ya desplaza
        // el escenario con cameraX, así que no escalamos el viewport.
        // Cámara vertical: sigue al jugador cuando sube y vuelve suave al suelo.
        {
            // En modo nave la vista queda fija: se ven suelo y techo a la vez.
            // El techo solo existe en nave y bola; con el cubo en gravedad invertida no hay techo.
            const bool techoVisible = isShipMode || isBallMode;
            const float pantallaY = gravedadInvertida ? (ESPEJO_Y - GRID_SIZE - playerY) : playerY;
            float objetivoY = techoVisible ? 0.0f : std::max(0.0f, 300.0f - pantallaY);
            techoProgreso += ((techoVisible ? 1.0f : 0.0f) - techoProgreso) * 0.10f;
            if (!techoVisible && techoProgreso < 0.01f) techoProgreso = 0.0f;
            cameraY += (objetivoY - cameraY) * 0.12f;
            if (cameraY < 0.5f && objetivoY == 0.0f) cameraY = 0.0f;
        }
        // Portal espejo: la escena se dibuja a una textura y se voltea con una animacion de giro.
        {
            const float objetivoEsp = espejoPantalla ? 1.0f : 0.0f;
            if (espejoAnim < objetivoEsp) espejoAnim = std::min(objetivoEsp, espejoAnim + 0.07f);
            else if (espejoAnim > objetivoEsp) espejoAnim = std::max(objetivoEsp, espejoAnim - 0.07f);
        }
        const bool usarEscena = (espejoAnim > 0.001f) && texEscena;
        if (usarEscena) SDL_SetRenderTarget(renderer, texEscena);

        float progresoFondo = LEVEL_END_X > 0.0f ? (cameraX + playerX) / LEVEL_END_X : 0.0f;
        dibujarFondoYSuelo(renderer, cameraX, isShipMode, progresoFondo, cameraY, techoProgreso);

        for (const auto& obj : nivel) {
            float screenX = obj.x - cameraX;
            const float objY = obj.y + cameraY;
            if (screenX < -GRID_SIZE * 2 || screenX > SCREEN_WIDTH + GRID_SIZE * 2) continue;

            switch (obj.type) {
                case OBJ_BLOCK: {
                    const bool esPlataformaFlotante = esPlataformaFina(obj);
                    if (esPlataformaFlotante) {
                        // Plataforma flotante luminosa: se dibuja con SDL2,
                        // sin sustituir el suelo ni los bloques bajos.
                        SDL_Rect sombra = { (int)screenX + 2, (int)objY + 23, (int)GRID_SIZE - 4, 5 };
                        SDL_Rect brilloExterior = { (int)screenX, (int)objY + 17, (int)GRID_SIZE, 27 };
                        SDL_Rect borde = { (int)screenX + 3, (int)objY + 20, (int)GRID_SIZE - 6, 21 };
                        SDL_Rect centro = { (int)screenX + 6, (int)objY + 23, (int)GRID_SIZE - 12, 15 };
                        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                        SDL_SetRenderDrawColor(renderer, 35, 0, 65, 105);
                        SDL_RenderFillRect(renderer, &sombra);
                        SDL_SetRenderDrawColor(renderer, 190, 90, 255, 75);
                        SDL_RenderFillRect(renderer, &brilloExterior);
                        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                        SDL_RenderDrawRect(renderer, &borde);
                        SDL_SetRenderDrawColor(renderer, 28, 8, 48, 255);
                        SDL_RenderFillRect(renderer, &centro);
                        SDL_SetRenderDrawColor(renderer, 205, 145, 255, 255);
                        SDL_RenderDrawRect(renderer, &centro);
                        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
                    } else if (obj.soporte && texSoporte) {
                        // Bloque con otro encima: se dibuja como bloque de soporte.
                        // images.png trae líneas gruesas: se recorta su borde y se repite 2x2
                        // para que la rejilla quede fina, y se tiñe de morado como el original.
                        const SDL_Rect src = { 4, 4, 116, 116 };
                        const int mitad = (int)GRID_SIZE / 2;
                        SDL_SetTextureColorMod(texSoporte, 190, 90, 255);
                        for (int iy = 0; iy < 2; ++iy) {
                            for (int ix = 0; ix < 2; ++ix) {
                                SDL_Rect r = { (int)screenX + ix * mitad, (int)objY + iy * mitad, mitad, mitad };
                                SDL_RenderCopy(renderer, texSoporte, &src, &r);
                            }
                        }
                        SDL_SetTextureColorMod(texSoporte, 255, 255, 255);
                    } else if (texBloque) {
                        SDL_Rect r = { (int)screenX, (int)objY, (int)GRID_SIZE, (int)GRID_SIZE };
                        SDL_RenderCopy(renderer, texBloque, nullptr, &r);
                    } else {
                        dibujarBloqueGD(renderer, (int)screenX, (int)objY, (int)GRID_SIZE);
                    }
                    break;
                }
                case OBJ_SPIKE: {
                    const RectF d = rectPincho(obj, screenX, objY);
                    if (texPincho) {
                        SDL_Rect r = {
                            (int)std::lround(d.x), (int)std::lround(d.y),
                            (int)std::lround(d.w), (int)std::lround(d.h)
                        };
                        // Se gira sobre su centro según la orientación del nivel.
                        SDL_RenderCopyEx(renderer, texPincho, nullptr, &r,
                                         (double)obj.rotacion, nullptr, SDL_FLIP_NONE);
                    } else {
                        dibujarPinchoGD(renderer, d.x, d.y, d.w, obj.rotacion == 180);
                    }
                    break;
                }
                case OBJ_THORN: {
                    // Las espinas del techo aparecen con el techo (modo nave).
                    const float alfa = obj.invertido ? techoProgreso : 1.0f;
                    if (alfa <= 0.02f) break;
                    const RectF d = rectEspinas(obj, screenX, objY);
                    if (texEspinas) {
                        SDL_Rect r = {
                            (int)std::lround(d.x), (int)std::lround(d.y),
                            (int)std::lround(d.w), (int)std::lround(d.h)
                        };
                        SDL_SetTextureAlphaMod(texEspinas, (Uint8)(255.0f * alfa));
                        SDL_RenderCopyEx(renderer, texEspinas, nullptr, &r, 0.0, nullptr,
                                         obj.invertido ? SDL_FLIP_VERTICAL : SDL_FLIP_NONE);
                        SDL_SetTextureAlphaMod(texEspinas, 255);
                    } else {
                        dibujarEspinasGD(renderer, d, obj.invertido);
                    }
                    break;
                }
                case OBJ_PAD:
                    if (texPad) {
                        // YellowJumpPad.png is a thin 99x16 sprite: keep its
                        // original wide shape and place it directly on the floor.
                        const int padH = 10;
                        SDL_Rect r = {
                            (int)screenX,
                            (int)(objY + GRID_SIZE - padH),
                            (int)GRID_SIZE,
                            padH
                        };
                        SDL_RenderCopy(renderer, texPad, nullptr, &r);
                    } else {
                        dibujarPadGD(renderer, (int)screenX,
                                     (int)objY, (int)GRID_SIZE);
                    }
                    break;
                case OBJ_COIN: {
                    if (obj.triggered) break;                           // ya recogida
                    // Moneda con un latido suave; el sprite es mas alto que ancho.
                    const float pulso = 1.0f + 0.05f * std::sin(SDL_GetTicks() * 0.006f + obj.x * 0.01f);
                    const int h = (int)(58.0f * pulso), w = (int)(h * 111.0f / 128.0f);
                    SDL_Rect r = { (int)screenX + (int)(GRID_SIZE * 0.5f) - w / 2,
                                   (int)objY + (int)(GRID_SIZE * 0.5f) - h / 2, w, h };
                    if (texMoneda) {
                        SDL_RenderCopy(renderer, texMoneda, nullptr, &r);
                    } else {
                        SDL_SetRenderDrawColor(renderer, 255, 205, 40, 255);
                        SDL_RenderFillRect(renderer, &r);
                    }
                    break;
                }
                case OBJ_GRAV_PAD: {
                    // Pad fino centrado en su posicion del nivel; volteado si cuelga del techo.
                    const int padH = 12;
                    SDL_Rect r = { (int)screenX, (int)(objY + GRID_SIZE * 0.5f) - padH / 2, (int)GRID_SIZE, padH };
                    if (texPadAzul) {
                        SDL_RenderCopyEx(renderer, texPadAzul, nullptr, &r, 0.0, nullptr,
                                         obj.invertido ? SDL_FLIP_VERTICAL : SDL_FLIP_NONE);
                    } else {
                        SDL_SetRenderDrawColor(renderer, 60, 150, 255, 255);
                        SDL_RenderFillRect(renderer, &r);
                    }
                    break;
                }
                case OBJ_ORB:
                    if (texOrbe) {
                        SDL_Rect r = { (int)screenX, (int)objY, (int)GRID_SIZE, (int)GRID_SIZE };
                        SDL_RenderCopy(renderer, texOrbe, nullptr, &r);
                    } else {
                        dibujarOrbeGD(renderer, (int)screenX, (int)objY, (int)GRID_SIZE);
                    }
                    break;
                case OBJ_SHIP_PORTAL:
                case OBJ_CUBE_PORTAL:
                case OBJ_ROBOT_PORTAL:
                case OBJ_GRAV_NORMAL_PORTAL:
                case OBJ_GRAV_INV_PORTAL:
                case OBJ_BALL_PORTAL:
                case OBJ_MIRROR_ON_PORTAL:
                case OBJ_MIRROR_OFF_PORTAL:
                    dibujarPortalUnido(renderer, screenX, objY, obj.type);
                    break;
            }
        }

        dibujarParticulas(renderer, cameraX, cameraY);

        // Con la gravedad invertida la física va espejada: se vuelve a la Y real para dibujar.
        if (delayMuerte == 0) {
            const float playerYDib = gravedadInvertida ? (ESPEJO_Y - GRID_SIZE - playerY) : playerY;
            const double anguloDib = gravedadInvertida ? -(double)playerAngle : (double)playerAngle;
            const SDL_RendererFlip flipDib = gravedadInvertida ? SDL_FLIP_VERTICAL : SDL_FLIP_NONE;
            if (isShipMode && texNave1) {
                // La nave y el cubo forman una sola pieza: el cubo va fijo en la cabina, gira con la
                // inclinacion de la nave y NO se voltea ni cambia de sitio cuando la nave va al reves.
                const float navCx = playerX + 30.0f;
                const float navCy = playerYDib + cameraY + (gravedadInvertida ? 24.0f : 36.0f);
                const float cubDy = gravedadInvertida ? 18.0f : -18.0f;      // cabina arriba (o abajo si va al reves)
                const double rad = anguloDib * 3.14159265358979 / 180.0;
                const float cubCx = navCx - cubDy * (float)std::sin(rad);
                const float cubCy = navCy + cubDy * (float)std::cos(rad);
                SDL_Rect miniCubeRect = { (int)std::lround(cubCx - 16.0f), (int)std::lround(cubCy - 16.0f), 32, 32 };
                if (texCubo1) {
                    dibujarCuboCapas(renderer, &miniCubeRect, anguloDib);
                }
                SDL_Rect shipRect = { (int)playerX - 8, (int)(playerYDib + cameraY) + (gravedadInvertida ? 0 : 12), 76, 48 };
                SDL_RenderCopyEx(renderer, texNave1, nullptr, &shipRect, anguloDib, nullptr, flipDib);
                if (texNave2) SDL_RenderCopyEx(renderer, texNave2, nullptr, &shipRect, anguloDib, nullptr, flipDib);
            } else {
                SDL_Rect playerRect = { (int)playerX, (int)(playerYDib + cameraY), (int)GRID_SIZE, (int)GRID_SIZE };
                SDL_Texture* pTex1 = isRobotMode ? texRobot1 : texCubo1;
                SDL_Texture* pTex2 = isRobotMode ? texRobot2 : texCubo2;
                if (isBallMode && texBola1) {
                    const int bolaLado = (int)std::lround(GRID_SIZE * BOLA_ESCALA);
                    const int bolaOff = (bolaLado - (int)GRID_SIZE) / 2;
                    SDL_Rect bolaRect = { playerRect.x - bolaOff, playerRect.y - bolaOff, bolaLado, bolaLado };
                    SDL_RenderCopyEx(renderer, texBola1, nullptr, &bolaRect, anguloDib, nullptr, SDL_FLIP_NONE);
                    if (texBola2) SDL_RenderCopyEx(renderer, texBola2, nullptr, &bolaRect, anguloDib, nullptr, SDL_FLIP_NONE);
                } else if (!isRobotMode && pTex1) {
                    dibujarCuboCapas(renderer, &playerRect, anguloDib);
                } else if (pTex1) {
                    SDL_RenderCopyEx(renderer, pTex1, nullptr, &playerRect, anguloDib, nullptr, flipDib);
                    if (pTex2) SDL_RenderCopyEx(renderer, pTex2, nullptr, &playerRect, anguloDib, nullptr, flipDib);
                } else {
                    SDL_SetRenderDrawColor(renderer, 0, 255, 80, 255);
                    SDL_RenderFillRect(renderer, &playerRect);
                    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                    SDL_RenderDrawRect(renderer, &playerRect);
                }
            }
        }

        if (usarEscena) {
            SDL_SetRenderTarget(renderer, nullptr);
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            SDL_RenderClear(renderer);
            // Giro: la escena se estrecha hasta desaparecer y se vuelve a abrir ya volteada.
            const float escala = std::fabs(1.0f - 2.0f * espejoAnim);
            const int ancho = std::max(2, (int)(SCREEN_WIDTH * escala));
            SDL_Rect dst = { (SCREEN_WIDTH - ancho) / 2, 0, ancho, SCREEN_HEIGHT };
            SDL_RenderCopyEx(renderer, texEscena, nullptr, &dst, 0.0, nullptr,
                             espejoAnim > 0.5f ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
        }

        float progreso = (cameraX + playerX) / LEVEL_END_X;
        dibujarHUDyPausa(renderer, progreso);
        SDL_RenderPresent(renderer);

        Uint32 frameTime = SDL_GetTicks() - frameStart;
        if (frameTime < 17) SDL_Delay(17 - frameTime);
    }

    SDL_Texture* texturas[] = {
        texCubo1, texCubo2, texCubo3, texNave1, texNave2, texRobot1, texRobot2,
        texBola1, texBola2, texEscena, texRobTop, texBtnCruz, texBtnJugar, texBtnCreador,
        texBtnAbajo[0], texBtnAbajo[1], texBtnAbajo[2], texBtnAbajo[3], texBtnAbajo[4],
        texBloque, texPincho, texEspinas, texSoporte, texPad, texPadAzul, texMoneda, texOrbe, texCarasDificultad,
        texPortalCubo, texPortalNave, texLogo
    };
    for (SDL_Texture* t : texturas) {
        if (t) SDL_DestroyTexture(t);
    }

    Mix_HaltMusic();
    if (musicaNivel) Mix_FreeMusic(musicaNivel);
    if (musicaMenu) Mix_FreeMusic(musicaMenu);
    if (sfxMoneda) Mix_FreeChunk(sfxMoneda);
    if (sfxExplosion) Mix_FreeChunk(sfxExplosion);
    liberarCacheSkins();
    Mix_CloseAudio();
    Mix_Quit();
    IMG_Quit();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();

#ifdef __WIIU__
    romfsExit();
#endif
    return 0;
}
