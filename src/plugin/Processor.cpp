#include "Processor.h"
#include "Editor.h"
using namespace juce;

static StringArray styleNames() { StringArray n; for (auto& s : xm::styles) n.add(T8(s.name)); return n; }
static AudioProcessorValueTreeState::ParameterLayout layout() {
    AudioProcessorValueTreeState::ParameterLayout l;
    auto add = [&l](const char* id, const char* name, float lo, float hi, float step, float def, const char* unit) {
        l.add(std::make_unique<AudioParameterFloat>(ParameterID(id, 1), T8(name), NormalisableRange<float>(lo, hi, step), def, AudioParameterFloatAttributes().withLabel(T8(unit))));
    };
    l.add(std::make_unique<AudioParameterChoice>(ParameterID("style", 1), "Estilo", styleNames(), 0));
    add("loudness", "Volume", -14, -5, .1f, -7, "LUFS"); add("tone", "Tom", 0, 100, 1, 70, "%"); add("glue", "Glue", 0, 100, 1, 50, "%"); add("punch", "Punch", 0, 100, 1, 30, "%");
    add("width", "Largura", 0, 150, 1, 100, "%"); add("mono", "Grave mono", 0, 250, 1, 120, "Hz"); add("ceiling", "Teto", -2, -.1f, .1f, -.3f, "dBTP");
    return l;
}
static const std::array<const char*, 8> ids{"style", "loudness", "tone", "glue", "punch", "width", "mono", "ceiling"};

MasterProcessor::MasterProcessor() : AudioProcessor(BusesProperties().withInput("Input", AudioChannelSet::stereo(), true).withOutput("Output", AudioChannelSet::stereo(), true)),
    Thread("XMaster analise"), params(*this, nullptr, "XMaster", layout()) {
    for (size_t i = 0; i < ids.size(); ++i) { raw[i] = params.getRawParameterValue(ids[i]); params.addParameterListener(ids[i], this); }
    xm::Fir4x::get(); xm::TruePeak8::table();
    startThread(Thread::Priority::low);
}
MasterProcessor::~MasterProcessor() { cancelWork = true; for (auto* id : ids) params.removeParameterListener(id, this); stopThread(10000); cancelPendingUpdate(); }

