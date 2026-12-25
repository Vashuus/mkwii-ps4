#include <orbis/AudioOut.h>
#include <orbis/Pad.h>
#include <orbis/SystemService.h>
#include <orbis/UserService.h>
#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/types.h>
#include <unistd.h>

#include "menu_font.h"

namespace {

constexpr char kLogPrefix[] = "[mkwii-ps4-diagnostics]";
constexpr size_t kLogCount = 8;
constexpr size_t kLogLength = 144;
constexpr uint32_t kDirectMemoryAlignment = 2u << 20;
constexpr uint32_t kAudioRate = 48000;
constexpr uint32_t kAudioGrain = 256;
constexpr uint32_t kToneDurationSamples = kAudioGrain * 36;
constexpr float kToneGain = 0.08f;

struct Display {
    int handle = -1;
    uint32_t width = 0;
    uint32_t height = 0;
    size_t bufferBytes = 0;
    off_t physicalAddress = 0;
    void *mapping = nullptr;
    uint32_t *buffers[2] = {};
    int currentBuffer = 0;
    int64_t flips = 0;
    bool allocated = false;
    bool registered = false;
    OrbisVideoOutResolutionStatus resolution = {};
    int resolutionResult = -1;
};

Display g_display;
uint32_t *g_canvas = nullptr;
char g_logs[kLogCount][kLogLength] = {};
size_t g_logHead = 0;
size_t g_logSize = 0;
int g_user = -1;
int g_pad = -1;
int g_padReadResult = -1;
int g_audio = -1;
int g_audioInitResult = -1;
int g_audioLastOutputResult = -1;
int g_audioSystemStateResult = -1;
OrbisAudioOutSystemState g_audioSystemState = {};
bool g_audioStereo = false;
int g_firmwareResult = -1;
char g_firmware[sizeof(OrbisKernelSwVersion::VersionString)] = "unavailable";
OrbisPadData g_padData = {};
bool g_padReadOk = false;
bool g_wasConnected = false;
uint32_t g_lastButtons = 0;
int g_page = 0;
int g_effect = 0;
uint64_t g_frame = 0;

void logMessage(const char *format, ...) {
    char message[kLogLength];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);

    snprintf(g_logs[g_logHead], sizeof(g_logs[g_logHead]), "%s", message);
    g_logHead = (g_logHead + 1) % kLogCount;
    g_logSize = std::min(g_logSize + 1, kLogCount);

    fprintf(stderr, "%s %s\n", kLogPrefix, message);
    fflush(stderr);
}

uint32_t pixelValue(uint32_t rgb) {
    return 0xff000000u | ((rgb & 0xffu) << 16) | (rgb & 0xff00u) | ((rgb >> 16) & 0xffu);
}

void fillRect(int x, int y, int width, int height, uint32_t rgb) {
    const int left = std::max(0, x);
    const int top = std::max(0, y);
    const int right = std::min(static_cast<int>(g_display.width), x + width);
    const int bottom = std::min(static_cast<int>(g_display.height), y + height);
    if (left >= right || top >= bottom || !g_canvas)
        return;

    const uint32_t color = pixelValue(rgb);
    for (int row = top; row < bottom; ++row) {
        uint32_t *line = g_canvas + static_cast<size_t>(row) * g_display.width + left;
        std::fill(line, line + (right - left), color);
    }
}

void drawTextRaw(const MenuFont &font, int x, int y, uint32_t rgb, const char *text) {
    const uint32_t red = (rgb >> 16) & 0xffu;
    const uint32_t green = (rgb >> 8) & 0xffu;
    const uint32_t blue = rgb & 0xffu;
    uint32_t *buffer = g_canvas;

    for (const char *character = text; *character; ++character) {
        if (*character < 32 || *character > 126)
            continue;

        const MenuGlyph &glyph = font.glyphs[*character - 32];
        for (int row = 0; row < glyph.h; ++row) {
            const int py = y + glyph.yoff + row;
            if (py < 0 || py >= static_cast<int>(g_display.height))
                continue;
            const uint8_t *source =
                font.atlas + static_cast<size_t>(glyph.y + row) * font.width + glyph.x;

            for (int column = 0; column < glyph.w; ++column) {
                const int px = x + glyph.xoff + column;
                const unsigned alpha = source[column];
                if (!alpha || px < 0 || px >= static_cast<int>(g_display.width))
                    continue;

                uint32_t &destination = buffer[static_cast<size_t>(py) * g_display.width + px];
                const unsigned dstRed = destination & 0xffu;
                const unsigned dstGreen = (destination >> 8) & 0xffu;
                const unsigned dstBlue = (destination >> 16) & 0xffu;
                destination = 0xff000000u |
                    (((blue * alpha + dstBlue * (255 - alpha)) / 255) << 16) |
                    (((green * alpha + dstGreen * (255 - alpha)) / 255) << 8) |
                    ((red * alpha + dstRed * (255 - alpha)) / 255);
            }
        }
        x += glyph.adv;
    }
}

