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
#include <utility>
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
#else
#define ASSET_PATH  "/storage/emulated/0/romfs/iconos/"
#define PORTAL_PATH "/storage/emulated/0/romfs/portales/"
#define OBJECT_PATH "/storage/emulated/0/romfs/objetos/"
#define SONG_PATH   "/storage/emulated/0/romfs/songs/"
#define LEVEL_PATH  "/storage/emulated/0/romfs/niveles/"
#define FACE_PATH   "/storage/emulated/0/romfs/caras/"
#define BACKGROUND_PATH "/storage/emulated/0/romfs/fondos/"
#endif

const int SCREEN_WIDTH = 1280;
const int SCREEN_HEIGHT = 720;
const float GROUND_Y = 550.0f;
const float CEILING_Y = 50.0f; // techo del modo nave (misma altura que el límite de la nave)
const float GRID_SIZE = 60.0f;
float LEVEL_END_X = 345.0f * GRID_SIZE;
// Espacio de salida después del último objeto para evitar finales prematuros.
const float LEVEL_END_MARGIN = 50.0f * GRID_SIZE;

const float MOVE_SPEED = 10.4f;
const float GRAVITY = 1.65f;
const float JUMP_FORCE = -21.2f;
const float PAD_FORCE = -29.0f; // Impulso fuerte de pad amarillo, distinto al salto normal.
const float ROTATION_SPEED = 7.2f;

enum GameState {
    STATE_MENU = 0,
    STATE_PLAYING = 1
};

enum ObjectType {
    OBJ_BLOCK = 1,
    OBJ_SPIKE = 2,
    OBJ_PAD = 3,
    OBJ_ORB = 4,
    OBJ_SHIP_PORTAL = 5,
    OBJ_CUBE_PORTAL = 6,
    OBJ_ROBOT_PORTAL = 7
};