xm::Controls MasterProcessor::controls() const {
    xm::Controls c; const int style = (int) raw[0]->load();
    { const SpinLock::ScopedLockType g(solutionLock); c.target = style == xm::referenceStyle && referenceSet ? reference : xm::styleCurve(style == xm::referenceStyle ? 0 : style); }
    c.loudness = *raw[1]; c.tone = *raw[2] / 100; c.glue = *raw[3] / 100; c.punch = *raw[4] / 100; c.width = *raw[5] / 100; c.monoHz = *raw[6]; c.ceiling = *raw[7]; return c;
}
void MasterProcessor::prepareToPlay(double rate, int block) {
    if (currentStage == Stage::listening) currentStage = Stage::idle;
    deviceRate = rate; chain.prepare(rate); setLatencySamples(chain.latency()); for (auto& d : dry) d.prepare(chain.latency()); for (auto& t : tp) t.reset();
    meter.prepare(rate); dryBuffer.setSize(2, jmax(block, 16)); mixStep = (float) (1 / (rate * .02)); maxPeak = 0;
    if (currentStage == Stage::idle) { captureTarget = (int) (rate * captureSeconds); capL.assign((size_t) captureTarget, 0); capR = capL; captureRate = rate; capturePos = 0; }
    { const SpinLock::ScopedLockType g(solutionLock); active = current; }
    if (active.valid) chain.reset(xm::settingsFor(active, controls()));
    wetMix = active.valid ? 1.0f : 0.0f; notify();
}
void MasterProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer&) {
    ScopedNoDenormals noDenormals; const int total = buffer.getNumSamples(); if (buffer.getNumChannels() < 2 || total == 0) return;
    if (fileMode) {
        buffer.clear(); const SpinLock::ScopedTryLockType g(playLock);
        if (g.isLocked() && playback) {
            const int len = playback->size(); const double s = seekTo.exchange(-1); if (s >= 0) playPos = (int) (s * len);
            if (playing) { const int p = playPos, n = jlimit(0, total, len - p); if (n > 0) { buffer.copyFrom(0, 0, playback->l.data() + p, n); buffer.copyFrom(1, 0, playback->r.data() + p, n); } playPos = p + n; if (p + n >= len) { playing = false; playPos = 0; } }
        }
    }
    { const SpinLock::ScopedTryLockType g(solutionLock); if (g.isLocked()) active = current; }
    // Ouvindo o drop: ignora silêncio para não gastar os 20 s antes do play.
    if (currentStage == Stage::listening && !isNonRealtime() && jmax(buffer.getMagnitude(0, 0, total), buffer.getMagnitude(1, 0, total)) > .001f) {
        const int p = capturePos, n = jmin(total, captureTarget - p); std::copy_n(buffer.getReadPointer(0), n, capL.data() + p); std::copy_n(buffer.getReadPointer(1), n, capR.data() + p); capturePos = p + n;
        if (p + n >= captureTarget) { wantAnalyse = true; auto expected = Stage::listening; currentStage.compare_exchange_strong(expected, Stage::analysing); }
    }
    const int style = (int) raw[0]->load(); ignoreUnused(style);
    xm::ChainSettings set;
    if (active.valid) { xm::Controls c; c.loudness = *raw[1]; c.tone = *raw[2] / 100; c.glue = *raw[3] / 100; c.punch = *raw[4] / 100; c.width = *raw[5] / 100; c.monoHz = *raw[6]; c.ceiling = *raw[7]; set = xm::settingsFor(active, c); chain.set(set); }
    const bool audition = !isNonRealtime(); const float wetTarget = active.valid && !(audition && listenOriginal) ? 1.0f : 0.0f;
    // Mesmo volume: abaixa o mais alto dos dois, para o original nunca estourar.
    const float diff = active.valid && audition && matchVolume ? active.outputLufs + (raw[1]->load() - active.solvedLoudness) - active.inputLufs : 0.0f;
    const float wetG = xm::dbToGain(-jmax(0.0f, diff)), dryG = xm::dbToGain(jmin(0.0f, diff));
    for (int at = 0; at < total;) {
        const int n = jmin(total - at, dryBuffer.getNumSamples()); float* w[2]{buffer.getWritePointer(0, at), buffer.getWritePointer(1, at)};
        for (int c = 0; c < 2; ++c) { auto* d = dryBuffer.getWritePointer(c); for (int i = 0; i < n; ++i) { if (!std::isfinite(w[c][i])) w[c][i] = 0; d[i] = dry[(size_t) c].tick(w[c][i]); } }
        if (active.valid) { chain.process(w[0], w[1], n); meters.glue = chain.glueMeter; meters.clip = chain.clipMeter; meters.limiter = chain.limiterMeter; }
        const float *dl = dryBuffer.getReadPointer(0), *dr = dryBuffer.getReadPointer(1);
        for (int i = 0; i < n; ++i) {
            wetMix += jlimit(-mixStep, mixStep, wetTarget - wetMix); wetGain += (wetG - wetGain) * mixStep * 4; dryGain += (dryG - dryGain) * mixStep * 4; const float a = active.valid ? wetMix : 0;
            const float in = .5f * (dl[i] + dr[i]);
            w[0][i] = w[0][i] * wetGain * a + dl[i] * dryGain * (1 - a); w[1][i] = w[1][i] * wetGain * a + dr[i] * dryGain * (1 - a);
            scopeIn[(size_t) scopeWrite].store(in, std::memory_order_relaxed); scopeOut[(size_t) scopeWrite].store(.5f * (w[0][i] + w[1][i]), std::memory_order_relaxed); scopeWrite = (scopeWrite + 1) % scopeSize;
            maxPeak = jmax(maxPeak, tp[0].tick(w[0][i]), tp[1].tick(w[1][i]));
        }
        if (resetMeters.exchange(false)) { meter.reset(); maxPeak = 0; }
        meter.process(w[0], w[1], n); at += n;
    }
    for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.clear(c, 0, total);
    scopePos = scopeWrite; meters.shortTerm = meter.shortTermLufs(); meters.integrated = meter.integratedLufs(); meters.truePeak = xm::gainToDb(maxPeak);
}
void MasterProcessor::startMaster() {
    if (currentStage != Stage::idle) return;
    if (fileMode) { if (songLoaded) { currentStage = Stage::analysing; wantAnalyse = true; notify(); } return; }
    if (captureTarget <= 0) return;
    capturePos = 0; say({}); currentStage = Stage::listening;
}
void MasterProcessor::cancelMaster() { auto expected = Stage::listening; currentStage.compare_exchange_strong(expected, Stage::idle); }
void MasterProcessor::loadSong(const File& f) { { const ScopedLock g(jobLock); songJob = f; } notify(); }
void MasterProcessor::exportSong(const File& f) { { const ScopedLock g(jobLock); exportJob = f; } notify(); }
void MasterProcessor::loadReference(const File& f) { { const ScopedLock g(jobLock); referenceJob = f; } notify(); }