void drawText(const MenuFont &font, int x, int y, uint32_t rgb, const char *format, ...) {
    char text[256];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    drawTextRaw(font, x, y, rgb, text);
}

bool openDisplay() {
    g_display.handle = sceVideoOutOpen(0xff, 0, 0, nullptr);
    if (g_display.handle < 0) {
        logMessage("sceVideoOutOpen failed: 0x%08x", static_cast<unsigned>(g_display.handle));
        return false;
    }
    g_display.resolutionResult = sceVideoOutGetResolutionStatus(g_display.handle, &g_display.resolution);
    if (g_display.resolutionResult < 0 || !g_display.resolution.width || !g_display.resolution.height ||
        g_display.resolution.width > 4096 || g_display.resolution.height > 2160) {
        logMessage("resolution query invalid: rc=0x%08x %ux%u",
                   static_cast<unsigned>(g_display.resolutionResult),
                   g_display.resolution.width, g_display.resolution.height);
        return false;
    }

    g_display.width = g_display.resolution.width;
    g_display.height = g_display.resolution.height;
    const uint64_t rawBufferBytes = static_cast<uint64_t>(g_display.width) * g_display.height * sizeof(uint32_t);
    g_canvas = static_cast<uint32_t *>(malloc(static_cast<size_t>(rawBufferBytes)));
    if (!g_canvas) {
        logMessage("could not allocate %llu-byte cached render canvas",
                   static_cast<unsigned long long>(rawBufferBytes));
        return false;
    }
    const uint64_t alignedBufferBytes =
        (rawBufferBytes + kDirectMemoryAlignment - 1) & ~(static_cast<uint64_t>(kDirectMemoryAlignment) - 1);
    if (alignedBufferBytes > SIZE_MAX / 2 || alignedBufferBytes > static_cast<uint64_t>(INT64_MAX) / 2) {
        logMessage("framebuffer size overflow for %ux%u", g_display.width, g_display.height);
        return false;
    }

    g_display.bufferBytes = static_cast<size_t>(alignedBufferBytes);
    const size_t allocationBytes = g_display.bufferBytes * 2;
    const size_t directMemorySize = sceKernelGetDirectMemorySize();
    if (!directMemorySize || allocationBytes > directMemorySize) {
        logMessage("not enough direct memory for double buffer: need=%zu available=%zu",
                   allocationBytes, directMemorySize);
        return false;
    }

    int result = sceKernelAllocateDirectMemory(0, static_cast<off_t>(directMemorySize),
                                               allocationBytes, kDirectMemoryAlignment,
                                               3 /* WC garlic */, &g_display.physicalAddress);
    if (result != 0) {
        logMessage("sceKernelAllocateDirectMemory failed: 0x%08x", static_cast<unsigned>(result));
        return false;
    }
    g_display.allocated = true;

    result = sceKernelMapDirectMemory(&g_display.mapping, allocationBytes, 0x33, 0,
                                      g_display.physicalAddress, kDirectMemoryAlignment);
    if (result != 0) {
        logMessage("sceKernelMapDirectMemory failed: 0x%08x", static_cast<unsigned>(result));
        const int releaseResult = sceKernelReleaseDirectMemory(g_display.physicalAddress, allocationBytes);
        if (releaseResult < 0)
            logMessage("sceKernelReleaseDirectMemory after map failure: 0x%08x",
                       static_cast<unsigned>(releaseResult));
        g_display.physicalAddress = 0;
        g_display.allocated = false;
        return false;
    }

    auto *base = static_cast<uint8_t *>(g_display.mapping);
    g_display.buffers[0] = reinterpret_cast<uint32_t *>(base);
    g_display.buffers[1] = reinterpret_cast<uint32_t *>(base + g_display.bufferBytes);

    void *addresses[2] = {g_display.buffers[0], g_display.buffers[1]};
    alignas(16) OrbisVideoOutBufferAttribute attribute = {};
    sceVideoOutSetBufferAttribute(&attribute, ORBIS_VIDEO_OUT_PIXEL_FORMAT_A8B8G8R8_SRGB,
                                  1 /* linear */, 0, g_display.width,
                                  g_display.height, g_display.width);
    result = sceVideoOutRegisterBuffers(g_display.handle, 0, addresses, 2, &attribute);
    if (result < 0) {
        logMessage("sceVideoOutRegisterBuffers failed: 0x%08x", static_cast<unsigned>(result));
        return false;
    }

    g_display.registered = true;
    logMessage("VideoOut ready: %ux%u (resolution rc=0x%08x)",
               g_display.width, g_display.height,
               static_cast<unsigned>(g_display.resolutionResult));
    return true;
}

