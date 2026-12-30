#pragma once
#include "Dsp.h"
namespace xm {
constexpr int numBands = 8;
constexpr std::array<double, numBands> bandHz{50, 110, 230, 500, 1200, 3000, 7000, 12000};
inline Coeffs bandCoeffs(int i, double fs, double db) {
    if (i == 0) return Coeffs::shelf(fs, bandHz[0], db, false);
    if (i == numBands - 1) return Coeffs::shelf(fs, bandHz[(size_t) i], db, true);
    return Coeffs::bell(fs, bandHz[(size_t) i], 0.9, db);
}
struct ChainSettings {
    float trimDb = 0;                       // nivela a entrada antes da compressão
    std::array<float, numBands> eqDb{};
    float glue = 0.5f, punch = 0.3f, width = 1.0f, monoHz = 120, driveDb = 0, ceilingDb = -0.3f;
    float subHz = 0;          // corte subsônico em 22 Hz; 0 desliga
};

class Limiter {
public:
    void prepare(double fs) {
        window = std::max(8, (int) std::lround(fs * 0.002)); rel = 1 - std::exp(-1 / (float) (fs * 0.06));
        for (auto& d : delay) d.prepare(TruePeak8::delay + window);
        qv.assign((size_t) window + 3, 1); qi.assign((size_t) window + 3, 0); box.assign((size_t) window, 1); reset();
    }
    void reset() {
        for (auto& d : delay) d.reset();
        for (auto& u : up) u.reset();
        head = tail = 0; idx = 0; env = 1; std::fill(box.begin(), box.end(), 1.0f); boxPos = 0; sum = window; prevPeak = 0; 
    }
    int latency() const { return TruePeak8::delay + window; }
    float tick(float& l, float& r, float ceiling) {
        const float peak = std::max(up[0].tick(l), up[1].tick(r));
        const float p2 = std::max(peak, prevPeak); prevPeak = peak;   // cobre os dois lados de cada amostra
        const float need = p2 > ceiling ? ceiling / p2 : 1.0f;
        // mínimo deslizante (fila monotônica em anel)
        const int cap = (int) qv.size();
        while (head != tail && qv[(size_t) ((tail + cap - 1) % cap)] >= need) tail = (tail + cap - 1) % cap;
        qv[(size_t) tail] = need; qi[(size_t) tail] = idx; tail = (tail + 1) % cap;
        while (idx - qi[(size_t) head] > window) head = (head + 1) % cap;
        ++idx;
        const float m = qv[(size_t) head];
        env = m < env ? m : env + (m - env) * rel;
        sum += (double) env - box[(size_t) boxPos]; box[(size_t) boxPos] = env; if (++boxPos == window) boxPos = 0;
        const float g = std::min(1.0f, (float) (sum / window));
        l = std::clamp(delay[0].tick(l) * g, -ceiling, ceiling);
        r = std::clamp(delay[1].tick(r) * g, -ceiling, ceiling);
        return g;
    }
private:
    int window = 96, head = 0, tail = 0, boxPos = 0; long long idx = 0; float rel = 0.001f, env = 1, prevPeak = 0; double sum = 96;
    std::array<TruePeak8, 2> up; std::array<Delay, 2> delay; std::vector<float> qv, box; std::vector<long long> qi;
};

class Chain {
public:
    void prepare(double sampleRate) {
        fs = sampleRate; limiter.prepare(fs); smooth = 1 - std::exp(-(float) step / (float) (fs * 0.03));
        for (auto& f : scHp) f.c = Coeffs::highpass(fs, 90, 0.7071);
        reset(target);
    }
    void reset(const ChainSettings& s) {
        target = now = s; count = 0;
        for (auto& ch : eq) for (auto& b : ch) b.reset();
        for (auto& f : sideHp) f.reset();
        midAp.reset(); for (auto& f : subHp) f.reset();
        for (auto& f : scHp) f.reset();
        for (auto& u : up) u.reset();
        for (auto& d : down) d.reset();
        limiter.reset(); glueDb = punchDb = fast = slow = 0; rms = 0; force = true; monoMix = s.monoHz >= 20 ? 1.0f : 0.0f; subMix = s.subHz > 0 ? 1.0f : 0.0f; for (auto& f : subHp) f.c = Coeffs::highpass(fs, 22, 0.7071);
        update();
    }
    void set(const ChainSettings& s) { target = s; }
    int latency() const { return Fir4x::phaseTaps + limiter.latency(); }