struct LevelObject {
    float x, y;
    ObjectType type;
    bool triggered = false;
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
bool isRobotMode = false;
int robotJumpFrames = 0;
const int MAX_ROBOT_FRAMES = 14;
float cameraX = 0.0f;
float techoProgreso = 0.0f; // 0 = techo oculto, 1 = techo en su sitio (modo nave)
float cameraY = 0.0f; // desplazamiento vertical de la cámara (>= 0 sube la vista)

bool isPaused = false;
bool levelCompleted = false;

SDL_Rect btnMenuPrev     = { 140, 310, 90, 100 };
SDL_Rect btnMenuPlay     = { SCREEN_WIDTH / 2 - 220, 270, 440, 180 };
SDL_Rect btnMenuNext     = { SCREEN_WIDTH - 230, 310, 90, 100 };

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
SDL_Texture* texRobot1 = nullptr;
SDL_Texture* texRobot2 = nullptr;

SDL_Texture* texFondo = nullptr;
SDL_Texture* texSuelo = nullptr;
SDL_Texture* texBloque = nullptr;
SDL_Texture* texPincho = nullptr;
SDL_Texture* texPad = nullptr;
SDL_Texture* texOrbe = nullptr;
SDL_Texture* texCarasDificultad = nullptr; // Spritesheet de caras y etiquetas de dificultad.

SDL_Texture* texPortalCuboBack  = nullptr;
SDL_Texture* texPortalCuboFront = nullptr;
SDL_Texture* texPortalNaveBack  = nullptr;
SDL_Texture* texPortalNaveFront = nullptr;

Mix_Music* musicaNivel = nullptr;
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

bool puntoEnRect(int px, int py, const SDL_Rect& r) {
    return (px >= r.x && px <= r.x + r.w && py >= r.y && py <= r.y + r.h);
}

bool hayColision(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh) {
    return (ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by);
}

// Los bloques elevados aislados o alineados horizontalmente son plataformas
// delgadas. Si forman una estructura con bloques encima/debajo, son bloques enteros.
bool esPlataformaFina(const LevelObject& obj) {
    if (obj.type != OBJ_BLOCK || obj.y >= GROUND_Y - GRID_SIZE * 1.10f) return false;
    for (const auto& otro : nivel) {
        if (&otro == &obj || otro.type != OBJ_BLOCK) continue;
        const bool mismaColumna = std::fabs(otro.x - obj.x) < 2.0f;
        const bool vecinoVertical = mismaColumna &&
            (std::fabs(otro.y - (obj.y - GRID_SIZE)) < 2.0f ||
             std::fabs(otro.y - (obj.y + GRID_SIZE)) < 2.0f);
        if (vecinoVertical) return false;
    }
    return true;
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
    SDL_Texture* capa1[] = { texCubo1, texNave1, texRobot1 };
    SDL_Texture* capa2[] = { texCubo2, texNave2, texRobot2 };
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
    robotJumpFrames = 0;
    cameraX = 0.0f;
    cameraY = 0.0f;
    techoProgreso = 0.0f;
    isPaused = false;
    levelCompleted = false;

    for (auto& obj : nivel) obj.triggered = false;

    if (musicaNivel) {
        if (Mix_PlayingMusic()) {
            Mix_RewindMusic();
            Mix_ResumeMusic();
        } else {
            Mix_PlayMusic(musicaNivel, -1);
        }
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

void mapearObjetoGD(int gdId, float gdX, float gdY) {
    float worldX = (gdX / 30.0f) * GRID_SIZE;
    float worldY = GROUND_Y - ((gdY / 30.0f) * GRID_SIZE) - (GRID_SIZE * 0.5f);

    ObjectType tipo = OBJ_BLOCK;
    bool valido = true;

    switch (gdId) {
        case 1: case 2: case 3: case 4: case 5: case 6: case 7:
        case 40: case 62: case 63: case 64: case 65: case 66: case 67: case 68:
        case 69: case 70: case 71: case 72: case 73: case 74: case 75: case 76:
        case 77: case 78: case 81: case 82: case 83: case 91: case 92: case 93:
            tipo = OBJ_BLOCK; break;
        case 8: case 9: case 39: case 103: case 144: case 145: case 205: case 216:
            tipo = OBJ_SPIKE; break;
        case 35: case 140: case 1332:
            tipo = OBJ_PAD; break;
        case 36: case 84: case 141: case 1022: case 1333:
            tipo = OBJ_ORB; break;
        case 12: tipo = OBJ_CUBE_PORTAL; break;
        case 13: tipo = OBJ_SHIP_PORTAL; break;
        case 747: tipo = OBJ_ROBOT_PORTAL; break;
        default: valido = false; break;
    }

    if (valido) {
        // Las pads tienen su base alineada con el suelo; el resto de objetos
        // conserva la conversión vertical original.
        if (tipo == OBJ_PAD) worldY -= GRID_SIZE * 0.5f;
        nivel.push_back({ worldX, worldY, tipo, false });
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
        for (size_t i = 0; i + 1 < partes.size(); i += 2) {
            int key = std::atoi(partes[i].c_str());
            if (key == 1) id = std::atoi(partes[i + 1].c_str());
            else if (key == 2) x = (float)std::atof(partes[i + 1].c_str());
            else if (key == 3) y = (float)std::atof(partes[i + 1].c_str());
        }

        if (id > 0) mapearObjetoGD(id, x, y);
    }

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
    std::sort(listaNiveles.begin(), listaNiveles.end(), [](const LevelInfo& a, const LevelInfo& b) {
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

    if (musicaNivel) {
        Mix_HaltMusic();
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

    reiniciar_nivel();
    gameState = STATE_PLAYING;
}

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

void dibujarPinchoGD(SDL_Renderer* renderer, float x, float y, float size) {
    int ix = (int)x;
    int iy = (int)y;
    int isize = (int)size;
    int half = isize / 2;

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    for (int row = 0; row < isize; ++row) {
        int span = (row * half) / isize;
        SDL_RenderDrawLine(renderer, ix + half - span, iy + row, ix + half + span, iy + row);
    }

    SDL_SetRenderDrawColor(renderer, 10, 12, 22, 255);
    int innerTop = iy + 6;
    int innerH = isize - 8;
    for (int row = 0; row < innerH; ++row) {
        int span = (row * (half - 4)) / innerH;
        SDL_RenderDrawLine(renderer, ix + half - span, innerTop + row, ix + half + span, innerTop + row);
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

void dibujarPortalUnido(SDL_Renderer* renderer, float screenX, float objY, ObjectType type) {
    int totalW = (int)(GRID_SIZE * 1.15f);
    int totalH = (int)(GRID_SIZE * 3.0f);
    int halfW  = totalW / 2;
    int drawX  = (int)(screenX);
    int drawY  = (int)(objY - GRID_SIZE * 2.0f);

    SDL_Texture* texBack  = (type == OBJ_SHIP_PORTAL) ? texPortalNaveBack  : texPortalCuboBack;
    SDL_Texture* texFront = (type == OBJ_SHIP_PORTAL) ? texPortalNaveFront : texPortalCuboFront;

    if (texBack && texFront && type != OBJ_ROBOT_PORTAL) {
        SDL_Rect leftHalf  = { drawX, drawY, halfW, totalH };
        SDL_Rect rightHalf = { drawX + halfW, drawY, totalW - halfW, totalH };
        SDL_RenderCopy(renderer, texBack,  nullptr, &leftHalf);
        SDL_RenderCopy(renderer, texFront, nullptr, &rightHalf);
    } else {
        if (type == OBJ_SHIP_PORTAL) SDL_SetRenderDrawColor(renderer, 235, 60, 190, 255);
        else if (type == OBJ_ROBOT_PORTAL) SDL_SetRenderDrawColor(renderer, 230, 60, 60, 255);
        else SDL_SetRenderDrawColor(renderer, 50, 230, 90, 255);

        SDL_Rect fullPortal = { drawX, drawY, totalW, totalH };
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

void dibujarMenuNiveles(SDL_Renderer* renderer, float menuScroll) {
    dibujarFondoYSuelo(renderer, menuScroll, false);

    // Caja central del nivel seleccionado
    bool esGMD = !listaNiveles[nivelSeleccionado].esIntegrado;
    SDL_SetRenderDrawColor(renderer, esGMD ? 35 : 25, esGMD ? 140 : 95, esGMD ? 220 : 185, 255);
    SDL_RenderFillRect(renderer, &btnMenuPlay);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderDrawRect(renderer, &btnMenuPlay);
    SDL_Rect innerFrame = { btnMenuPlay.x + 6, btnMenuPlay.y + 6, btnMenuPlay.w - 12, btnMenuPlay.h - 12 };
    SDL_RenderDrawRect(renderer, &innerFrame);

    // Cara de dificultad original, recortada del spritesheet que aporto el usuario.
    SDL_Rect caraDestino = { btnMenuPlay.x + 28, btnMenuPlay.y + 38, 104, 104 };
    if (texCarasDificultad) {
        SDL_Rect caraOrigen = obtenerCaraDificultad(listaNiveles[nivelSeleccionado].nombre);
        SDL_RenderCopy(renderer, texCarasDificultad, &caraOrigen, &caraDestino);
        SDL_Rect etiquetaOrigen = obtenerEtiquetaDificultad(listaNiveles[nivelSeleccionado].nombre);
        SDL_Rect etiquetaDestino = { btnMenuPlay.x + 158, btnMenuPlay.y + 72, 150, 46 };
        SDL_RenderCopy(renderer, texCarasDificultad, &etiquetaOrigen, &etiquetaDestino);
    } else {
        SDL_SetRenderDrawColor(renderer, 0, 255, 80, 255);
        SDL_RenderFillRect(renderer, &caraDestino);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_RenderDrawRect(renderer, &caraDestino);
    }

    // Triangulo grande de PLAY en el centro-derecha de la tarjeta
    int px = btnMenuPlay.x + 230;
    int py = btnMenuPlay.y + 50;
    SDL_SetRenderDrawColor(renderer, 80, 255, 100, 255);
    for (int row = 0; row < 80; ++row) {
        int len = (row < 40) ? (row * 2) : ((80 - row) * 2);
        SDL_RenderDrawLine(renderer, px, py + row, px + len, py + row);
    }

    // Boton flecha izquierda (<)
    SDL_SetRenderDrawColor(renderer, 20, 40, 90, 255);
    SDL_RenderFillRect(renderer, &btnMenuPrev);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderDrawRect(renderer, &btnMenuPrev);
    for (int row = 0; row < 50; ++row) {
        int len = (row < 25) ? row : (50 - row);
        SDL_RenderDrawLine(renderer, btnMenuPrev.x + 58 - len, btnMenuPrev.y + 25 + row, btnMenuPrev.x + 58, btnMenuPrev.y + 25 + row);
    }

    // Boton flecha derecha (>)
    SDL_SetRenderDrawColor(renderer, 20, 40, 90, 255);
    SDL_RenderFillRect(renderer, &btnMenuNext);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderDrawRect(renderer, &btnMenuNext);
    for (int row = 0; row < 50; ++row) {
        int len = (row < 25) ? row : (50 - row);
        SDL_RenderDrawLine(renderer, btnMenuNext.x + 32, btnMenuNext.y + 25 + row, btnMenuNext.x + 32 + len, btnMenuNext.y + 25 + row);
    }

    // Indicadores (puntitos) de cuantos niveles hay
    int total = (int)listaNiveles.size();
    int dotSpacing = 24;
    int startX = SCREEN_WIDTH / 2 - (total * dotSpacing) / 2;
    for (int i = 0; i < total; ++i) {
        SDL_Rect dot = { startX + i * dotSpacing, btnMenuPlay.y + btnMenuPlay.h + 24, 14, 14 };
        if (i == nivelSeleccionado) SDL_SetRenderDrawColor(renderer, 80, 255, 100, 255);
        else SDL_SetRenderDrawColor(renderer, 255, 255, 255, 120);
        SDL_RenderFillRect(renderer, &dot);
    }

    // Selector de icono (skin)
    SDL_SetRenderDrawColor(renderer, 20, 40, 90, 255);
    SDL_RenderFillRect(renderer, &btnSkinPrev);
    SDL_RenderFillRect(renderer, &btnSkinNext);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderDrawRect(renderer, &btnSkinPrev);
    SDL_RenderDrawRect(renderer, &btnSkinNext);
    for (int row = 0; row < 30; ++row) {
        int len = (row < 15) ? row : (30 - row);
        SDL_RenderDrawLine(renderer, btnSkinPrev.x + 42 - len, btnSkinPrev.y + 10 + row, btnSkinPrev.x + 42, btnSkinPrev.y + 10 + row);
        SDL_RenderDrawLine(renderer, btnSkinNext.x + 28, btnSkinNext.y + 10 + row, btnSkinNext.x + 28 + len, btnSkinNext.y + 10 + row);
    }
    SDL_Rect skinPreview = { SCREEN_WIDTH / 2 - 25, 492, 50, 50 };
    if (texCubo1) {
        dibujarCuboCapas(renderer, &skinPreview, 0.0);
    } else {
        SDL_SetRenderDrawColor(renderer, 0, 255, 80, 255);
        SDL_RenderFillRect(renderer, &skinPreview);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_RenderDrawRect(renderer, &skinPreview);
    }

    // Selectores de color (primario y secundario)
    SDL_Rect* botonesColor[2] = { &btnColor1, &btnColor2 };
    int idxColor[2] = { colorPrimario, colorSecundario };
    for (int i = 0; i < 2; ++i) {
        const ColorGD& c = PALETA[idxColor[i]];
        SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, 255);
        SDL_RenderFillRect(renderer, botonesColor[i]);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_RenderDrawRect(renderer, botonesColor[i]);
    }

    // Titulo de ventana con el nombre del nivel seleccionado
    std::string titulo = "Geometry Dash - [" + std::to_string(nivelSeleccionado + 1) + "/" +
                         std::to_string(total) + "] " + listaNiveles[nivelSeleccionado].nombre;
    if (!listaSkins.empty()) titulo += " | Icono: " + listaSkins[skinSeleccionada].nombre;
    if (window) SDL_SetWindowTitle(window, titulo.c_str());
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
    int mixFlags = Mix_Init(MIX_INIT_MP3);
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
    texNave1  = cargarTextura(renderer, ASSET_PATH "ship_01_001.png");
    texNave2  = cargarTextura(renderer, ASSET_PATH "ship_01_2_001.png");
    texRobot1 = cargarTextura(renderer, ASSET_PATH "robot_01_001.png");
    texRobot2 = cargarTextura(renderer, ASSET_PATH "robot_01_2_001.png");

    aplicarColores();

    texFondo = cargarTextura(renderer, BACKGROUND_PATH "game_bg_01_001.png");
    // Textura del suelo (opcional): si no existe, se dibuja por código.
    texSuelo = cargarTextura(renderer, BACKGROUND_PATH "groundSquare_01_001.png");
    if (!texFondo) SDL_Log("No se pudo cargar el fondo: %s", BACKGROUND_PATH "game_bg_01_001.png");

    texBloque = cargarTextura(renderer, OBJECT_PATH "RegularBlock01.png");
    texPincho = cargarTextura(renderer, OBJECT_PATH "RegularSpike03.png");
    texPad    = cargarTextura(renderer, OBJECT_PATH "YellowJumpPad.png");
    texOrbe   = cargarTextura(renderer, OBJECT_PATH "Yellow_Orb.png");
    texCarasDificultad = cargarTextura(renderer, FACE_PATH "PC _ Computer - Geometry Dash - Miscellaneous - Difficulty Faces.png");

    texPortalCuboBack  = cargarTextura(renderer, PORTAL_PATH "portal_03_back_001.png");
    texPortalCuboFront = cargarTextura(renderer, PORTAL_PATH "portal_03_front_001.png");
    texPortalNaveBack  = cargarTextura(renderer, PORTAL_PATH "portal_04_back_001.png");
    texPortalNaveFront = cargarTextura(renderer, PORTAL_PATH "portal_04_front_001.png");

    escanearNiveles();
    gameState = STATE_MENU;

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

            // --- CONTROLES EN EL MENU DE NIVELES ---
            if (gameState == STATE_MENU) {
                if (e.type == SDL_FINGERDOWN || e.type == SDL_MOUSEBUTTONDOWN) {
                    int tapX, tapY;
                    posicionToque(e, tapX, tapY);

                    if (puntoEnRect(tapX, tapY, btnMenuPrev)) {
                        nivelSeleccionado = (nivelSeleccionado - 1 + (int)listaNiveles.size()) % (int)listaNiveles.size();
                    } else if (puntoEnRect(tapX, tapY, btnMenuNext)) {
                        nivelSeleccionado = (nivelSeleccionado + 1) % (int)listaNiveles.size();
                    } else if (puntoEnRect(tapX, tapY, btnColor1)) {
                        cambiarColor(0, 1);
                    } else if (puntoEnRect(tapX, tapY, btnColor2)) {
                        cambiarColor(1, 1);
                    } else if (puntoEnRect(tapX, tapY, btnSkinPrev)) {
                        cambiarSkin(-1);
                    } else if (puntoEnRect(tapX, tapY, btnSkinNext)) {
                        cambiarSkin(1);
                    } else if (puntoEnRect(tapX, tapY, btnMenuPlay)) {
                        iniciarNivelSeleccionado();
                        holdingJump = false;
                    }
                } else if (e.type == SDL_KEYDOWN && e.key.repeat == 0) {
                    if (e.key.keysym.sym == SDLK_LEFT) {
                        nivelSeleccionado = (nivelSeleccionado - 1 + (int)listaNiveles.size()) % (int)listaNiveles.size();
                    } else if (e.key.keysym.sym == SDLK_RIGHT) {
                        nivelSeleccionado = (nivelSeleccionado + 1) % (int)listaNiveles.size();
                    } else if (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_SPACE) {
                        iniciarNivelSeleccionado();
                        holdingJump = false;
                    } else if (e.key.keysym.sym == SDLK_c) {
                        cambiarColor(0, 1);
                    } else if (e.key.keysym.sym == SDLK_v) {
                        cambiarColor(1, 1);
                    } else if (e.key.keysym.sym == SDLK_UP) {
                        cambiarSkin(-1);
                    } else if (e.key.keysym.sym == SDLK_DOWN) {
                        cambiarSkin(1);
                    } else if (e.key.keysym.sym == SDLK_ESCAPE) {
                        running = false;
                    }
                } else if (e.type == SDL_CONTROLLERBUTTONDOWN) {
                    if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_LEFT) {
                        nivelSeleccionado = (nivelSeleccionado - 1 + (int)listaNiveles.size()) % (int)listaNiveles.size();
                    } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) {
                        nivelSeleccionado = (nivelSeleccionado + 1) % (int)listaNiveles.size();
                    } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_X) {
                        cambiarColor(0, 1);
                    } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_Y) {
                        cambiarColor(1, 1);
                    } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP || e.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER) {
                        cambiarSkin(-1);
                    } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN || e.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) {
                        cambiarSkin(1);
                    } else if (e.cbutton.button == SDL_CONTROLLER_BUTTON_A || e.cbutton.button == SDL_CONTROLLER_BUTTON_START) {
                        iniciarNivelSeleccionado();
                        holdingJump = false;
                    }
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
                    Mix_HaltMusic();
                    gameState = STATE_MENU;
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
                        Mix_HaltMusic();
                        isPaused = false;
                        gameState = STATE_MENU;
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
                    Mix_HaltMusic();
                    gameState = STATE_MENU;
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

        if (gameState == STATE_MENU) {
            menuScroll += 4.0f;
            dibujarMenuNiveles(renderer, menuScroll);
            SDL_RenderPresent(renderer);
            Uint32 menuFrameTime = SDL_GetTicks() - frameStart;
            if (menuFrameTime < 17) SDL_Delay(17 - menuFrameTime);
            continue;
        }

        if (!isPaused && !levelCompleted) {
            cameraX += MOVE_SPEED;
            float worldPlayerX = cameraX + playerX;

            if (worldPlayerX >= LEVEL_END_X) {
                levelCompleted = true;
                holdingJump = false;
                Mix_HaltMusic();
            }

            if (isShipMode) {
                if (holdingJump) {
                    playerVelY -= 1.15f;
                    if (playerVelY < -9.5f) playerVelY = -9.5f;
                } else {
                    playerVelY += 0.75f;
                    if (playerVelY > 9.5f) playerVelY = 9.5f;
                }
                isGrounded = false;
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
                // El cubo salta solo al pulsar, no por mantener el dedo/boton.
                if (isGrounded && jumpBufferFrames > 0) {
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

            if (playerY + GRID_SIZE >= GROUND_Y) {
                playerY = GROUND_Y - GRID_SIZE;
                playerVelY = 0.0f;
                isGrounded = true;
            }

            if (isShipMode && playerY < CEILING_Y) {
                playerY = CEILING_Y;
                if (playerVelY < 0.0f) playerVelY = 0.0f;
            }

            bool murio = false;

            for (auto& obj : nivel) {
                if (obj.x < worldPlayerX - 200.0f || obj.x > worldPlayerX + 200.0f) continue;

                if (obj.type == OBJ_BLOCK) {
                    // Solo los bloques elevados se convierten en plataformas
                    // flotantes. Los bloques a nivel del suelo conservan su
                    // colision solida y su sprite cuadrado original.
                    const bool esPlataformaFlotante = esPlataformaFina(obj);
                    if (esPlataformaFlotante) {
                        const float plataformaY = obj.y + (GRID_SIZE - 24.0f) * 0.5f;
                        const float plataformaH = 24.0f;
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
                        if (hayColision(worldPlayerX + 4, playerY + 4, GRID_SIZE - 8, GRID_SIZE - 8, obj.x, obj.y, GRID_SIZE, GRID_SIZE)) {
                            if (prevPlayerY + GRID_SIZE <= obj.y + 8.0f && playerVelY >= 0.0f) {
                                playerY = obj.y - GRID_SIZE;
                                playerVelY = 0.0f;
                                isGrounded = true;
                            }
                            else if (isShipMode && prevPlayerY >= obj.y + GRID_SIZE + playerVelY - 6.0f && playerVelY <= 0.0f) {
                                playerY = obj.y + GRID_SIZE;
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
                    float sx = obj.x + GRID_SIZE * 0.32f;
                    float sy = obj.y + GRID_SIZE * 0.30f;
                    float sw = GRID_SIZE * 0.36f;
                    float sh = GRID_SIZE * 0.55f;
                    if (hayColision(worldPlayerX + 6, playerY + 6, GRID_SIZE - 12, GRID_SIZE - 12, sx, sy, sw, sh)) {
                        murio = true;
                        break;
                    }
                }
                else if (obj.type == OBJ_PAD) {
                    if (!obj.triggered && hayColision(worldPlayerX + 5.0f, playerY + GRID_SIZE * 0.70f, GRID_SIZE - 10.0f, GRID_SIZE * 0.30f, obj.x + 4.0f, obj.y + GRID_SIZE * 0.80f, GRID_SIZE - 8.0f, GRID_SIZE * 0.18f)) {
                        playerVelY = PAD_FORCE;
                        isGrounded = false;
                        obj.triggered = true;
                    }
                }
                else if (obj.type == OBJ_ORB) {
                    if (!obj.triggered && justPressedJump && hayColision(worldPlayerX - 15, playerY - 15, GRID_SIZE + 30, GRID_SIZE + 30, obj.x, obj.y, GRID_SIZE, GRID_SIZE)) {
                        playerVelY = JUMP_FORCE * 1.05f;
                        isGrounded = false;
                        obj.triggered = true;
                        justPressedJump = false;
                    }
                }
                else if (obj.type == OBJ_SHIP_PORTAL || obj.type == OBJ_CUBE_PORTAL || obj.type == OBJ_ROBOT_PORTAL) {
                    float portalY = obj.y - GRID_SIZE * 2.0f;
                    float portalH = GRID_SIZE * 3.0f;
                    if (!obj.triggered && hayColision(worldPlayerX, playerY, GRID_SIZE, GRID_SIZE, obj.x, portalY, GRID_SIZE, portalH)) {
                        obj.triggered = true;
                        isShipMode  = (obj.type == OBJ_SHIP_PORTAL);
                        isRobotMode = (obj.type == OBJ_ROBOT_PORTAL);
                        playerAngle = 0.0f;
                    }
                }
            }

            if (murio) {
                reiniciar_nivel();
                holdingJump = false;
                jumpBufferFrames = 0;
            } else {
                if (isShipMode) {
                    playerAngle = playerVelY * 2.5f;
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
            float objetivoY = isShipMode ? 0.0f : std::max(0.0f, 300.0f - playerY);
            techoProgreso += ((isShipMode ? 1.0f : 0.0f) - techoProgreso) * 0.10f;
            if (!isShipMode && techoProgreso < 0.01f) techoProgreso = 0.0f;
            cameraY += (objetivoY - cameraY) * 0.12f;
            if (cameraY < 0.5f && objetivoY == 0.0f) cameraY = 0.0f;
        }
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
                    } else if (texBloque) {
                        SDL_Rect r = { (int)screenX, (int)objY, (int)GRID_SIZE, (int)GRID_SIZE };
                        SDL_RenderCopy(renderer, texBloque, nullptr, &r);
                    } else {
                        dibujarBloqueGD(renderer, (int)screenX, (int)objY, (int)GRID_SIZE);
                    }
                    break;
                }
                case OBJ_SPIKE:
                    if (texPincho) {
                        SDL_Rect r = { (int)screenX, (int)objY, (int)GRID_SIZE, (int)GRID_SIZE };
                        SDL_RenderCopy(renderer, texPincho, nullptr, &r);
                    } else {
                        dibujarPinchoGD(renderer, screenX, objY, GRID_SIZE);
                    }
                    break;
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
                    dibujarPortalUnido(renderer, screenX, objY, obj.type);
                    break;
            }
        }

        if (isShipMode && texNave1) {
            SDL_Rect miniCubeRect = { (int)playerX + 14, (int)(playerY + cameraY) + 2, 32, 32 };
            if (texCubo1) {
                dibujarCuboCapas(renderer, &miniCubeRect, playerAngle);
            }
            SDL_Rect shipRect = { (int)playerX - 8, (int)(playerY + cameraY) + 12, 76, 48 };
            SDL_RenderCopyEx(renderer, texNave1, nullptr, &shipRect, playerAngle, nullptr, SDL_FLIP_NONE);
            if (texNave2) SDL_RenderCopyEx(renderer, texNave2, nullptr, &shipRect, playerAngle, nullptr, SDL_FLIP_NONE);
        } else {
            SDL_Rect playerRect = { (int)playerX, (int)(playerY + cameraY), (int)GRID_SIZE, (int)GRID_SIZE };
            SDL_Texture* pTex1 = isRobotMode ? texRobot1 : texCubo1;
            SDL_Texture* pTex2 = isRobotMode ? texRobot2 : texCubo2;
            if (!isRobotMode && pTex1) {
                dibujarCuboCapas(renderer, &playerRect, playerAngle);
            } else if (pTex1) {
                SDL_RenderCopyEx(renderer, pTex1, nullptr, &playerRect, playerAngle, nullptr, SDL_FLIP_NONE);
                if (pTex2) SDL_RenderCopyEx(renderer, pTex2, nullptr, &playerRect, playerAngle, nullptr, SDL_FLIP_NONE);
            } else {
                SDL_SetRenderDrawColor(renderer, 0, 255, 80, 255);
                SDL_RenderFillRect(renderer, &playerRect);
                SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                SDL_RenderDrawRect(renderer, &playerRect);
            }
        }

        float progreso = (cameraX + playerX) / LEVEL_END_X;
        dibujarHUDyPausa(renderer, progreso);
        SDL_RenderPresent(renderer);

        Uint32 frameTime = SDL_GetTicks() - frameStart;
        if (frameTime < 17) SDL_Delay(17 - frameTime);
    }

    SDL_Texture* texturas[] = {
        texCubo1, texCubo2, texCubo3, texNave1, texNave2, texRobot1, texRobot2,
        texBloque, texPincho, texPad, texOrbe, texCarasDificultad,
        texPortalCuboBack, texPortalCuboFront, texPortalNaveBack, texPortalNaveFront
    };
    for (SDL_Texture* t : texturas) {
        if (t) SDL_DestroyTexture(t);
    }

    if (musicaNivel) Mix_FreeMusic(musicaNivel);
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