bool waitForPendingFlip(const char *operation) {
    if (!g_display.flips)
        return true;

    for (int attempt = 0; attempt < 120; ++attempt) {
        OrbisVideoOutFlipStatus status = {};
        const int statusResult = sceVideoOutGetFlipStatus(g_display.handle, &status);
        if (statusResult < 0) {
            logMessage("sceVideoOutGetFlipStatus failed before %s: 0x%08x",
                       operation, static_cast<unsigned>(statusResult));
            return false;
        }
        if (status.flipArg >= g_display.flips)
            return true;
        usleep(500);
    }

    logMessage("timed out waiting for VideoOut flip before %s (submitted=%lld)",
               operation, static_cast<long long>(g_display.flips));
    return false;
}

void closeDisplay() {
    if (g_display.registered) {
        if (!waitForPendingFlip("buffer unregister"))
            logMessage("attempting buffer unregister after pending flip wait failed");
        const int result = sceVideoOutUnregisterBuffers(g_display.handle, 0);
        if (result < 0)
            logMessage("sceVideoOutUnregisterBuffers failed: 0x%08x", static_cast<unsigned>(result));
        g_display.registered = false;
    }
    if (g_display.handle >= 0) {
        const int result = sceVideoOutClose(g_display.handle);
        if (result < 0)
            logMessage("sceVideoOutClose failed: 0x%08x", static_cast<unsigned>(result));
        g_display.handle = -1;
    }
    if (g_display.mapping) {
        const size_t allocationBytes = g_display.bufferBytes * 2;
        const int result = sceKernelMunmap(g_display.mapping, allocationBytes);
        if (result < 0)
            logMessage("sceKernelMunmap failed: 0x%08x", static_cast<unsigned>(result));
        g_display.mapping = nullptr;
        g_display.buffers[0] = nullptr;
        g_display.buffers[1] = nullptr;
    }
    if (g_display.allocated) {
        const int result = sceKernelReleaseDirectMemory(g_display.physicalAddress, g_display.bufferBytes * 2);
        if (result < 0)
            logMessage("sceKernelReleaseDirectMemory failed: 0x%08x", static_cast<unsigned>(result));
        g_display.physicalAddress = 0;
        g_display.allocated = false;
    }
    free(g_canvas);
    g_canvas = nullptr;
}

bool submitFrame() {
    if (!waitForPendingFlip("next frame submission"))
        return false;

    const size_t frameBytes =
        static_cast<size_t>(g_display.width) * g_display.height * sizeof(uint32_t);
    memcpy(g_display.buffers[g_display.currentBuffer], g_canvas, frameBytes);
    __builtin_ia32_sfence();
    const int64_t flipArg = g_display.flips + 1;
    const int result = sceVideoOutSubmitFlip(g_display.handle, g_display.currentBuffer, 1, flipArg);
    if (result < 0) {
        logMessage("sceVideoOutSubmitFlip failed: 0x%08x", static_cast<unsigned>(result));
        return false;
    }
    g_display.flips = flipArg;
    if (g_display.flips == 1) {
        const int splashResult = sceSystemServiceHideSplashScreen();
        if (splashResult < 0)
            logMessage("sceSystemServiceHideSplashScreen failed: 0x%08x",
                       static_cast<unsigned>(splashResult));
    }
    g_display.currentBuffer ^= 1;
    ++g_frame;
    return true;
}

