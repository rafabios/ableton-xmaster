#pragma once
#include "Chain.h"
#include <atomic>
namespace xm {
constexpr int numThirds = 30; // 25 Hz a 20 kHz
using Curve = std::array<float, numThirds>;
inline double thirdHz(int i) { return 1000 * std::pow(10.0, (i - 16) / 10.0); }
struct Audio { std::vector<float> l, r; double rate = 48000; int size() const { return (int) l.size(); } };

// Ponto de partida de cada estilo. Glue e punch em %. A ordem é a do parâmetro: estilo novo entra sempre no fim, senão os projetos salvos trocam de estilo.
// Volume do drop: full-on e drum and bass vêm de medição; nos outros, de fontes publicadas ou de estimativa a partir do integrado medido. Glue e punch são estimativas.
// Techno, EDM, drum and bass e dubstep ficam no lado mais baixo da faixa típica: 0,5 LU a mais custa cerca de 0,7 dB de clipper, e quem quiser sobe no controle.
struct StyleInfo { const char* name; int group; float loudness, glue, punch, monoHz; }; // group: posição em styleGroups; 3 = nenhum
constexpr std::array<const char*, 3> styleGroups{"Psytrance", "Techno e house", "EDM e bass"};
constexpr int numStyles = 12, referenceStyle = 3, firstMeasured = 5;
constexpr std::array<StyleInfo, numStyles> styles{{
    {"Psy full-on", 0, -7, 50, 30, 120},
    {"Psy progressive", 0, -7.5f, 50, 30, 120},
    {"Dark / forest", 0, -7, 50, 30, 120},
    {"Referência", 3, -7, 50, 30, 120},
    {"Hi-tech / psycore", 0, -7.5f, 50, 30, 120},
    {"Techno", 1, -7, 55, 25, 150},
    {"Melodic house / techno", 1, -7.5f, 40, 25, 150},
    {"House / tech house", 1, -7.2f, 50, 35, 120},
    {"EDM / big room", 2, -6.5f, 55, 40, 120},
    {"Trance", 2, -6.8f, 35, 25, 120},
    {"Drum and bass", 2, -6, 35, 50, 120},
    {"Dubstep / bass", 2, -6.5f, 35, 50, 120},
}};
// Diferença para a curva full-on, em dB por terço de oitava (25 Hz a 20 kHz). Estatística lida de gráficos públicos de faixas lançadas (5 por estilo, 10 em house); precisão de 1 a 2 dB.
constexpr std::array<Curve, numStyles - firstMeasured> styleDiff{{
    {{1.5f, 1.5f, 2.5f, 2.8f, 2.1f, 1.3f, 1.1f, 1.3f, 2.2f, 2.4f, 1.3f, -0.1f, -0.6f, -0.6f, -0.8f, -1.4f, -1.7f, -2.0f, -2.7f, -3.2f, -2.4f, -1.3f, -0.7f, -0.2f, 0.2f, 0.3f, 0.2f, -0.6f, -0.6f, -0.6f}}, // Techno
    {{-0.6f, -0.6f, 1.1f, 2.3f, 2.2f, 1.0f, 0.0f, -0.2f, 0.5f, 1.6f, 1.7f, 0.8f, -0.2f, -1.0f, -1.4f, -1.2f, -0.9f, -0.8f, -1.2f, -1.5f, -1.2f, -0.6f, -0.3f, 0.1f, 0.3f, -0.2f, -0.5f, -0.9f, -0.9f, -0.9f}}, // Melodic house / techno
    {{-0.2f, -0.2f, 1.3f, 2.0f, 1.9f, 1.5f, 1.2f, 1.1f, 1.8f, 2.7f, 2.5f, 1.6f, 0.5f, -0.8f, -1.8f, -2.6f, -2.9f, -2.8f, -2.6f, -2.3f, -1.5f, -0.7f, -0.2f, 0.2f, 0.3f, -0.1f, -0.5f, -1.4f, -1.4f, -1.4f}}, // House / tech house
    {{-2.1f, -2.1f, -1.3f, -1.0f, -1.5f, -1.7f, -1.4f, -1.4f, -1.0f, -0.3f, 0.0f, 0.2f, 0.8f, 1.9f, 2.3f, 1.6f, 1.5f, 1.4f, 0.9f, 0.5f, 0.8f, 0.9f, 0.3f, -0.3f, -0.6f, -1.1f, -1.4f, -1.7f, -1.7f, -1.7f}}, // EDM / big room
    {{-0.3f, -0.3f, 0.6f, 0.4f, 0.0f, 0.2f, 0.3f, -0.0f, 0.5f, 1.7f, 1.6f, 0.2f, -0.3f, -0.1f, -0.4f, -0.8f, -0.9f, -1.0f, -1.1f, -0.8f, -0.1f, 0.5f, 0.5f, 0.2f, -0.0f, -0.4f, -0.7f, -1.3f, -1.3f, -1.3f}}, // Trance
    {{2.2f, 2.2f, 0.5f, -1.9f, -3.6f, -4.0f, -3.3f, -2.1f, -0.4f, 1.1f, 1.5f, 1.4f, 0.6f, -0.0f, 0.1f, 0.3f, 0.4f, 0.3f, 0.0f, -0.0f, 0.5f, 1.0f, 1.2f, 1.6f, 1.7f, 1.4f, 1.6f, 1.8f, 1.8f, 1.8f}}, // Drum and bass
    {{9.4f, 9.4f, 5.2f, 0.1f, -4.0f, -5.4f, -4.7f, -3.2f, -1.8f, -1.7f, -2.5f, -3.0f, -3.3f, -3.2f, -2.4f, -1.1f, 0.7f, 2.2f, 2.7f, 3.1f, 4.0f, 4.5f, 4.4f, 3.8f, 2.7f, 1.6f, 1.2f, 1.2f, 1.2f, 1.2f}}, // Dubstep / bass
}};
// Curva em dB por terço de oitava. O estilo 0 é a média medida nos drops de cinco faixas de psytrance já lançadas
// (só a estatística do espectro). Os estilos 1 e 2 são variações estimadas a partir dela.
inline Curve styleCurve(int style) {
    Curve c{{-25.3f, -13.9f, -4.8f, -0.3f, 0.0f, -1.2f, -2.7f, -4.2f, -6.1f, -8.3f, -9.5f, -9.4f, -9.1f, -8.8f, -8.6f,
             -8.7f, -9.3f, -9.9f, -10.1f, -10.4f, -11.4f, -12.3f, -12.7f, -12.7f, -12.4f, -12.0f, -12.7f, -14.9f, -18.7f, -24.2f}};
    for (int i = 0; i < numThirds; ++i) {
        const double f = thirdHz(i);
        if (style == 1) c[(size_t) i] += f < 90 ? 0.8f : f > 2000 ? -1.5f : 0.0f;                    // Progressive: mais grave, topo mais macio
        if (style == 2) c[(size_t) i] += f > 180 && f < 1500 ? 1.5f : f > 6000 ? -1.0f : 0.0f;       // Dark / Forest: mais médios
        if (style == 4) c[(size_t) i] += f < 130 ? -1.3f : f > 5700 ? -3.6f : 0.0f; // Hi-tech / psycore: diferença medida entre gêneros (16 faixas de cada)
        if (style >= firstMeasured) { const float d = styleDiff[(size_t) (style - firstMeasured)][(size_t) i]; c[(size_t) i] += f < 60 ? std::min(3.0f, d) : d; } // no subgrave, no máximo +3 dB: se a música não tem sub, mais que isso só levanta ruído
    }
    return c;
}
inline Curve measureCurve(const Audio& a) {
    constexpr size_t N = 16384; std::vector<double> power(N / 2 + 1); std::vector<std::complex<double>> x(N);
    for (size_t p = 0; p + N <= a.l.size(); p += N / 2) {
        // L e R como parte real e imaginária: a potência somada sai de X[k] e X[N-k].
        for (size_t i = 0; i < N; ++i) { const double w = 0.5 - 0.5 * std::cos(2 * pi * (double) i / N); x[i] = {a.l[p + i] * w, a.r[p + i] * w}; }
        fft(x);
        for (size_t k = 1; k < N / 2; ++k) power[k] += std::norm(x[k]) + std::norm(x[N - k]);
    }
    Curve c{};
    for (int i = 0; i < numThirds; ++i) {
        const double lo = thirdHz(i) * std::pow(10.0, -0.05) * N / a.rate, hi = thirdHz(i) * std::pow(10.0, 0.05) * N / a.rate; double e = 0;
        for (size_t k = (size_t) lo; k <= (size_t) hi + 1 && k < N / 2; ++k) { const double cover = std::min(hi, k + .5) - std::max(lo, k - .5); if (cover > 0) e += power[k] * cover; }
        c[(size_t) i] = (float) (10 * std::log10(e + 1e-12));
    }
    return c;
}
// Ajuste por mínimos quadrados com regularização: ganhos das 8 bandas que aproximam a curva alvo.
inline std::array<float, numBands> fitEq(const Curve& have, const Curve& want) {
    constexpr int first = 2, last = 28; double mean = 0; // 40 Hz a 16 kHz
    for (int i = first; i <= last; ++i) mean += want[(size_t) i] - have[(size_t) i];
    mean /= last - first + 1;
    double A[numBands][numThirds], g[numBands]{};
    for (int b = 0; b < numBands; ++b) { const auto c = bandCoeffs(b, 96000, 1.0); for (int i = 0; i < numThirds; ++i) A[b][i] = c.magDb(thirdHz(i), 96000); }
    for (int it = 0; it < 200; ++it) for (int b = 0; b < numBands; ++b) {
        double num = 0, den = 0.6;
        for (int i = first; i <= last; ++i) {
            double res = std::clamp((double) want[(size_t) i] - have[(size_t) i] - mean, -9.0, 9.0);
            for (int k = 0; k < numBands; ++k) if (k != b) res -= g[k] * A[k][i];
            num += A[b][i] * res; den += A[b][i] * A[b][i];
        }
        g[b] = std::clamp(num / den, -5.0, 5.0);
    }
    std::array<float, numBands> out{}; for (int b = 0; b < numBands; ++b) out[(size_t) b] = (float) g[b];
    return out;
}
inline float integrated(const Audio& a) { LoudnessMeter m; m.prepare(a.rate); m.process(a.l.data(), a.r.data(), a.size()); return m.integratedLufs(); }
// Acha o drop: o trecho mais alto entre os que têm kick e baixo. Só o volume não basta,
// porque um lead agudo no break pode medir mais LUFS do que o drop.
inline Audio loudestSection(const Audio& a, double seconds = 20) {
    const int want = (int) (seconds * a.rate); if (a.size() <= want) return a;
    LoudnessMeter m; m.prepare(a.rate); const int hop = (int) std::lround(a.rate * .1); std::vector<double> p, low;
    Biquad hp, lp; hp.c = Coeffs::highpass(a.rate, 35, .7071); lp.c = Coeffs::shelf(a.rate, 200, -40, true); double e = 0;
    for (int i = 0; i + hop <= a.size(); i += hop) {
        m.process(a.l.data() + i, a.r.data() + i, hop); p.push_back(std::pow(10.0, m.momentaryLufs() / 10)); e = 0;
        for (int k = i; k < i + hop; ++k) { const double x = lp.tick(hp.tick(a.l[(size_t) k] + a.r[(size_t) k])); e += x * x; }
        low.push_back(e);
    }
    const int w = want / hop; std::vector<double> sp, sl; double cp = 0, cl = 0;
    for (int i = 0; i < (int) p.size(); ++i) { cp += p[(size_t) i]; cl += low[(size_t) i]; if (i >= w) { cp -= p[(size_t) (i - w)]; cl -= low[(size_t) (i - w)]; } if (i >= w - 1) { sp.push_back(cp); sl.push_back(cl); } }
    // Só concorrem janelas com pelo menos metade do grave da janela mais grave da música.
    const double enough = .5 * *std::max_element(sl.begin(), sl.end()); double best = -1; int at = 0;
    for (size_t i = 0; i < sp.size(); ++i) if (sl[i] >= enough && sp[i] > best) { best = sp[i]; at = (int) i; }
    Audio o; o.rate = a.rate; const auto s = (std::ptrdiff_t) at * hop; o.l.assign(a.l.begin() + s, a.l.begin() + s + want); o.r.assign(a.r.begin() + s, a.r.begin() + s + want); return o;
}

// Quanto o grave (abaixo de ~120 Hz) perde quando a música vai para mono.
inline float monoLoss(const Audio& a) {
    std::array<std::array<Biquad, 2>, 2> f; double st = 0, mono = 0;
    for (auto& c : f) for (auto& b : c) { const double w = 2 * pi * 120 / a.rate, al = std::sin(w) / (2 * .7071), k = std::cos(w); b.c = Coeffs::make((1 - k) / 2, 1 - k, (1 - k) / 2, 1 + al, -2 * k, 1 - al); }
    for (int i = 0; i < a.size(); ++i) { const double l = f[0][1].tick(f[0][0].tick(a.l[(size_t) i])), r = f[1][1].tick(f[1][0].tick(a.r[(size_t) i])); st += .5 * (l * l + r * r); mono += .25 * (l + r) * (l + r); }
    return st > 1e-9 ? (float) (10 * std::log10(st / std::max(mono, 1e-12))) : 0.0f;
}
struct Controls { float loudness = -7, tone = .7f, glue = .5f, punch = .3f, width = 1, monoHz = 120, ceiling = -.3f; Curve target = styleCurve(0); };
// Medidas do trecho analisado, só para mostrar o antes e depois. Não afetam o som.
constexpr int waveBins = 240;
struct Report {
    bool valid = false; Curve after{}; std::array<float, waveBins> waveIn{}, waveOut{};
    float peakIn = -100, peakOut = -100, glueAvg = 0, punchMax = 0, monoLossAfter = 0;
};
inline float truePeakDb(const Audio& a) {
    TruePeak8 l, r; float m = 0; for (int i = 0; i < a.size(); ++i) m = std::max({m, l.tick(a.l[(size_t) i]), r.tick(a.r[(size_t) i])}); return gainToDb(m);
}
inline std::array<float, waveBins> waveform(const Audio& a) {
    std::array<float, waveBins> w{}; const double n = a.size(); for (int i = 0; i < a.size(); ++i) { auto& v = w[(size_t) std::min(waveBins - 1, (int) (i / n * waveBins))]; v = std::max({v, std::abs(a.l[(size_t) i]), std::abs(a.r[(size_t) i])}); } return w;
}
struct Solution {
    Report report;
    bool valid = false; float inputLufs = -100, outputLufs = -100, trimDb = 0, driveDb = 0, solvedLoudness = -7;
    std::array<float, numBands> eqDb{}; Curve measured{};
    float subHz = 0;                                          // 0 = versão 0.1, para projetos antigos soarem iguais
    float clipP95 = 0, limiterP95 = 0, monoLossDb = 0;        // avisos
};
inline ChainSettings settingsFor(const Solution& s, const Controls& c) {
    ChainSettings o; o.trimDb = s.trimDb; for (int b = 0; b < numBands; ++b) o.eqDb[(size_t) b] = s.eqDb[(size_t) b] * c.tone;
    o.glue = c.glue; o.punch = c.punch; o.width = c.width; o.monoHz = c.monoHz; o.ceilingDb = c.ceiling; o.subHz = s.subHz;
    o.driveDb = std::clamp(s.driveDb + c.loudness - s.solvedLoudness, -20.0f, 30.0f); return o;
}
// Mede o trecho e procura, passando pelo processamento real, o ganho que atinge o loudness pedido.
inline Solution solve(const Audio& a, const Controls& c, const std::atomic<bool>* cancel = nullptr) {
    Solution s; s.inputLufs = integrated(a); if (s.inputLufs < -60) return s;
    s.trimDb = std::clamp(-14 - s.inputLufs, -24.0f, 24.0f); s.measured = measureCurve(a); s.eqDb = fitEq(s.measured, c.target); s.solvedLoudness = c.loudness; s.subHz = 22; s.monoLossDb = monoLoss(a);
    Chain chain; chain.prepare(a.rate); auto set = settingsFor(s, c); chain.reset(set);
    Audio t = a; double glueSum = 0; int blocks = 0;
    for (int i = 0; i < t.size(); i += 512, ++blocks) { chain.processTone(t.l.data() + i, t.r.data() + i, std::min(512, t.size() - i)); glueSum += chain.glueMeter; s.report.punchMax = std::max(s.report.punchMax, chain.punchMeter); }
    s.report.glueAvg = blocks > 0 ? (float) (glueSum / blocks) : 0.0f; Audio finalMix;
    std::vector<float> clip, lim; auto p95 = [](std::vector<float>& v) { if (v.empty()) return 0.0f; auto it = v.begin() + (std::ptrdiff_t) ((v.size() - 1) * 95 / 100); std::nth_element(v.begin(), it, v.end()); return *it; };
    float finalError = 1000;
    auto run = [&](float drive) {
        set.driveDb = drive; chain.resetLoud(set); Audio o = t; clip.clear(); lim.clear();
        for (int i = 0; i < o.size(); i += 512) { lim.push_back(-gainToDb(chain.processLoud(o.l.data() + i, o.r.data() + i, std::min(512, o.size() - i)))); clip.push_back(chain.clipMeter); }
        const float l = integrated(o); if (std::abs(l - c.loudness) < finalError) { finalError = std::abs(l - c.loudness); finalMix = std::move(o); }
        return l;
    };
    float d = c.loudness + 14, lo = -20, hi = 30, bestErr = 100, bestDrive = d, bestL = -100, pd = 0, pl = 0;
    for (int i = 0; i < 8; ++i) {
        if (cancel && cancel->load()) return {};
        const float l = run(d), e = c.loudness - l;
        if (std::abs(e) < bestErr) { bestErr = std::abs(e); bestDrive = d; bestL = l; s.clipP95 = p95(clip); s.limiterP95 = p95(lim); }
        if (std::abs(e) < .05f) break;
        if (e > 0) lo = d; else hi = d;
        const float slope = i > 0 && std::abs(d - pd) > .01f ? std::clamp((l - pl) / (d - pd), .15f, 1.2f) : .8f;
        pd = d; pl = l; d += e / slope; if (d <= lo || d >= hi) d = .5f * (lo + hi);
    }
    s.driveDb = bestDrive; s.outputLufs = bestL; s.valid = true;
    auto& r = s.report; r.after = measureCurve(finalMix); r.waveIn = waveform(a); r.waveOut = waveform(finalMix); r.peakIn = truePeakDb(a); r.peakOut = truePeakDb(finalMix); r.monoLossAfter = monoLoss(finalMix); r.valid = true;
    return s;
}
// Volume em que o clipper fica perto de 3 dB. Nas músicas medidas ele cai ~1,35 dB por LU; mexer em glue, punch
// ou passar o serviço ao limiter quase não reduz o clip, só o volume reduz.
inline float gentlerLoudness(const Solution& s) { return s.clipP95 <= 3 ? s.solvedLoudness : s.solvedLoudness - (s.clipP95 - 3) / 1.35f; }
// Render completo com a latência compensada.
inline Audio render(const Audio& a, const ChainSettings& s, const std::atomic<bool>* cancel = nullptr, std::atomic<float>* progress = nullptr) {
    Chain c; c.prepare(a.rate); c.reset(s); const int lat = c.latency(), n = a.size(); Audio o; o.rate = a.rate; o.l = a.l; o.r = a.r; o.l.resize((size_t) (n + lat)); o.r.resize((size_t) (n + lat));
    for (int i = 0; i < n + lat; i += 4096) { if (cancel && cancel->load()) return {}; c.process(o.l.data() + i, o.r.data() + i, std::min(4096, n + lat - i)); if (progress) progress->store((float) i / (float) (n + lat)); }
    o.l.erase(o.l.begin(), o.l.begin() + lat); o.r.erase(o.r.begin(), o.r.begin() + lat); return o;
}
}
