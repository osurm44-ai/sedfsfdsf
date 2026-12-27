// Dusuk gecikmeli autotune: YIN perde algilama + periyot senkron gecikme hatti.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

class AutoTune
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        decim = std::max (1, (int) std::lround (sr / 12000.0));
        dsr = sr / decim;
        tauMin = std::max (2, (int) (dsr / 900.0));
        tauMax = (int) (dsr / 70.0) + 1;
        win = tauMax;
        hist.assign ((size_t) (win + tauMax + 1), 0.0f);
        frame = hist;
        diff.assign ((size_t) tauMax + 1, 1.0f);
        ring.assign (1 << 16, 0.0f);
        lpCoef = (float) (1.0 - std::exp (-2.0 * pi * 1500.0 / sr));
        reset();
    }

    void reset()
    {
        std::fill (hist.begin(), hist.end(), 0.0f);
        std::fill (ring.begin(), ring.end(), 0.0f);
        lp1 = lp2 = 0; dcount = hop = histPos = write = 0;
        delay = minDelay + 100.0; oldDelay = delay; fade = 0; fadeLen = 1;
        period = 200.0; voiced = false; corr = targetCorr = 0; note = -1000;
    }

    // key: 0=Do ... 11=Si.  mask: gamdaki notalar (bit0 = tonik).  speedMs: 0 = robotik.
    void setParams (int newKey, int newMask, float newSpeedMs, float newAmount)
    {
        key = newKey; mask = newMask; amount = newAmount;
        glide = newSpeedMs <= 0.0f ? 1.0 : 1.0 - std::exp (-1.0 / (0.001 * newSpeedMs * sr));
        glide = std::max (glide, 1.0 - std::exp (-1.0 / (0.002 * sr))); // tik sesini onler
    }

    float process (float x)
    {
        analyse (x);
        ring[(size_t) write] = x;

        corr += glide * (targetCorr - corr);
        const double ratio = std::pow (2.0, corr * amount / 12.0);
        const double step = 1.0 - ratio;
        delay += step;
        oldDelay += step;

        // Okuma noktasi araliktan cikinca tam bir periyot atla ve yumusak gecis yap.
        if (fade == 0 && (delay < minDelay || delay > minDelay + 1.5 * period))
        {
            oldDelay = delay;
            while (delay < minDelay) delay += period;
            while (delay > minDelay + 1.5 * period) delay -= period;
            fadeLen = fade = std::max (16, (int) std::min (period * 0.5, 0.004 * sr));
        }

        float y = read (delay);
        if (fade > 0)
        {
            const float g = (float) fade / (float) fadeLen;
            y += g * (read (std::max (2.0, oldDelay)) - y);
            --fade;
        }
        write = (write + 1) & mask16;
        return y;
    }

    float detectedHz() const { return voiced ? (float) (sr / period) : 0.0f; }

private:
    static constexpr double pi = 3.14159265358979323846;
    static constexpr double minDelay = 32.0;
    static constexpr int mask16 = (1 << 16) - 1;

    float read (double d) const // 4 noktali Hermite
    {
        double pos = (double) write - d;
        const int i = (int) std::floor (pos);
        const float t = (float) (pos - i);
        const float a = ring[(size_t) ((i - 1) & mask16)], b = ring[(size_t) (i & mask16)],
                    c = ring[(size_t) ((i + 1) & mask16)], e = ring[(size_t) ((i + 2) & mask16)];
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e,
                    c3 = 0.5f * (e - a) + 1.5f * (b - c);
        return ((c3 * t + c2) * t + c1) * t + b;
    }

    void analyse (float x)
    {
        lp1 += lpCoef * (x - lp1);
        lp2 += lpCoef * (lp1 - lp2);
        if (++dcount >= decim)
        {
            dcount = 0;
            hist[(size_t) histPos] = lp2;
            histPos = (histPos + 1) % (int) hist.size();
        }
        if (++hop >= 256) { hop = 0; detect(); }
    }

    void detect()
    {
        const int n = (int) hist.size();
        float energy = 0;
        for (int i = 0; i < n; ++i)
        {
            frame[(size_t) i] = hist[(size_t) ((histPos + i) % n)];
            energy += frame[(size_t) i] * frame[(size_t) i];
        }
        if (energy / (float) n < 1.0e-6f) { unvoiced(); return; }

        float running = 0;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            float d = 0;
            for (int i = n - win - tau; i < n - tau; ++i)
            {
                const float v = frame[(size_t) i] - frame[(size_t) (i + tau)];
                d += v * v;
            }
            running += d;
            diff[(size_t) tau] = running > 0 ? d * (float) tau / running : 1.0f;
        }

        int best = -1;
        for (int tau = tauMin; tau < tauMax; ++tau)
            if (diff[(size_t) tau] < 0.18f)
            {
                while (tau + 1 < tauMax && diff[(size_t) tau + 1] < diff[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        if (best < 0) { unvoiced(); return; }

        const float a = diff[(size_t) best - 1], b = diff[(size_t) best], c = diff[(size_t) best + 1];
        const float den = a - 2 * b + c;
        const double tau = best + (std::abs (den) > 1.0e-9f ? 0.5 * (a - c) / den : 0.0);

        voiced = true;
        period = tau * decim;
        const double midi = 69.0 + 12.0 * std::log2 (sr / period / 440.0);

        int nearest = -1000;
        double dist = 100.0;
        for (int m = (int) midi - 6; m <= (int) midi + 7; ++m)
            if ((mask >> (((m - key) % 12 + 12) % 12)) & 1)
                if (std::abs (m - midi) < dist) { dist = std::abs (m - midi); nearest = m; }

        // Histerezis: iki nota sinirinda titremeyi engeller.
        const bool noteStillValid = note > -1000 && ((mask >> (((note - key) % 12 + 12) % 12)) & 1);
        if (! noteStillValid || std::abs (midi - note) > dist + 0.15) note = nearest;
        targetCorr = note - midi;
    }

    void unvoiced() { voiced = false; targetCorr = 0; note = -1000; }

    double sr = 44100, dsr = 11025, period = 200, delay = 132, oldDelay = 132;
    double corr = 0, targetCorr = 0, glide = 1, amount = 1;
    int decim = 4, tauMin = 12, tauMax = 158, win = 158, dcount = 0, hop = 0, histPos = 0;
    int write = 0, fade = 0, fadeLen = 1, key = 0, mask = 0xAB5, note = -1000;
    float lp1 = 0, lp2 = 0, lpCoef = 0.5f;
    bool voiced = false;
    std::vector<float> hist, frame, diff, ring;
};
