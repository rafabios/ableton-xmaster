#include "AutoMaster.h"
#include <chrono>
#include <future>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <random>
using namespace xm;
static int fails = 0;
#define CHECK(c, ...) do { const bool ok_ = (c); std::printf("%s  ", ok_ ? "ok  " : "FALHA"); std::printf(__VA_ARGS__); std::printf("\n"); if (!ok_) ++fails; } while (0)
// True peak medido à parte, com 16 pontos por amostra (o dobro da resolução do limiter).
static double truePeak(const Audio& a) {
    constexpr int H = 24, P = 16; std::vector<std::array<double, 2 * H>> k(P); double m = 0;
    auto bessel = [](double x) { double s = 1, t = 1; for (int i = 1; i < 40; ++i) { t *= (x / 2 / i) * (x / 2 / i); s += t; } return s; };
    for (int p = 0; p < P; ++p) for (int i = 0; i < 2 * H; ++i) { const double t = i - H + 1 - (double) p / P, r = t / H; k[(size_t) p][(size_t) i] = (std::abs(t) < 1e-12 ? 1 : std::sin(pi * t) / (pi * t)) * bessel(8 * std::sqrt(std::max(0.0, 1 - r * r))) / bessel(8); }
    for (auto* v : {&a.l, &a.r}) for (int i = H; i + H < (int) v->size(); ++i) { if (std::max(std::abs((*v)[(size_t) i]), std::abs((*v)[(size_t) i + 1])) < .3f) continue; for (auto& q : k) { double s = 0; for (int j = 0; j < 2 * H; ++j) s += (*v)[(size_t) (i + j - H + 1)] * q[(size_t) j]; m = std::max(m, std::abs(s)); } }
    return 20 * std::log10(m);
}
// Drop sintético: kick 145 BPM, baixo rolling, hats, pad estéreo.
static Audio psy(double fs, double sec, float gain) {
    Audio a; a.rate = fs; const int n = (int) (fs * sec); a.l.resize((size_t) n); a.r.resize((size_t) n); std::mt19937 rng(7); std::uniform_real_distribution<float> u(-1, 1);
    const double beat = 60.0 / 145; double kp = 0, hp1 = 0, hp2 = 0;
    for (int i = 0; i < n; ++i) {
        const double t = i / fs, b = std::fmod(t, beat), s16 = std::fmod(t, beat / 4); const int step = (int) (b / (beat / 4));
        kp += (48 + 190 * std::exp(-b * 45)) / fs; double k = std::sin(2 * pi * kp) * std::exp(-b * 11) * .9; if (b < .0005) kp = 0;
        double bass = 0; if (step > 0) for (int h = 1; h < 12; ++h) bass += std::sin(2 * pi * 55 * h * t) / h * std::exp(-h * s16 * 12); bass *= .35 * std::min(1.0, s16 * 400);
        const float w1 = u(rng), w2 = u(rng); const double hat = step == 2 ? std::exp(-s16 * 60) * .25 : .02;
        const double n1 = (w1 - hp1) * hat, n2 = (w2 - hp2) * hat; hp1 = w1; hp2 = w2;
        double pl = 0, pr = 0; for (int h = 1; h < 8; ++h) { pl += std::sin(2 * pi * 220.7 * h * t) / h; pr += std::sin(2 * pi * 219.3 * h * t + h) / h; }
        const double sub = .05 * std::sin(2 * pi * 60 * t + 1); // lateral grave proposital
        a.l[(size_t) i] = gain * (float) (k + bass + n1 + .07 * pl + sub); a.r[(size_t) i] = gain * (float) (k + bass + n2 + .07 * pr - sub);
    }
    return a;
}
static double sideLowDb(const Audio& a) { double re = 0, im = 0; for (int i = 0; i < a.size(); ++i) { const double s = .5 * (a.l[(size_t) i] - a.r[(size_t) i]), w = 2 * pi * 60 * i / a.rate; re += s * std::cos(w); im += s * std::sin(w); } return 20 * std::log10(2 * std::hypot(re, im) / a.size() + 1e-12); }
static double curveError(const Curve& a, const Curve& b) { double m = 0, e = 0; for (int i = 2; i <= 28; ++i) m += a[(size_t) i] - b[(size_t) i]; m /= 27; for (int i = 2; i <= 28; ++i) e += std::pow(a[(size_t) i] - b[(size_t) i] - m, 2); return std::sqrt(e / 27); }
int main() {
    for (double fs : {44100.0, 48000.0, 96000.0}) { // EBU Tech 3341: seno 1 kHz a -23 dBFS nos dois canais = -23 LUFS
        Audio s; s.rate = fs; for (int i = 0; i < fs * 20; ++i) s.l.push_back((float) (std::pow(10, -23 / 20.) * std::sin(2 * pi * 1000 * i / fs))); s.r = s.l;
        const float l = integrated(s); CHECK(std::abs(l + 23) < .1f, "medidor LUFS %.0f Hz: %.2f (esperado -23)", fs, l);
    }
    { ChainSettings n; n.glue = n.punch = 0; n.monoHz = 0; Audio a; for (int i = 0; i < 96000; ++i) { double v = 0; for (double f : {41., 333., 2500., 9000., 17000.}) v += .1 * std::sin(2 * pi * f * i / 48000 + f); a.l.push_back((float) v); } a.r = a.l; auto o = render(a, n); double e = 0; for (int i = 5000; i < a.size() - 200; ++i) e = std::max(e, (double) std::abs(o.l[(size_t) i] - a.l[(size_t) i])); CHECK(e < .003, "neutro e abaixo do teto: transparente, erro max %.5f (latencia certa)", e); }
    { // casos independentes, em paralelo
        struct Result { bool ok; std::string text; }; std::vector<std::future<Result>> jobs;
        for (double fs : {44100.0, 48000.0, 96000.0}) for (float gain : {.15f, .6f}) for (float lufs : {-9.f, -6.f}) jobs.push_back(std::async(std::launch::async, [=] {
            const auto a = psy(fs, 20, gain); Controls c; c.loudness = lufs; const auto s = solve(a, c); const auto o = render(a, settingsFor(s, c)); const float l = integrated(o); const double tp = truePeak(o); char t[200];
            std::snprintf(t, sizeof t, "%.0f Hz, entrada %.1f LUFS -> %.2f LUFS (alvo %.0f), true peak %.2f dBTP", fs, s.inputLufs, l, lufs, tp); return Result{s.valid && std::abs(l - lufs) < .3f && tp <= c.ceiling + .02, t}; }));
        for (auto& j : jobs) { const auto r = j.get(); CHECK(r.ok, "%s", r.text.c_str()); }
    }
    const auto a = psy(48000, 20, .4f); Controls c; auto s = solve(a, c); auto o = render(a, settingsFor(s, c));
    std::printf("      EQ:"); for (float g : s.eqDb) std::printf(" %+.1f", g * c.tone); std::printf("  drive %+.1f dB\n", s.driveDb);
    const double before = curveError(measureCurve(a), c.target), after = curveError(measureCurve(o), c.target); CHECK(after < before, "curva: distancia do alvo %.2f -> %.2f dB", before, after);
    if (std::getenv("XM_RAW")) { if (auto* f = std::fopen(std::getenv("XM_RAW"), "wb")) { for (int i = 0; i < o.size(); ++i) { float v[2]{o.l[(size_t) i], o.r[(size_t) i]}; std::fwrite(v, 4, 2, f); } std::fclose(f); } }
    const double lift = s.outputLufs - s.inputLufs; CHECK(sideLowDb(o) < sideLowDb(a) + lift - 15, "grave lateral em 60 Hz: %.1f -> %.1f dB (volume subiu %.1f)", sideLowDb(a), sideLowDb(o), lift);
    { // referência = a própria música: não pode mexer no EQ
        Controls r; r.target = measureCurve(a); const auto q = solve(a, r); float m = 0; for (float g : q.eqDb) m = std::max(m, std::abs(g)); CHECK(m < .05f, "referencia igual a musica: EQ max %.3f dB", m); }
    { Chain ch; ch.prepare(48000); ch.reset(settingsFor(s, c)); Audio x = a; double g = 0; int n = 0; float mx = 0; for (int i = 0; i + 480 <= x.size(); i += 480) { ch.process(&x.l[(size_t) i], &x.r[(size_t) i], 480); g += ch.glueMeter; ++n; mx = std::max(mx, ch.limiterMeter); }
      CHECK(g / n > .3 && g / n < 4, "glue medio %.2f dB, limiter max %.2f dB", g / n, mx);
      double d = 0; for (int i = 0; i < x.size() - ch.latency(); ++i) d = std::max(d, (double) std::abs(x.l[(size_t) (i + ch.latency())] - o.l[(size_t) i])); CHECK(d < 1e-3, "bloco 480 igual a bloco 4096: dif %.6f", d); }
    { Chain ch; ch.prepare(48000); ch.reset(settingsFor(s, c)); Audio x = a; float mx = 0, nan = 0; std::mt19937 r(1); for (int i = 0; i + 64 <= x.size() / 4; i += 64) { auto q = settingsFor(s, c); q.monoHz = (float) (r() % 200); q.width = (float) (r() % 150) / 100; q.driveDb = (float) (r() % 30); for (auto& e : q.eqDb) e = (float) (r() % 10) - 5; ch.set(q); ch.process(&x.l[(size_t) i], &x.r[(size_t) i], 64); for (int j = 0; j < 64; ++j) { const float v = x.l[(size_t) (i + j)]; mx = std::max(mx, std::abs(v)); if (!(v == v)) nan = 1; } }
      CHECK(!nan && mx <= 1, "controles mexendo sem parar: pico %.3f, sem NaN", mx); }
    { // break com lead agudo mais alto que o drop: a escolha tem que cair no drop
        const auto drop = psy(48000, 60, .3f); Audio x = drop; for (int i = 0; i < 48000 * 30; ++i) x.l[(size_t) i] = x.r[(size_t) i] = (float) (.12 * std::sin(2 * pi * 1500 * i / 48000.0));
        Audio brk; brk.l.assign(x.l.begin(), x.l.begin() + 48000 * 20); brk.r = brk.l; const auto d = loudestSection(x); const float missing = measureCurve(loudestSection(drop))[3] - measureCurve(d)[3];
        CHECK(integrated(brk) > integrated(drop) && missing < 3.5f, "break a %.1f LUFS, drop a %.1f: o trecho escolhido mantem o kick (perde %.1f dB)", integrated(brk), integrated(drop), missing); }
    { // corte subsônico: tira 8 Hz e preserva 50 Hz
        ChainSettings n; n.glue = n.punch = 0; n.monoHz = 0; n.subHz = 22; double lv[2]; int k = 0;
        for (double f : {8., 50.}) { Audio x; for (int i = 0; i < 96000; ++i) x.l.push_back((float) (.3 * std::sin(2 * pi * f * i / 48000))); x.r = x.l; const auto y = render(x, n); double e = 0; for (int i = 48000; i < 90000; ++i) e += y.l[(size_t) i] * y.l[(size_t) i]; lv[k++] = 10 * std::log10(e / 42000 / .045); }
        CHECK(lv[0] < -16 && std::abs(lv[1]) < .3, "corte subsonico: 8 Hz %.1f dB, 50 Hz %.2f dB", lv[0], lv[1]); }
    { auto w = psy(48000, 20, .4f); CHECK(solve(w, c).monoLossDb < .5f, "grave quase mono nao gera aviso"); for (int i = 0; i < w.size(); ++i) w.r[(size_t) i] *= .1f; const float m = solve(w, c).monoLossDb; CHECK(m > 1, "grave estereo gera aviso: %.1f dB", m); }
    { Controls q; q.loudness = -6; const auto hard = solve(a, q); if (hard.clipP95 > 3) { q.loudness = gentlerLoudness(hard); const auto g = solve(a, q); CHECK(g.clipP95 < hard.clipP95, "volume sugerido alivia o clipper: %.1f -> %.1f dB", hard.clipP95, g.clipP95); } }
    { const auto& r = s.report; CHECK(r.valid && std::abs(r.peakOut - truePeak(o)) < .15 && r.peakOut <= -.25f, "relatorio: true peak %.2f dBTP (medido a parte %.2f)", r.peakOut, truePeak(o));
      const auto m = measureCurve(o); double e = 0; for (int i = 3; i < 28; ++i) e = std::max(e, (double) std::abs(m[(size_t) i] - r.after[(size_t) i])); CHECK(e < 1, "relatorio: espectro depois confere com o render (dif %.2f dB)", e);
      const auto w = waveform(a); CHECK(w == r.waveIn && *std::max_element(r.waveOut.begin(), r.waveOut.end()) <= 1, "relatorio: forma de onda"); CHECK(r.monoLossAfter < .5f, "relatorio: grave depois em mono perde %.2f dB", r.monoLossAfter); }
    { // estilos: ordem fixa (projetos salvos), valores nos limites dos controles, volume atingido e curva mais perto do alvo
        const char* names[]{"Psy full-on", "Psy progressive", "Dark / forest", "Referência", "Hi-tech / psycore", "Techno", "Melodic house / techno", "House / tech house", "EDM / big room", "Trance", "Drum and bass", "Dubstep / bass"}; bool order = numStyles >= 12; for (int i = 0; i < 12; ++i) order = order && std::string(names[i]) == styles[(size_t) i].name; CHECK(order, "ordem dos estilos preservada");
        std::vector<std::future<std::string>> jobs; for (int k = 0; k < numStyles; ++k) if (k != referenceStyle) jobs.push_back(std::async(std::launch::async, [&a, k]() -> std::string { const auto& i = styles[(size_t) k]; Controls q; q.loudness = i.loudness; q.glue = i.glue / 100; q.punch = i.punch / 100; q.monoHz = i.monoHz; q.target = styleCurve(k); const auto r = solve(a, q);
            const bool ok = r.valid && std::abs(r.outputLufs - i.loudness) < .1f && r.report.peakOut <= -.25f && curveError(r.report.after, q.target) < curveError(r.measured, q.target) && i.loudness >= -8 && i.loudness <= -6 && i.monoHz <= 250; char t[160]; std::snprintf(t, sizeof t, "%c%s: %.2f LUFS, pico %.2f dBTP, distancia do alvo %.2f -> %.2f dB", ok ? '+' : '-', i.name, r.outputLufs, r.report.peakOut, curveError(r.measured, q.target), curveError(r.report.after, q.target)); return t; }));
        for (auto& j : jobs) { const auto t = j.get(); CHECK(t[0] == '+', "%s", t.c_str() + 1); } }
    { Audio z; z.l.assign(48000, 0); z.r = z.l; CHECK(!solve(z, c).valid, "silencio nao gera master"); }
    std::printf("%d falhas\n", fails); return fails != 0;
}