void MasterProcessor::run() {
    while (!threadShouldExit()) {
        wait(60); if (threadShouldExit()) return;
        File a, b, c; { const ScopedLock g(jobLock); std::swap(a, songJob); std::swap(b, referenceJob); std::swap(c, exportJob); }
        working = a != File() || b != File() || c != File() || wantAnalyse || (dirty && material.size() > 0);
        if (a != File()) doLoadSong(a);
        if (b != File()) doReference(b);
        if (fileMode) refreshPlayback();
        if (wantAnalyse.exchange(false)) { if (!fileMode) { material.l = capL; material.r = capR; material.rate = captureRate; } dirty = false; analyse(); currentStage = Stage::idle; }
        // Mexeu num controle: refaz a busca para o volume continuar no alvo.
        else if (dirty && Time::getMillisecondCounter() - changedAt > 200) { dirty = false; if (material.size() > 0 && solution().valid) analyse(); }
        if (c != File()) { if (dirty.exchange(false) && solution().valid) analyse(); doExport(c); }
        working = false;
    }
}
void MasterProcessor::analyse() {
    const auto c = controls(); auto s = xm::solve(material, c, &cancelWork); if (cancelWork) return;
    if (!s.valid) { say(T8("O trecho está em silêncio. Toque o drop e tente de novo.")); return; }
    { const SpinLock::ScopedLockType g(solutionLock); current = s; } resetMeters = true;
    if (std::abs(s.outputLufs - c.loudness) > .3f) say(T8("Este mix chega no máximo a ") + xui::num(s.outputLufs) + T8(" LUFS com estes ajustes."));
    else say(T8("Master pronto: de ") + xui::num(s.inputLufs) + " para " + xui::num(s.outputLufs) + T8(" LUFS no trecho analisado."));
}
bool MasterProcessor::decode(const File& f, xm::Audio& out, String& error) {
    AudioFormatManager m; m.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r(m.createReaderFor(f));
    if (!r || r->lengthInSamples <= 0 || r->numChannels == 0) { error = T8("Não consegui abrir ") + f.getFileName(); return false; }
    if ((double) r->lengthInSamples / r->sampleRate > 1800) { error = T8("Arquivo com mais de 30 minutos."); return false; }
    const int n = (int) r->lengthInSamples; AudioBuffer<float> b(2, n); b.clear();
    if (!r->read(&b, 0, n, 0, true, true)) { error = T8("Erro ao ler ") + f.getFileName(); return false; }
    if (r->numChannels == 1) b.copyFrom(1, 0, b, 0, 0, n);
    out.rate = r->sampleRate; out.l.assign(b.getReadPointer(0), b.getReadPointer(0) + n); out.r.assign(b.getReadPointer(1), b.getReadPointer(1) + n);
    for (auto* v : {&out.l, &out.r}) for (float& x : *v) if (!std::isfinite(x)) x = 0;
    return true;
}
void MasterProcessor::doLoadSong(const File& f) {
    say(T8("Abrindo ") + f.getFileName() + "..."); String e; xm::Audio a; playing = false; if (!decode(f, a, e)) { say(e); return; }
    songLoaded = false; song = std::move(a); material = xm::loudestSection(song, captureSeconds); dirty = false;
    { const SpinLock::ScopedLockType g(solutionLock); current = {}; }
    std::shared_ptr<xm::Audio> old; { const SpinLock::ScopedLockType g(playLock); old.swap(playback); playPos = 0; playLength = 0; }
    refreshPlayback(); songLoaded = true; say(f.getFileName() + T8(": pronto para masterizar."));
}
void MasterProcessor::refreshPlayback() { // cópia na taxa da placa de som, só para ouvir
    const double rate = deviceRate; if (rate <= 0 || song.size() == 0 || (playback && playback->rate == rate)) return;
    auto p = std::make_shared<xm::Audio>(); 
    if (song.rate == rate) *p = song;
    else {
        const double ratio = song.rate / rate; const int n = (int) (song.size() / ratio); p->l.resize((size_t) n); p->r.resize((size_t) n);
        auto pad = [&](const std::vector<float>& in, std::vector<float>& out) { auto x = in; x.resize(in.size() + 512, 0.0f); WindowedSincInterpolator w; const int lat = (int) std::lround(w.getBaseLatency() / ratio); std::vector<float> y(out.size() + (size_t) lat); w.process(ratio, x.data(), y.data(), jmin((int) y.size(), (int) ((double) (x.size() - 300) / ratio))); std::copy(y.begin() + lat, y.end(), out.begin()); };
        pad(song.l, p->l); pad(song.r, p->r);
    }
    p->rate = rate; const double pos = songPosition(); { const SpinLock::ScopedLockType g(playLock); std::swap(p, playback); playLength = playback->size(); playPos = (int) (pos * playback->size()); }
}
void MasterProcessor::doReference(const File& f) {
    say(T8("Analisando a referência...")); String e; xm::Audio a; if (!decode(f, a, e)) { say(e); return; }
    a = xm::loudestSection(a, captureSeconds); const float l = xm::integrated(a); if (l < -60) { say(T8("A referência está em silêncio.")); return; }
    const auto c = xm::measureCurve(a); { const SpinLock::ScopedLockType g(solutionLock); reference = c; } referenceSet = true;
    say(T8("Referência: ") + f.getFileName() + ", drop em " + xui::num(l) + " LUFS.");
    triggerAsyncUpdate();
    dirty = true; changedAt = Time::getMillisecondCounter();
}
void MasterProcessor::doExport(const File& f) {
    const auto s = solution(); if (!songLoaded || !s.valid) { say(T8("Masterize antes de exportar.")); return; }
    say(T8("Exportando...")); progress = 0; auto o = xm::render(song, xm::settingsFor(s, controls()), &cancelWork, &progress); if (cancelWork) return;
    const float lufs = xm::integrated(o); float* ch[2]{o.l.data(), o.r.data()}; Random rng; // dither TPDF de 24 bits
    for (auto* c : ch) for (int i = 0; i < o.size(); ++i) c[i] = jlimit(-1.0f, 1.0f, c[i] + (rng.nextFloat() - rng.nextFloat()) / 8388608.0f);
    TemporaryFile temp(f); bool ok = false;
    {
        WavAudioFormat wav; std::unique_ptr<OutputStream> out = temp.getFile().createOutputStream();
        if (out) if (auto w = wav.createWriterFor(out, AudioFormatWriterOptions{}.withSampleRate(o.rate).withNumChannels(2).withBitsPerSample(24))) ok = w->writeFromFloatArrays(ch, 2, o.size()) && w->flush();
    }
    ok = ok && temp.overwriteTargetFileWithTemporary(); progress = 0;
    say(ok ? T8("Exportado: ") + f.getFileName() + ", " + xui::num(lufs) + T8(" LUFS na música inteira.") : T8("Não consegui gravar ") + f.getFullPathName());
}
static const std::array<const char*, 4> regions{"grave", "médio-grave", "médio", "agudo"}; // duas bandas por região
StringArray MasterProcessor::warnings() const {
    using xui::num; const auto s = solution(); StringArray w; if (!s.valid) return w;
    if (s.clipP95 > 3) w.add(T8("Clipper alto. Perto de ") + num(xm::gentlerLoudness(s)) + T8(" LUFS ele cai para 3 dB."));
    if (s.monoLossDb > 1) w.add(T8("Grave estéreo no mix: perdia ") + num(s.monoLossDb) + T8(" dB em mono."));
    StringArray more, less;
    for (size_t r = 0; r < regions.size(); ++r) { const float x = s.eqDb[r * 2], y = s.eqDb[r * 2 + 1]; if (jmax(std::abs(x), std::abs(y)) > 4.7f && std::abs(x + y) > 2) (x + y > 0 ? more : less).add(T8(regions[r])); }
    StringArray eq; if (!more.isEmpty()) eq.add("falta " + xui::list(more)); if (!less.isEmpty()) eq.add("sobra " + xui::list(less));
    if (!eq.isEmpty()) w.add("EQ no limite. No mix, " + eq.joinIntoString("; ") + ".");
    return w;
}
std::vector<MasterProcessor::Step> MasterProcessor::steps() const {
    using xui::num; const auto s = solution(); if (!s.valid) return {}; const auto c = controls(); const auto& r = s.report; std::vector<Step> v;
    if (s.subHz > 0) v.push_back({T8("Corte subsônico"), num(s.subHz, 0) + " Hz", T8("Tira o que não se ouve e só gasta volume.")});
    StringArray up, down; float hi = 0, lo = 0;
    for (size_t k = 0; k < regions.size(); ++k) { const float a = s.eqDb[k * 2] * c.tone, b = s.eqDb[k * 2 + 1] * c.tone, m = (a + b) / 2; hi = jmax(hi, a, b); lo = jmin(lo, a, b); if (m > .7f) up.add(T8(regions[k])); if (m < -.7f) down.add(T8(regions[k])); }
    StringArray t; if (!up.isEmpty()) t.add("Subiu " + xui::list(up)); if (!down.isEmpty()) t.add((t.isEmpty() ? "Baixou " : "baixou ") + xui::list(down));
    v.push_back({"EQ", num(lo, 1, true) + " / " + num(hi, 1, true) + " dB", t.isEmpty() ? T8("O mix já estava perto da curva do estilo.") : t.joinIntoString("; ") + "."});
    v.push_back({"Grave em mono", c.monoHz >= 20 ? num(c.monoHz, 0) + " Hz" : String("desligado"), c.monoHz < 20 ? T8("O estéreo do grave ficou como no mix.") : r.valid && s.monoLossDb > .3f ? T8("Em mono o grave perdia ") + num(s.monoLossDb) + T8(" dB; agora perde ") + num(r.monoLossAfter) + "." : T8("Abaixo disso, tudo no centro, firme no som da pista.")});
    v.push_back({"Largura", num(c.width * 100, 0) + "%", std::abs(c.width - 1) < .01f ? T8("Estéreo igual ao do mix.") : c.width > 1 ? T8("Estéreo mais aberto que o do mix.") : T8("Estéreo mais fechado que o do mix.")});
    v.push_back({"Glue", c.glue <= 0 ? String("desligado") : r.valid ? num(-r.glueAvg) + " dB" : num(c.glue * 100, 0) + "%", T8("Compressão média, para juntar os elementos.")});
    v.push_back({"Punch", c.punch <= 0 ? String("desligado") : r.valid ? T8("até ") + num(r.punchMax, 1, true) + " dB" : num(c.punch * 100, 0) + "%", T8("Realce nos ataques do kick e da percussão.")});
    v.push_back({"Volume", num((float) (roundToInt(s.outputLufs * 10) - roundToInt(s.inputLufs * 10)) / 10, 1, true) + " LU", "O drop foi de " + num(s.inputLufs) + " para " + num(s.outputLufs) + " LUFS."});
    v.push_back({"Clipper", s.clipP95 < .05f ? T8("quase nada") : T8("até ") + num(-s.clipP95) + " dB", T8("Apara os picos mais curtos, antes do limiter.")});
    v.push_back({"Limiter", s.limiterP95 < .05f ? T8("quase nada") : T8("até ") + num(-s.limiterP95) + " dB", "Segura o pico real em " + num(c.ceiling) + " dBTP."});
    return v;
}
void MasterProcessor::getStateInformation(MemoryBlock& data) {
    auto state = params.copyState(); ValueTree a("Analysis"); xm::Curve ref; const auto s = solution(); { const SpinLock::ScopedLockType g(solutionLock); ref = reference; }
    auto join = [](const auto& v) { StringArray t; for (float x : v) t.add(String(x, 3)); return t.joinIntoString(" "); };
    a.setProperty("valid", s.valid, nullptr); a.setProperty("in", s.inputLufs, nullptr); a.setProperty("out", s.outputLufs, nullptr); a.setProperty("trim", s.trimDb, nullptr); a.setProperty("drive", s.driveDb, nullptr); a.setProperty("target", s.solvedLoudness, nullptr); a.setProperty("eq", join(s.eqDb), nullptr); a.setProperty("sub", s.subHz, nullptr); a.setProperty("clip", s.clipP95, nullptr); a.setProperty("mono", s.monoLossDb, nullptr); a.setProperty("limiter", s.limiterP95, nullptr);
    if (const auto& r = s.report; r.valid) { a.setProperty("before", join(s.measured), nullptr); a.setProperty("after", join(r.after), nullptr); a.setProperty("waveIn", join(r.waveIn), nullptr); a.setProperty("waveOut", join(r.waveOut), nullptr); a.setProperty("report", join(std::array<float, 5>{r.peakIn, r.peakOut, r.glueAvg, r.punchMax, r.monoLossAfter}), nullptr); }
    state.setProperty("uiScale", uiScale.load(), nullptr);
    if (referenceSet) a.setProperty("reference", join(ref), nullptr);
    state.removeChild(state.getChildWithName("Analysis"), nullptr); state.appendChild(a, nullptr); if (auto xml = state.createXml()) copyXmlToBinary(*xml, data);
}
void MasterProcessor::setStateInformation(const void* data, int size) {
    auto xml = getXmlFromBinary(data, size); if (!xml || !xml->hasTagName(params.state.getType())) return;
    auto state = ValueTree::fromXml(*xml); const auto a = state.getChildWithName("Analysis");
    auto split = [](const String& t, auto& out) { const auto p = StringArray::fromTokens(t, " ", ""); if (p.size() != (int) out.size()) return false; for (int i = 0; i < p.size(); ++i) { const float v = p[i].getFloatValue(); if (!std::isfinite(v)) return false; out[(size_t) i] = v; } return true; };
    xm::Solution s; s.inputLufs = a.getProperty("in", -100); s.outputLufs = a.getProperty("out", -100); s.trimDb = jlimit(-24.0f, 24.0f, (float) a.getProperty("trim", 0)); s.driveDb = jlimit(-20.0f, 30.0f, (float) a.getProperty("drive", 0)); s.solvedLoudness = a.getProperty("target", -7); s.subHz = a.getProperty("sub", 0); s.clipP95 = a.getProperty("clip", 0); s.monoLossDb = a.getProperty("mono", 0); s.limiterP95 = a.getProperty("limiter", 0);
    { auto& r = s.report; std::array<float, 5> n{}; r.valid = split(a.getProperty("before").toString(), s.measured) && split(a.getProperty("after").toString(), r.after) && split(a.getProperty("waveIn").toString(), r.waveIn) && split(a.getProperty("waveOut").toString(), r.waveOut) && split(a.getProperty("report").toString(), n); if (r.valid) { r.peakIn = n[0]; r.peakOut = n[1]; r.glueAvg = n[2]; r.punchMax = n[3]; r.monoLossAfter = n[4]; } }
    uiScale = jlimit(.7f, 1.6f, (float) state.getProperty("uiScale", 1.0f));
    s.valid = split(a.getProperty("eq").toString(), s.eqDb) && (bool) a.getProperty("valid", false); for (auto& e : s.eqDb) e = jlimit(-5.0f, 5.0f, e);
    xm::Curve r{}; const bool hasRef = split(a.getProperty("reference").toString(), r);
    { const SpinLock::ScopedLockType g(solutionLock); current = s; if (hasRef) reference = r; } referenceSet = hasRef;
    state.removeChild(a, nullptr); params.replaceState(state); dirty = false;
}
AudioProcessorEditor* MasterProcessor::createEditor() { return new MasterEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MasterProcessor; }