void drawColorBars(int top, int bottom) {
    static constexpr uint32_t colors[] = {
        0xffffff, 0xffff00, 0x00ffff, 0x00ff00,
        0xff00ff, 0xff0000, 0x0000ff, 0x000000
    };
    const int barWidth = static_cast<int>(g_display.width) / 8;
    for (int i = 0; i < 8; ++i) {
        const int left = i * barWidth;
        const int width = i == 7 ? static_cast<int>(g_display.width) - left : barWidth;
        fillRect(left, top, width, bottom - top, colors[i]);
    }

    const int grayTop = top + (bottom - top) * 3 / 4;
    const int grayHeight = std::max(1, (bottom - top) / 12);
    for (int i = 0; i < 16; ++i) {
        const int gray = i * 255 / 15;
        const int left = static_cast<int>(g_display.width) * i / 16;
        const int right = static_cast<int>(g_display.width) * (i + 1) / 16;
        fillRect(left, grayTop, right - left, grayHeight, (gray << 16) | (gray << 8) | gray);
    }
}

void drawCheckerboard(int top, int bottom) {
    const int cell = std::max(8, static_cast<int>(g_display.width) / 60);
    for (int y = top; y < bottom; ++y) {
        uint32_t *line = g_canvas + static_cast<size_t>(y) * g_display.width;
        for (uint32_t x = 0; x < g_display.width; ++x) {
            const bool white = ((static_cast<int>(x) / cell) + (y / cell)) % 2 == 0;
            line[x] = white ? 0xffffffffu : 0xff000000u;
        }
    }
}

void drawRgbGradient(int top, int bottom) {
    const int bandHeight = std::max(1, (bottom - top) / 3);
    for (int x = 0; x < static_cast<int>(g_display.width); ++x) {
        const uint32_t value = static_cast<uint32_t>(
            ((x + static_cast<int>(g_frame % g_display.width) * 2) % static_cast<int>(g_display.width)) *
            255 / std::max(1, static_cast<int>(g_display.width) - 1));
        const uint32_t red = value << 16;
        const uint32_t green = value << 8;
        const uint32_t blue = value;
        fillRect(x, top, 1, bandHeight, red);
        fillRect(x, top + bandHeight, 1, bandHeight, green);
        fillRect(x, top + bandHeight * 2, 1, bottom - top - bandHeight * 2, blue);
    }
}

void drawStick(int x, int y, int width, int height, uint8_t stickX, uint8_t stickY, const char *label) {
    fillRect(x, y, width, height, 0x182230);
    fillRect(x + width / 2, y + 5, 1, height - 10, 0x657080);
    fillRect(x + 5, y + height / 2, width - 10, 1, 0x657080);
    const int markerX = x + 5 + static_cast<int>(stickX) * (width - 11) / 255;
    const int markerY = y + height - 5 - static_cast<int>(stickY) * (height - 11) / 255;
    fillRect(markerX - 5, markerY - 5, 11, 11, 0x50c8ff);
    drawText(font_small, x, y - font_small.line - 2, 0xe0e8f0, "%s  %3u,%3u",
             label, stickX, stickY);
}

bool padConnected() {
    return g_padReadOk && g_padData.connected != 0;
}

void drawLogs(int y) {
    const size_t shown = std::min<size_t>(g_logSize, 4);
    const size_t start = (g_logHead + kLogCount - shown) % kLogCount;
    for (size_t i = 0; i < shown; ++i) {
        drawText(font_small, 32, y + static_cast<int>(i) * font_small.line,
                 0xaeb9c9, "%s", g_logs[(start + i) % kLogCount]);
    }
}

