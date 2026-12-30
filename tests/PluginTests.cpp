#include "Editor.h"
#include <cstdio>
#include <random>
using namespace juce;
static int fails = 0;
static void check(bool ok, const String& t) { std::printf("%s  %s\n", ok ? "ok  " : "FALHA", t.toRawUTF8()); std::fflush(stdout); if (!ok) ++fails; }
// Mix de teste: kick, baixo e ruído, com volume baixo.
static AudioBuffer<float> mix(double fs, double sec) {
    AudioBuffer<float> b(2, (int) (fs * sec)); std::mt19937 rng(3); std::uniform_real_distribution<float> u(-1, 1); const double beat = 60 / 145.0;
    for (int i = 0; i < b.getNumSamples(); ++i) { const double t = i / fs, k = std::fmod(t, beat), s = std::fmod(t, beat / 4); const float m = (float) (.35 * std::sin(2 * xm::pi * (50 * k + 4 * (1 - std::exp(-k * 45)))) * std::exp(-k * 10) + .12 * std::sin(2 * xm::pi * 55 * t) * std::exp(-s * 8) + .05 * std::sin(2 * xm::pi * 880 * t)); b.setSample(0, i, m + .02f * u(rng)); b.setSample(1, i, m + .02f * u(rng)); }
    return b;
}
template <typename F> static bool waitFor(F f, int ms = 60000) { const auto end = Time::getMillisecondCounter() + (uint32) ms; while (Time::getMillisecondCounter() < end) { if (f()) return true; Thread::sleep(20); } return false; }
static AudioBuffer<float> run(MasterProcessor& p, const AudioBuffer<float>& in, int block) { AudioBuffer<float> o(in); MidiBuffer m; for (int i = 0; i < o.getNumSamples(); i += block) { AudioBuffer<float> v(o.getArrayOfWritePointers(), 2, i, jmin(block, o.getNumSamples() - i)); p.processBlock(v, m); } return o; }
static float lufs(const AudioBuffer<float>& b, double fs, int skip = 0) { xm::LoudnessMeter m; m.prepare(fs); m.process(b.getReadPointer(0, skip), b.getReadPointer(1, skip), b.getNumSamples() - skip); return m.integratedLufs(); }
static void shot(MasterProcessor& p, const File& f, int mode = -1, float scale = 1) {
    p.uiScale = scale; std::unique_ptr<AudioProcessorEditor> e(p.createEditor()); if (mode >= 0) dynamic_cast<MasterEditor*>(e.get())->view.showGraph((GraphView::Mode) mode); for (int i = 0; i < 12; ++i) MessageManager::getInstance()->runDispatchLoopUntil(30);
    auto img = e->createComponentSnapshot(e->getLocalBounds()); f.deleteFile(); FileOutputStream o(f); PNGImageFormat().writeImageToStream(img, o); check(std::abs(img.getWidth() - MasterView::width * scale) < 2 && f.getSize() > 5000, "interface desenhada: " + f.getFileName());
}
int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI gui; const double fs = 48000; const auto dir = argc > 1 ? File(String(argv[1])) : File::getSpecialLocation(File::tempDirectory).getChildFile("xmaster-test"); dir.createDirectory();
    const auto song = mix(fs, 22); MemoryBlock state; float masterLufs = 0;
    {
        MasterProcessor p; p.setRateAndBufferSizeDetails(fs, 512); p.prepareToPlay(fs, 512); const int lat = p.getLatencySamples(); check(lat > 0, "latencia informada: " + String(lat));
        auto o = run(p, song, 512); float d = 0; for (int i = 0; i < song.getNumSamples() - lat; ++i) d = jmax(d, std::abs(o.getSample(0, i + lat) - song.getSample(0, i))); check(d == 0, "antes de masterizar o audio passa intacto");
        shot(p, dir.getChildFile("0-inicio.png")); check(p.steps().empty(), "sem master, sem lista do que foi feito"); p.startMaster(); AudioBuffer<float> silence(2, 48000); silence.clear(); run(p, silence, 512); check(p.captureProgress() == 0, "silencio nao conta na escuta");
        run(p, song, 512); check(waitFor([&] { return p.stage() == MasterProcessor::Stage::idle; }) && p.solution().valid, "master automatico concluido");
        run(p, song, 512); o = run(p, song, 512); masterLufs = lufs(o, fs); check(std::abs(masterLufs + 7) < .4f, "saida em " + String(masterLufs, 2) + " LUFS (alvo -7), entrada " + String(lufs(song, fs), 2)); check(o.getMagnitude(0, o.getNumSamples()) <= xm::dbToGain(-.3f), "pico abaixo do teto");
        p.matchVolume = true; run(p, song, 512); const float matched = lufs(run(p, song, 512), fs); p.listenOriginal = true; run(p, silence, 512); const float orig = lufs(run(p, song, 512), fs); check(std::abs(matched - orig) < .5f, "comparacao no mesmo volume: master " + String(matched, 2) + ", original " + String(orig, 2));
        p.setNonRealtime(true); run(p, silence, 512); const float bounce = lufs(run(p, song, 512), fs); check(std::abs(bounce - masterLufs) < .3f, "export da DAW ignora os botoes de comparacao: " + String(bounce, 2)); p.setNonRealtime(false); p.listenOriginal = p.matchVolume = false;
        const float before = p.solution().driveDb; auto* l = p.params.getParameter("loudness"); l->setValueNotifyingHost(l->convertTo0to1(-10)); check(waitFor([&] { return p.solution().solvedLoudness < -9.9f; }), "mudar o volume recalcula"); check(p.solution().driveDb < before, "ganho menor para alvo menor");
        run(p, song, 512); const float ten = lufs(run(p, song, 512), fs); check(std::abs(ten + 10) < .4f, "novo alvo atingido: " + String(ten, 2)); masterLufs = ten; p.getStateInformation(state); shot(p, dir.getChildFile("vst3.png")); shot(p, dir.getChildFile("pequeno.png"), 1, .7f); check(p.steps().size() == 9 && p.steps()[6].text.contains(xui::num(p.solution().outputLufs)), "lista do que foi feito com os valores medidos");
        for (double r : {44100.0, 96000.0}) for (int b : {1, 33, 2048}) { p.setRateAndBufferSizeDetails(r, b); p.prepareToPlay(r, b); AudioBuffer<float> x(2, 4096); x.clear(); run(p, x, b); } check(true, "troca de sample rate e bloco");
    }
    {
        MasterProcessor p; p.setStateInformation(state.getData(), (int) state.getSize()); p.setRateAndBufferSizeDetails(fs, 256); p.prepareToPlay(fs, 256); run(p, song, 256); const float l = lufs(run(p, song, 256), fs); check(std::abs(l - masterLufs) < .1f, "projeto reaberto soa igual: " + String(l, 2)); { auto xml = AudioProcessor::getXmlFromBinary(state.getData(), (int) state.getSize()); auto* an = xml->getChildByName("Analysis"); an->removeAttribute("sub"); an->removeAttribute("clip"); an->removeAttribute("mono"); MemoryBlock old; AudioProcessor::copyXmlToBinary(*xml, old); MasterProcessor q; q.setStateInformation(old.getData(), (int) old.getSize()); check(q.solution().valid && q.solution().subHz == 0 && q.steps().size() == 8, "projeto salvo na 0.1 abre com o som da 0.1"); check(p.solution().subHz > 0, "projeto novo guarda o corte subsonico"); }
        check(p.solution().report.valid && p.solution().report.waveIn[5] > 0 && p.steps().size() == 9, "projeto reaberto mantem o antes e depois");
        const char junk[] = "lixo"; p.setStateInformation(junk, 4); check(p.solution().valid, "estado invalido ignorado");
    }
    {
        const auto in = dir.getChildFile("entrada.wav"), out = dir.getChildFile("saida.wav"); in.deleteFile(); out.deleteFile(); { WavAudioFormat w; std::unique_ptr<OutputStream> s = in.createOutputStream(); auto wr = w.createWriterFor(s, AudioFormatWriterOptions{}.withSampleRate(44100).withNumChannels(2).withBitsPerSample(24)); const auto a = mix(44100, 30); wr->writeFromAudioSampleBuffer(a, 0, a.getNumSamples()); }
        MasterProcessor p; p.fileMode = true; p.setRateAndBufferSizeDetails(fs, 512); p.prepareToPlay(fs, 512); p.loadSong(in); check(waitFor([&] { return p.songReady(); }), "abre WAV"); p.startMaster(); check(waitFor([&] { return p.stage() == MasterProcessor::Stage::idle && p.solution().valid; }), "masteriza arquivo");
        p.playing = true; AudioBuffer<float> x(2, 48000 * 10); x.clear(); const auto heard = run(p, x, 512); check(std::abs(lufs(heard, fs, 9600) + 7) < .6f, "previa toca o master: " + String(lufs(heard, fs, 9600), 2)); shot(p, dir.getChildFile("app.png")); shot(p, dir.getChildFile("onda.png"), 2); shot(p, dir.getChildFile("vivo.png"), 0); p.playing = false;
        p.exportSong(out); check(waitFor([&] { return out.existsAsFile() && !p.busy(); }), "exporta WAV"); AudioFormatManager m; m.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r(m.createReaderFor(out)); check(r && r->sampleRate == 44100 && r->bitsPerSample == 24 && r->lengthInSamples == 44100 * 30, "WAV 24 bits, mesma duracao e sample rate"); if (r) { AudioBuffer<float> b(2, (int) r->lengthInSamples); r->read(&b, 0, b.getNumSamples(), 0, true, true); const float l = lufs(b, 44100); check(std::abs(l + 7) < .4f, "arquivo exportado em " + String(l, 2) + " LUFS"); }
        if (argc > 2) { p.loadSong(File(String(argv[2]))); Thread::sleep(200); waitFor([&] { return p.songReady() && !p.busy() && p.message().contains("pronto"); }); p.startMaster(); waitFor([&] { return p.stage() == MasterProcessor::Stage::idle && p.solution().valid; }); shot(p, dir.getChildFile("real-tom.png"), 1); shot(p, dir.getChildFile("real-onda.png"), 2); for (auto& x : p.steps()) std::printf("      %s | %s | %s\n", x.name.toRawUTF8(), x.value.toRawUTF8(), x.text.toRawUTF8()); for (auto& x : p.warnings()) std::printf("      ! %s\n", x.toRawUTF8()); }
        p.loadReference(in); check(waitFor([&] { return p.hasReference(); }), "carrega referencia"); MessageManager::getInstance()->runDispatchLoopUntil(200); check((int) p.params.getRawParameterValue("style")->load() == 3, "estilo muda para Referencia"); p.loadSong(dir.getChildFile("naoexiste.wav")); check(waitFor([&] { return p.message().contains("abrir"); }), "arquivo invalido avisa");
    }
    {
        MasterProcessor p; std::unique_ptr<AudioProcessorEditor> e(p.createEditor()); auto& v = dynamic_cast<MasterEditor*>(e.get())->view; auto is = [&p](const char* id, float x) { return std::abs(p.params.getRawParameterValue(id)->load() - x) < .05f; }; auto style = [&p] { return (int) p.params.getRawParameterValue("style")->load(); };
        v.chooseStyle(10); check(style() == 10 && is("loudness", xm::styles[10].loudness) && is("glue", xm::styles[10].glue) && is("punch", xm::styles[10].punch), "escolher Drum and bass ajusta volume, glue e punch");
        auto* g = p.params.getParameter("glue"); g->setValueNotifyingHost(g->convertTo0to1(80)); v.chooseStyle(xm::referenceStyle); check(style() == 3 && is("loudness", xm::styles[10].loudness), "Referencia nao mexe nos controles");
        v.chooseStyle(6); check(is("glue", 80) && is("loudness", xm::styles[6].loudness) && is("mono", xm::styles[6].monoHz), "controle ajustado a mao fica como esta"); for (int i = 0; i < xm::numStyles; ++i) if (i != xm::referenceStyle) v.chooseStyle(i); v.chooseStyle(0); check(is("loudness", -7) && is("punch", 30) && is("mono", 120), "voltar ao full-on volta aos valores dele");
        v.chooseStyle(8); MemoryBlock m; p.getStateInformation(m); MasterProcessor q; q.setStateInformation(m.getData(), (int) m.getSize()); check((int) q.params.getRawParameterValue("style")->load() == 8, "projeto salvo reabre no mesmo estilo"); shot(q, dir.getChildFile("edm.png"));
    }
    std::printf("%d falhas\n", fails); return fails != 0;
}
