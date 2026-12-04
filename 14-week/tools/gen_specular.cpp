// Генератор карты бликов (specular map) для assets/container.png
//   container_specular.png - 512x512, RGB (серый): белое = блестит, чёрное = матовое.
//   Рамка ящика (кромка, поперечные балки, центральная стойка, диагонали) считается "металлом",
//   доски между ними - "деревом" с почти нулевым бликом.
// Сборка и запуск (из папки 14-week):
//   g++ -O2 -I external/stb tools/gen_specular.cpp -o build/gen_specular && ./build/gen_specular
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

float clamp01(float v) { return std::min(1.0f, std::max(0.0f, v)); }
float smoothstep(float a, float b, float x) { float t = clamp01((x - a) / (b - a)); return t * t * (3 - 2 * t); }

// 1 внутри полосы [a, b] с мягким краем soft пикселей
float band(float x, float a, float b, float soft = 3.0f) {
    return smoothstep(a - soft, a, x) * (1.0f - smoothstep(b, b + soft, x));
}

int main() {
    int w, h, n;
    unsigned char* src = stbi_load("assets/container.png", &w, &h, &n, 3);
    if (!src) { std::fprintf(stderr, "нет assets/container.png (запускать из 14-week)\n"); return 1; }

    // положение элементов рамки найдено по профилю средней яркости строк/столбцов
    // (балки заметно светлее досок: ~145 против ~60-90); y - сверху вниз, как в файле
    const float rowsA[] = {  0,  78, 194, 294, 414, 494};
    const float rowsB[] = {  8,  90, 208, 308, 424, 511};
    const float colsA[] = {  0, 250, 506};
    const float colsB[] = {  6, 262, 511};

    std::vector<unsigned char> out((size_t)w * h * 3);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const unsigned char* p = src + 3 * (y * w + x);
            float lum = (0.3f * p[0] + 0.59f * p[1] + 0.11f * p[2]) / 255.0f;

            // где проходит рамка (с запасом - точнее отберёт яркость ниже)
            float frame = 0.0f;
            for (int i = 0; i < 6; i++) frame = std::max(frame, band((float)y, rowsA[i], rowsB[i]));
            for (int i = 0; i < 3; i++) frame = std::max(frame, band((float)x, colsA[i], colsB[i]));
            float d1 = std::fabs((float)x - (float)y) / std::sqrt(2.0f);              // диагональ "\"
            float d2 = std::fabs((float)x + (float)y - (w - 1)) / std::sqrt(2.0f);   // диагональ "/"
            frame = std::max(frame, 1.0f - smoothstep(5.0f, 9.0f, std::min(d1, d2)));

            // внутри рамки блестят только светлые пиксели - так край маски сам подстраивается под рисунок
            float metal = frame * smoothstep(0.30f, 0.50f, lum);

            // металл: 0.55..1.0 с "царапинами" из яркости, дерево: почти 0
            float s = metal * (0.55f + 0.45f * lum) + (1.0f - metal) * 0.06f * lum;
            unsigned char v = (unsigned char)std::lround(clamp01(s) * 255.0f);
            out[3 * (y * w + x) + 0] = out[3 * (y * w + x) + 1] = out[3 * (y * w + x) + 2] = v;
        }

    stbi_image_free(src);
    if (!stbi_write_png("assets/container_specular.png", w, h, 3, out.data(), w * 3)) {
        std::fprintf(stderr, "не удалось записать assets/container_specular.png\n");
        return 1;
    }
    std::printf("assets/container_specular.png  %dx%d\n", w, h);
    return 0;
}