void drawFrame() {
    fillRect(0, 0, g_display.width, g_display.height, 0x0b111a);
    const int width = static_cast<int>(g_display.width);
    const int height = static_cast<int>(g_display.height);
    const int contentTop = 108;
    const int contentBottom = height - 190;

    if (g_page == 0) {
        if (g_effect == 0)
            drawColorBars(contentTop, contentBottom);
        else if (g_effect == 1)
            drawCheckerboard(contentTop, contentBottom);
        else
            drawRgbGradient(contentTop, contentBottom);
    }

    fillRect(0, 0, width, 104, 0x101722);
    fillRect(0, height - 190, width, 190, 0x101722);
    drawText(font_item, 32, 18, 0xffffff, "DIAGNOSTICO PS4");
    drawText(font_small, 36, 66, 0x91a4bc, "VIDEO %ux%u   |   IZQ/DER: PAGINA",
             g_display.width, g_display.height);

    static constexpr const char *pages[] = {"PANTALLA", "CONTROL", "AUDIO", "SISTEMA / LOGS"};
    drawText(font_item, width - 430, 28, 0x70d8ff, "%s", pages[g_page]);

    if (g_page == 0) {
        static constexpr const char *effects[] = {"BARRAS DE COLOR", "DAMERO", "DEGRADADO RGB"};
        drawText(font_small, 32, contentTop + 14, 0xffffff,
                 "PATRON: %s   |   ARRIBA/ABAJO: CAMBIAR", effects[g_effect]);
        if (g_effect == 1) {
            drawText(font_small, 32, contentTop + 54, 0x50c8ff,
                     "Comprueba enfoque, nitidez, niveles blanco/negro y bordes.");
        } else if (g_effect == 2) {
            drawText(font_small, 32, contentTop + 54, 0x50c8ff,
                     "Degradados RGB animados prueban transiciones de color y movimiento.");
        } else {
            drawText(font_small, 32, contentTop + 54, 0x50c8ff,
                     "Barras estaticas y grises prueban la salida de color.");
        }
        const int square = std::max(24, width / 36);
        const int travel = std::max(1, width - square);
        const int x = static_cast<int>((g_frame * 7) % static_cast<uint64_t>(travel));
        fillRect(x, contentBottom - square - 4, square, square, 0x50c8ff);
    } else if (g_page == 1) {
        drawText(font_item, 32, 126, 0xffffff, "ENTRADA DUALSHOCK 4");
        drawText(font_small, 36, 178, padConnected() ? 0x70e080 : 0xff7070,
                 "Mando: %s   |   lectura rc: 0x%08x",
                 padConnected() ? "CONECTADO" : "NO CONECTADO",
                 static_cast<unsigned>(g_padReadResult));

        static constexpr struct {
            const char *label;
            uint32_t mask;
        } buttons[] = {
            {"ARRIBA", ORBIS_PAD_BUTTON_UP}, {"ABAJO", ORBIS_PAD_BUTTON_DOWN},
            {"IZQUIERDA", ORBIS_PAD_BUTTON_LEFT}, {"DERECHA", ORBIS_PAD_BUTTON_RIGHT},
            {"L1", ORBIS_PAD_BUTTON_L1}, {"R1", ORBIS_PAD_BUTTON_R1},
            {"L2", ORBIS_PAD_BUTTON_L2}, {"R2", ORBIS_PAD_BUTTON_R2},
            {"TRIANGULO", ORBIS_PAD_BUTTON_TRIANGLE}, {"CIRCULO", ORBIS_PAD_BUTTON_CIRCLE},
            {"EQUIS", ORBIS_PAD_BUTTON_CROSS}, {"CUADRADO", ORBIS_PAD_BUTTON_SQUARE},
            {"L3", ORBIS_PAD_BUTTON_L3}, {"R3", ORBIS_PAD_BUTTON_R3},
            {"OPTIONS", ORBIS_PAD_BUTTON_OPTIONS}, {"TOUCH", ORBIS_PAD_BUTTON_TOUCH_PAD}
        };
        const int gap = 8;
        const int boxWidth = (width - 64 - gap * 3) / 4;
        const int boxHeight = 38;
        for (size_t i = 0; i < std::size(buttons); ++i) {
            const int column = static_cast<int>(i % 4);
            const int row = static_cast<int>(i / 4);
            const int x = 32 + column * (boxWidth + gap);
            const int y = 214 + row * (boxHeight + gap);
            const bool pressed = g_padReadOk && (g_padData.buttons & buttons[i].mask);
            fillRect(x, y, boxWidth, boxHeight, pressed ? 0x187850 : 0x202936);
            drawText(font_small, x + 8, y + 5, 0xffffff, "%s%s",
                     buttons[i].label, pressed ? "  PULSADO" : "");
        }

        const int stickY = 414;
        const int stickWidth = std::min(220, (width - 120) / 2);
        const int stickHeight = std::max(68, std::min(100, contentBottom - stickY - 58));
        drawStick(40, stickY, stickWidth, stickHeight, g_padData.leftStick.x,
                  g_padData.leftStick.y, "STICK IZQ.");
        drawStick(width / 2 + 20, stickY, stickWidth, stickHeight, g_padData.rightStick.x,
                  g_padData.rightStick.y, "STICK DER.");
        drawText(font_small, 40, contentBottom - 26, 0xe0e8f0, "L2: %3u / 255",
                 g_padData.analogButtons.l2);
        drawText(font_small, width / 2 + 20, contentBottom - 26, 0xe0e8f0, "R2: %3u / 255",
                 g_padData.analogButtons.r2);
    } else if (g_page == 2) {
        drawText(font_item, 32, 126, 0xffffff, "PRUEBA DE AUDIO");
        drawText(font_small, 36, 188, g_audio >= 0 ? 0x70e080 : 0xff7070,
                 "Salida principal: %s   |   rc/handle: 0x%08x",
                 g_audio >= 0 ? "ABIERTA" : "NO DISPONIBLE",
                 static_cast<unsigned>(g_audio));
        drawText(font_small, 36, 232, 0xe0e8f0, "Pulsa X para oir dos tonos cortos: 440 Hz y 880 Hz.");
        drawText(font_small, 36, 270, 0x91a4bc,
                 "48 kHz; SYSTEM/usuario inicial, mono/estereo. Nivel bajo (8%%).");
        drawText(font_small, 36, 310, 0xe0e8f0, "AudioOut init rc: 0x%08x",
                 static_cast<unsigned>(g_audioInitResult));
        if (g_audioSystemStateResult >= 0)
            drawText(font_small, 36, 346, 0xe0e8f0, "Audio system rc: 0x%08x   |   volumen: %.2f",
                     static_cast<unsigned>(g_audioSystemStateResult), g_audioSystemState.loudness);
        else
            drawText(font_small, 36, 346, 0xff9090, "Audio system rc: 0x%08x",
                     static_cast<unsigned>(g_audioSystemStateResult));
        drawText(font_small, 36, 382, 0xe0e8f0, "Ultimo rc de salida: 0x%08x",
                 static_cast<unsigned>(g_audioLastOutputResult));

        const int waveX = 36;
        const int waveY = 420;
        const int waveWidth = width - 72;
        const int waveHeight = 70;
        fillRect(waveX, waveY, waveWidth, waveHeight, 0x182230);
        fillRect(waveX, waveY + waveHeight / 2, waveWidth, 1, 0x536070);
        for (int x = 0; x < waveWidth; ++x) {
            const double phase = static_cast<double>(x) / std::max(1, waveWidth) * 6.283185307179586;
            const int offset = static_cast<int>(std::sin(phase) * (waveHeight * 0.38));
            fillRect(waveX + x, waveY + waveHeight / 2 + offset, 1, 2, 0x50c8ff);
        }
    } else {
        drawText(font_item, 32, 126, 0xffffff, "INFORMACION DEL SISTEMA");
        drawText(font_small, 36, 190, 0xe0e8f0,
                 "Modelo: PS4 Slim CUH-20xxA (reportado; sufijo exacto sin confirmar)");
        if (g_firmwareResult == 0)
            drawText(font_small, 36, 234, 0xe0e8f0, "Software del sistema: %s", g_firmware);
        else
            drawText(font_small, 36, 234, 0xff9090,
                     "Error al consultar software: 0x%08x", static_cast<unsigned>(g_firmwareResult));
        if (g_display.resolutionResult >= 0)
            drawText(font_small, 36, 278, 0xe0e8f0, "Resolucion actual: %ux%u",
                     g_display.resolution.width, g_display.resolution.height);
        else
            drawText(font_small, 36, 278, 0xff9090,
                     "Error al consultar resolucion: 0x%08x",
                     static_cast<unsigned>(g_display.resolutionResult));
        drawText(font_small, 36, 322, 0xe0e8f0, "DualShock 4: %s", padConnected() ? "conectado" : "no conectado");
        drawText(font_small, 36, 366, 0xe0e8f0, "Salida de audio: %s", g_audio >= 0 ? "abierta" : "no disponible");
        drawText(font_small, 36, 410, 0x91a4bc, "Los mensajes recientes aparecen abajo y se envian a Klog.");
    }

    drawLogs(height - 162);
    drawText(font_small, 32, height - 34, 0xc0c8d8,
             "X: tono   TRIANGULO: vibracion suave   OPTIONS: salir");
}