    // Parte 1: nível, EQ, graves em mono, largura, glue e punch.
    void processTone(float* L, float* R, int n) {
        float top = 0;
        for (int i = 0; i < n; ++i) {
            if (count-- <= 0) { count = step - 1; update(); }
            double l = L[i] * trimG, r = R[i] * trimG;
            l += (subHp[0].tick(l) - l) * subMix; r += (subHp[1].tick(r) - r) * subMix;
            for (int b = 0; b < numBands; ++b) { l = eq[0][(size_t) b].tick(l); r = eq[1][(size_t) b].tick(r); }
            double m = 0.5 * (l + r), s = 0.5 * (l - r);
            // Lateral com LR4 passa-alta; o meio passa pelo all-pass equivalente para manter a fase alinhada.
            const double ap = midAp.tick(m), sh = sideHp[1].tick(sideHp[0].tick(s));
            m += (ap - m) * monoMix; s += (sh - s) * monoMix; s *= now.width;
            l = m + s; r = m - s;
            const double a = scHp[0].tick(l), b = scHp[1].tick(r);
            rms += (0.5 * (a * a + b * b) - rms) * rmsC;
            const float level = 10 * std::log10((float) rms + 1e-9f), over = level - glueThr, knee = 6;
            const float red = over <= -knee / 2 ? 0 : over >= knee / 2 ? over * glueSlope : glueSlope * (over + knee / 2) * (over + knee / 2) / (2 * knee);
            glueDb += (red - glueDb) * (red > glueDb ? atkC : relC);
            const float pk = (float) std::max(std::abs(l), std::abs(r));
            fast += (pk - fast) * (pk > fast ? fastA : envR); slow += (pk - slow) * (pk > slow ? slowA : envR);
            const float want = fast > 1e-4f ? std::min(now.punch * 4.0f, std::max(0.0f, gainToDb(fast / std::max(slow, 1e-5f))) * now.punch * 0.6f) : 0.0f;
            punchDb += (want - punchDb) * punchC; top = std::max(top, punchDb);
            const float g = std::exp((punchDb - glueDb) * 0.115129255f);
            L[i] = (float) l * g; R[i] = (float) r * g;
        }
        glueMeter = glueDb; punchMeter = top;
    }
    // Parte 2: ganho final, soft clipper 4x e limiter true peak. Retorna o menor ganho do limiter.
    float processLoud(float* L, float* R, int n) {
        float minG = 1, clipIn = 0;
        for (int i = 0; i < n; ++i) {
            driveG += (driveT - driveG) * gainC; ceilG += (ceilT - ceilG) * gainC;
            const float top = ceilG * 1.08f, inv = 1 / top; float o[4];
            for (int c = 0; c < 2; ++c) {
                float& x = c ? R[i] : L[i];
                up[(size_t) c].tick(x * driveG, o);
                for (float& v : o) { clipIn = std::max(clipIn, std::abs(v)); v = top * shape(v * inv); }
                x = down[(size_t) c].tick(o);
            }
            minG = std::min(minG, limiter.tick(L[i], R[i], ceilG * 0.988f)); // 0,1 dB de folga
        }
        clipMeter = std::max(0.0f, gainToDb(clipIn / (ceilG * 1.08f)));
        return minG;
    }
    void applyLoudSettings() { driveT = dbToGain(target.driveDb); ceilT = dbToGain(target.ceilingDb); }
    void resetLoud(const ChainSettings& s) { target = s; for (auto& u : up) u.reset(); for (auto& d : down) d.reset(); limiter.reset(); applyLoudSettings(); driveG = driveT; ceilG = ceilT; }
    void process(float* L, float* R, int n) { applyLoudSettings(); processTone(L, R, n); limiterMeter = -gainToDb(processLoud(L, R, n)); }
    float punchMeter = 0, glueMeter = 0, limiterMeter = 0, clipMeter = 0;
private:
    static float shape(float x) {
        const float t = 0.7f, a = std::abs(x); if (a <= t) return x;
        const float y = t + (1 - t) * std::tanh((a - t) / (1 - t)); return x < 0 ? -y : y;
    }
    void update() {
        const float k = force ? 1.0f : smooth;
        auto go = [k](float& v, float t) { v += (t - v) * k; if (std::abs(t - v) < 1e-4f) v = t; };
        go(now.trimDb, target.trimDb); go(now.glue, target.glue); go(now.punch, target.punch); go(now.width, target.width);
        for (int b = 0; b < numBands; ++b) {
            auto& v = now.eqDb[(size_t) b]; const float old = v; go(v, target.eqDb[(size_t) b]);
            if (force || old != v) eq[0][(size_t) b].c = eq[1][(size_t) b].c = bandCoeffs(b, fs, v);
        }
        go(subMix, target.subHz > 0 ? 1.0f : 0.0f);
        go(monoMix, target.monoHz >= 20 ? 1.0f : 0.0f);
        const float hz = std::max(20.0f, target.monoHz), oldHz = monoNow; go(monoNow, hz);
        if (force || oldHz != monoNow) { sideHp[0].c = sideHp[1].c = Coeffs::highpass(fs, monoNow, 0.70710678); midAp.c = Coeffs::allpass(fs, monoNow, 0.70710678); }
        trimG = dbToGain(now.trimDb); glueThr = -15 - 10 * now.glue; glueSlope = now.glue <= 0 ? 0 : 1 - 1 / (1 + 1.5f * now.glue);
        auto c = [this](double sec) { return (float) (1 - std::exp(-1 / (fs * sec))); };
        if (force) { rmsC = c(.005); atkC = c(.02); relC = c(.15); fastA = c(.0005); slowA = c(.02); envR = c(.06); punchC = c(.0005); gainC = c(.02); applyLoudSettings(); driveG = driveT; ceilG = ceilT; }
        force = false;
    }
    static constexpr int step = 32;
    double fs = 48000; ChainSettings target, now; int count = 0; bool force = true; float smooth = 0.02f;
    std::array<std::array<Biquad, numBands>, 2> eq; std::array<Biquad, 2> sideHp, scHp, subHp; Biquad midAp;
    std::array<Upsampler4, 2> up; std::array<Downsampler4, 2> down; Limiter limiter;
    double rms = 0; float trimG = 1, monoMix = 1, monoNow = 120, glueThr = -17, glueSlope = 0.4f, glueDb = 0, punchDb = 0, fast = 0, slow = 0;
    float rmsC = 0, atkC = 0, relC = 0, fastA = 0, slowA = 0, envR = 0, punchC = 0, gainC = 0.001f, driveG = 1, driveT = 1, ceilG = 1, ceilT = 1, subMix = 0;
};
}
