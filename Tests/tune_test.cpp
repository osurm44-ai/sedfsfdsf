#include "../Source/AutoTune.h"
#include <cstdio>
#include <chrono>

// Cikisin temel frekansini otokorelasyonla olcer.
static double measure (const std::vector<float>& y, double sr, double guess)
{
    const int start = (int) y.size() / 2, n = 16384;
    double best = -1e30; int bt = 0;
    auto ac = [&] (int t) { double s = 0; for (int i = start; i < start + n; ++i) s += y[i] * y[i + t]; return s; };
    for (int t = (int) (sr / guess * 0.8); t <= (int) (sr / guess * 1.2); ++t)
        if (double v = ac (t); v > best) { best = v; bt = t; }
    const double a = ac (bt - 1), c = ac (bt + 1);
    return sr / (bt + 0.5 * (a - c) / (a - 2 * best + c));
}

int main()
{
    int fails = 0;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (double f : { 98.0, 112.0, 158.0, 226.0, 320.0, 452.0, 640.0 })
        {
            AutoTune t; t.prepare (sr); t.setParams (0, 0xFFF, 0.0f, 1.0f);
            std::vector<float> y; double ph = 0; float peak = 0;
            for (int i = 0; i < (int) (sr * 2); ++i)
            {
                ph += 2 * M_PI * f / sr;
                y.push_back (t.process ((float) (0.3 * std::sin (ph) + 0.15 * std::sin (2 * ph) + 0.08 * std::sin (3 * ph))));
                peak = std::max (peak, std::abs (y.back()));
            }
            const double want = 440 * std::pow (2.0, std::round (12 * std::log2 (f / 440)) / 12);
            const double got = measure (y, sr, want);
            const double cents = 1200 * std::log2 (got / want);
            const bool ok = std::abs (cents) < 10 && peak < 0.8f;
            fails += ! ok;
            printf ("sr %6.0f giris %6.1f hedef %6.1f cikis %6.1f hata %+5.1f cent tepe %.2f %s\n", sr, f, want, got, cents, peak, ok ? "OK" : "HATA");
        }
    AutoTune t; t.prepare (48000); t.setParams (0, 0xAB5, 0, 1);
    auto a = std::chrono::steady_clock::now(); float s = 0; double ph = 0;
    for (int i = 0; i < 480000; ++i) { ph += 2 * M_PI * 150 / 48000; s += t.process ((float) std::sin (ph)); }
    printf ("CPU: 10 sn ses %.3f sn'de islendi (%g)\n", std::chrono::duration<double> (std::chrono::steady_clock::now() - a).count(), s > 0 ? 1.0 : 0.0);
    return fails;
}