void playTestTones() {
    if (g_audio < 0) {
        logMessage("tone test requested but audio output is unavailable");
        return;
    }

    int16_t samples[kAudioGrain * 2];
    const uint32_t channels = g_audioStereo ? 2 : 1;
    constexpr uint32_t durationSamples = kToneDurationSamples;
    for (const double frequency : {440.0, 880.0}) {
        logMessage("playing low-level test tone: %.0f Hz", frequency);
        uint32_t emitted = 0;
        while (emitted < durationSamples) {
            const uint32_t count = kAudioGrain;
            for (uint32_t i = 0; i < count; ++i) {
                const uint32_t index = emitted + i;
                const uint32_t fade = std::min<uint32_t>({index, durationSamples - index - 1, 240});
                const double envelope = static_cast<double>(fade) / 240.0;
                const double phase = 6.283185307179586 * frequency * index / kAudioRate;
                const int16_t sample =
                    static_cast<int16_t>(std::sin(phase) * 32767.0 * kToneGain * envelope);
                for (uint32_t channel = 0; channel < channels; ++channel)
                    samples[i * channels + channel] = sample;
            }
            g_audioLastOutputResult = sceAudioOutOutput(g_audio, samples);
            if (g_audioLastOutputResult < 0) {
                logMessage("sceAudioOutOutput failed: 0x%08x",
                           static_cast<unsigned>(g_audioLastOutputResult));
                return;
            }
            emitted += count;
        }
    }
    logMessage("test tones completed");
}

