// jpeg EINGABE.bgrx BREIT HOCH GUETE VOLL AUSGABE: eine Datei schreiben und die Zeit je Bild ausgeben
#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "../jpeg.h"

int main(int, char **a)
{
    const int w = atoi(a[2]), h = atoi(a[3]);
    std::vector<uint8_t> b(size_t(w) * h * 4), z;
    FILE *f = fopen(a[1], "rb");
    if (!f || fread(b.data(), 1, b.size(), f) != b.size()) return 2;
    fclose(f);
    const int mal = w * h > 100000 ? 40 : 1;
    const auto t = std::chrono::steady_clock::now();
    for (int i = 0; i < mal; i++) jpeg_schreiben(b.data(), w, h, w * 4, atoi(a[4]), atoi(a[5]), z);
    printf("%.2f\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() / mal);
    f = fopen(a[6], "wb");
    fwrite(z.data(), 1, z.size(), f);
    return fclose(f);
}