void testRumble() {
    if (g_pad < 0 || !padConnected()) {
        logMessage("rumble test requested but no controller is connected");
        return;
    }

    const OrbisPadVibeParam gentle = {20, 16};
    const int result = scePadSetVibration(g_pad, &gentle);
    logMessage("scePadSetVibration start rc=0x%08x", static_cast<unsigned>(result));
    if (result < 0)
        return;

    usleep(120000);
    const OrbisPadVibeParam stop = {0, 0};
    const int stopResult = scePadSetVibration(g_pad, &stop);
    logMessage("scePadSetVibration stop rc=0x%08x", static_cast<unsigned>(stopResult));
}

void readController() {
    g_padReadOk = false;
    g_padData = {};
    g_padReadResult = g_pad >= 0 ? scePadReadState(g_pad, &g_padData) : -1;
    if (g_padReadResult == 0)
        g_padReadOk = true;

    const bool connected = padConnected();
    if (connected != g_wasConnected) {
        logMessage("controller %s", connected ? "connected" : "disconnected");
        g_wasConnected = connected;
    }

    const uint32_t buttons = g_padReadOk ? g_padData.buttons : 0;
    const uint32_t pressed = buttons & ~g_lastButtons;
    g_lastButtons = buttons;
    static constexpr struct {
        uint32_t mask;
        const char *name;
    } buttonNames[] = {
        {ORBIS_PAD_BUTTON_UP, "UP"}, {ORBIS_PAD_BUTTON_DOWN, "DOWN"},
        {ORBIS_PAD_BUTTON_LEFT, "LEFT"}, {ORBIS_PAD_BUTTON_RIGHT, "RIGHT"},
        {ORBIS_PAD_BUTTON_L1, "L1"}, {ORBIS_PAD_BUTTON_R1, "R1"},
        {ORBIS_PAD_BUTTON_L2, "L2"}, {ORBIS_PAD_BUTTON_R2, "R2"},
        {ORBIS_PAD_BUTTON_TRIANGLE, "TRIANGLE"}, {ORBIS_PAD_BUTTON_CIRCLE, "CIRCLE"},
        {ORBIS_PAD_BUTTON_CROSS, "CROSS"}, {ORBIS_PAD_BUTTON_SQUARE, "SQUARE"},
        {ORBIS_PAD_BUTTON_L3, "L3"}, {ORBIS_PAD_BUTTON_R3, "R3"},
        {ORBIS_PAD_BUTTON_OPTIONS, "OPTIONS"}, {ORBIS_PAD_BUTTON_TOUCH_PAD, "TOUCH_PAD"}
    };
    for (const auto &button : buttonNames) {
        if (pressed & button.mask)
            logMessage("controller button pressed: %s", button.name);
    }

    if (pressed & ORBIS_PAD_BUTTON_OPTIONS) {
        g_page = -1;
        return;
    }
    if (pressed & ORBIS_PAD_BUTTON_LEFT)
        g_page = (g_page + 3) % 4;
    if (pressed & ORBIS_PAD_BUTTON_RIGHT)
        g_page = (g_page + 1) % 4;
    if ((pressed & ORBIS_PAD_BUTTON_UP) && g_page == 0)
        g_effect = (g_effect + 2) % 3;
    if ((pressed & ORBIS_PAD_BUTTON_DOWN) && g_page == 0)
        g_effect = (g_effect + 1) % 3;
    if (pressed & ORBIS_PAD_BUTTON_CROSS)
        playTestTones();
    if (pressed & ORBIS_PAD_BUTTON_TRIANGLE)
        testRumble();
}

void closeServices() {
    if (g_audio >= 0) {
        const int result = sceAudioOutClose(g_audio);
        if (result < 0)
            logMessage("sceAudioOutClose failed: 0x%08x", static_cast<unsigned>(result));
        g_audio = -1;
    }
    if (g_pad >= 0) {
        const OrbisPadVibeParam stop = {0, 0};
        const int vibrationResult = scePadSetVibration(g_pad, &stop);
        const int closeResult = scePadClose(g_pad);
        if (vibrationResult < 0)
            logMessage("final scePadSetVibration failed: 0x%08x", static_cast<unsigned>(vibrationResult));
        if (closeResult < 0)
            logMessage("scePadClose failed: 0x%08x", static_cast<unsigned>(closeResult));
        g_pad = -1;
    }
    closeDisplay();
}

void openAudioOut() {
    g_audioInitResult = sceAudioOutInit();
    g_audioSystemStateResult = sceAudioOutGetSystemState(&g_audioSystemState);
    if (g_audioSystemStateResult < 0)
        logMessage("sceAudioOutGetSystemState failed: 0x%08x",
                   static_cast<unsigned>(g_audioSystemStateResult));
    else
        logMessage("audio system state rc=0x%08x, loudness=%.2f",
                   static_cast<unsigned>(g_audioSystemStateResult), g_audioSystemState.loudness);

    const int audioUsers[] = {ORBIS_USER_SERVICE_USER_ID_SYSTEM, g_user};
    for (size_t userIndex = 0; userIndex < sizeof(audioUsers) / sizeof(audioUsers[0]) && g_audio < 0;
         ++userIndex) {
        const int user = audioUsers[userIndex];
        if (user < 0 || (userIndex > 0 && user == audioUsers[0]))
            continue;
        const char *userType = user == ORBIS_USER_SERVICE_USER_ID_SYSTEM ? "SYSTEM" : "initial";
        for (const bool stereo : {false, true}) {
            const uint32_t format = stereo ? ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO
                                           : ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_MONO;
            g_audio = sceAudioOutOpen(user, ORBIS_AUDIO_OUT_PORT_TYPE_MAIN, 0,
                                      kAudioGrain, kAudioRate, format);
            logMessage("sceAudioOutOpen user=%s(%d), format=%s, rc/handle=0x%08x",
                       userType, user, stereo ? "stereo" : "mono",
                       static_cast<unsigned>(g_audio));
            if (g_audio >= 0) {
                g_audioStereo = stereo;
                break;
            }
        }
    }
    const char *audioFormat = g_audio < 0 ? "unavailable" : (g_audioStereo ? "stereo" : "mono");
    logMessage("audio init=0x%08x, main output format=%s, rc/handle=0x%08x",
               static_cast<unsigned>(g_audioInitResult),
               audioFormat, static_cast<unsigned>(g_audio));
}

} // namespace

int main() {
    logMessage("diagnostics app starting (build 01.05)");

    const int userServiceResult = sceUserServiceInitialize(nullptr);
    const int initialUserResult = sceUserServiceGetInitialUser(&g_user);
    logMessage("user service init=0x%08x, initial user rc=0x%08x, user=%d",
               static_cast<unsigned>(userServiceResult),
               static_cast<unsigned>(initialUserResult), g_user);
    if (initialUserResult == 0) {
        const int padInitResult = scePadInit();
        g_pad = scePadOpen(g_user, ORBIS_PAD_PORT_TYPE_STANDARD, 0, nullptr);
        logMessage("scePadInit rc=0x%08x, scePadOpen=0x%08x",
                   static_cast<unsigned>(padInitResult), static_cast<unsigned>(g_pad));
    }

    OrbisKernelSwVersion version = {};
    version.Size = sizeof(version);
    g_firmwareResult = sceKernelGetSystemSwVersion(&version);
    if (g_firmwareResult == 0) {
        version.VersionString[sizeof(version.VersionString) - 1] = '\0';
        const char *text = version.VersionString;
        while (*text == ' ')
            ++text;
        snprintf(g_firmware, sizeof(g_firmware), "%s", text);
        logMessage("system software: %s (version 0x%08x)",
                   g_firmware, version.Version);
    } else {
        logMessage("sceKernelGetSystemSwVersion failed: 0x%08x",
                   static_cast<unsigned>(g_firmwareResult));
    }

    if (!openDisplay()) {
        closeServices();
        return 1;
    }

    logMessage("model display uses the user-reported PS4 Slim CUH-20xxA family");
    drawFrame();
    if (!submitFrame()) {
        closeServices();
        return 1;
    }
    logMessage("opening AudioOut after the first VideoOut frame");
    openAudioOut();

    while (g_page >= 0) {
        readController();
        if (g_page < 0)
            break;
        drawFrame();
        if (!submitFrame())
            break;
    }

    logMessage("diagnostics app exiting");
    closeServices();
    return 0;
}
