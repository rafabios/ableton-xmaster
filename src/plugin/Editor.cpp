#include "Editor.h"
using namespace juce;
using namespace xui;
static float xOf(Rectangle<float> r, double hz) { return r.getX() + r.getWidth() * (float) (std::log(hz / 25) / std::log(800.0)); }
static float yOf(Rectangle<float> r, float v, float lo, float hi) { return jmap(jlimit(lo, hi, v), lo, hi, r.getBottom(), r.getY()); }
static String hzText(double hz) { return hz < 1000 ? num((float) hz, 0) + " Hz" : num((float) hz / 1000, 1) + " kHz"; }
template <typename F> static Path trace(Rectangle<float> r, int n, F y) { Path p; for (int i = 0; i < n; ++i) { const auto [px, py] = y(i); if (i) p.lineTo(px, py); else p.startNewSubPath(px, py); } ignoreUnused(r); return p; }
static void text(Graphics& g, const String& t, Rectangle<int> r, float size, Colour c, bool bold = false, Justification j = Justification::centredLeft) { g.setFont(font(size, bold)); g.setColour(c); g.drawFittedText(t, r, j, 1, .8f); }
static void digit(Graphics& g, const String& t, Rectangle<int> r, float size, Colour c, Justification j = Justification::centredRight) { g.setFont(digits(size)); g.setColour(c); g.drawText(t, r, j, false); }
static void line(Graphics& g, const Path& p, Colour c, float w = 2) { g.setColour(c); g.strokePath(p, PathStrokeType(w, PathStrokeType::curved, PathStrokeType::rounded)); }

void GraphView::readSpectrum() {
    constexpr int N = 4096; static thread_local std::vector<std::complex<double>> x((size_t) N); const int pos = processor.scopePos; const double rate = jmax(8000.0, processor.getSampleRate());
    for (int i = 0; i < N; ++i) { const auto k = (size_t) ((pos - N + i + MasterProcessor::scopeSize) % MasterProcessor::scopeSize); const double w = .5 - .5 * std::cos(2 * xm::pi * i / N); x[(size_t) i] = {processor.scopeIn[k].load(std::memory_order_relaxed) * w, processor.scopeOut[k].load(std::memory_order_relaxed) * w}; }
    xm::fft(x); // duas FFTs reais numa complexa
    for (size_t b = 0; b < specIn.size(); ++b) {
        const double lo = 25 * std::pow(800.0, (double) b / specIn.size()) * N / rate, hi = jmax(lo + 1, 25 * std::pow(800.0, (b + 1.0) / specIn.size()) * N / rate); double a = 0, o = 0;
        for (int k = jmax(1, (int) lo); k < (int) std::ceil(hi) && k < N / 2; ++k) { const auto p = x[(size_t) k], q = std::conj(x[(size_t) (N - k)]); a = jmax(a, std::norm(p + q)); o = jmax(o, std::norm(p - q)); }
        auto fall = [&](float& v, double pw) { const float db = (float) (10 * std::log10(pw / 4 / ((double) N * N / 16) + 1e-12) + 4.5 * std::log2(lo * rate / N / 1000)); v = db > v ? db : v + (db - v) * .15f; }; fall(specIn[b], a); fall(specOut[b], o);
    }
}
void GraphView::hzGrid(Graphics& g, Rectangle<float> r, bool labels) {
    g.setFont(digits(10.5f)); for (auto [hz, t] : {std::pair<double, const char*>{50, "50"}, {100, "100"}, {200, "200"}, {500, "500"}, {1000, "1k"}, {2000, "2k"}, {5000, "5k"}, {10000, "10k"}}) { const float x = xOf(r, hz); g.setColour(col::grid); g.fillRect(x, r.getY(), 1.0f, r.getHeight()); if (labels) { g.setColour(col::ink3); g.drawText(t, (int) x - 20, (int) r.getBottom() + 3, 40, 14, Justification::centred); } }
}
void GraphView::bubble(Graphics& g, Rectangle<float> r, float x, const StringArray& lines) {
    g.setColour(col::ink3); g.fillRect(x, r.getY(), 1.0f, r.getHeight()); g.setFont(font(12)); float w = 0; for (auto& l : lines) w = jmax(w, GlyphArrangement::getStringWidth(g.getCurrentFont(), l)); w += 20; const float h = (float) lines.size() * 17 + 12;
    auto b = Rectangle<float>(x + 10, r.getY() + 6, w, h); if (b.getRight() > r.getRight()) b.setX(x - 10 - w); g.setColour(col::raised); g.fillRoundedRectangle(b, 6); g.setColour(col::cardLine); g.drawRoundedRectangle(b, 6, 1);
    for (int i = 0; i < lines.size(); ++i) { g.setColour(i ? col::ink2 : col::ink); g.drawText(lines[i], b.reduced(10, 6).withHeight(17).translated(0, (float) i * 17), Justification::centredLeft); }
}
void GraphView::paint(Graphics& g) {
    screen(g, getLocalBounds()); auto r = getLocalBounds().toFloat().reduced(16, 10); const auto s = processor.solution();
    if (mode == live) return paintLive(g, r);
    if (!s.valid || !s.report.valid) { g.setColour(col::ink2); g.setFont(font(15)); g.drawFittedText(s.valid ? T8("Este projeto foi salvo numa versão sem gráficos.\nMasterize de novo para ver o antes e depois.") : T8("O antes e depois aparece aqui quando o master ficar pronto."), getLocalBounds(), Justification::centred, 3); return; }
    if (mode == tone) paintTone(g, r, s); else paintWave(g, r, s);
}
void GraphView::paintLive(Graphics& g, Rectangle<float> r) {
    int x = (int) r.getX(); const int y0 = (int) r.getY(); x += legend(g, x, y0, col::before, "entrada"); legend(g, x, y0, col::after, T8("saída")); g.setColour(col::ink3); g.setFont(font(12)); g.drawText(T8("espectro do que está tocando agora"), r.withHeight(16), Justification::centredRight);
    auto in = r.withTrimmedTop(26).withTrimmedBottom(20); hzGrid(g, in, true); auto curve = [&](const auto& s) { return trace(in, (int) s.size(), [&](int i) { return std::pair{in.getX() + in.getWidth() * ((float) i + .5f) / (float) s.size(), yOf(in, s[(size_t) i], -75, 0)}; }); };
    auto a = curve(specOut), fill = a; fill.lineTo(in.getRight(), in.getBottom()); fill.lineTo(in.getX(), in.getBottom()); fill.closeSubPath(); g.setColour(col::after.withAlpha(.14f)); g.fillPath(fill); line(g, curve(specIn), col::before, 1.6f); line(g, a, col::after);
}
void GraphView::paintTone(Graphics& g, Rectangle<float> r, const xm::Solution& s) {
    int x = (int) r.getX(); const int y0 = (int) r.getY(); x += legend(g, x, y0, col::before, "antes"); x += legend(g, x, y0, col::after, "depois"); legend(g, x, y0, col::ink2, "alvo do estilo", true); g.setColour(col::ink3); g.setFont(font(12)); g.drawText(T8("média do drop, comparada no mesmo volume"), r.withHeight(16), Justification::centredRight);
    auto body = r.withTrimmedTop(26).withTrimmedBottom(20); auto eq = body.removeFromBottom(body.getHeight() * .3f); body.removeFromBottom(24); auto left = [](Rectangle<float> q) { return q.withTrimmedLeft(30); }; const auto top = left(body), low = left(eq);
    const auto &A = s.measured, &B = s.report.after; auto T = processor.targetCurve(); double shift = 0; for (int i = 2; i <= 28; ++i) shift += (B[(size_t) i] - s.outputLufs) - T[(size_t) i]; shift /= 27; float peak = -200; auto a = A, b = B;
    for (size_t i = 0; i < a.size(); ++i) { a[i] -= s.inputLufs; b[i] -= s.outputLufs; T[i] += (float) shift; peak = jmax(peak, a[i], b[i], T[i]); }
    const float hi = peak + 2, lo = hi - 36; hzGrid(g, top, false); hzGrid(g, low, true); g.setFont(digits(10.5f));
    for (int d = 0; d <= 30; d += 10) { const float y = yOf(top, peak - (float) d, lo, hi); g.setColour(col::grid); g.fillRect(top.getX(), y, top.getWidth(), 1.0f); g.setColour(col::ink3); g.drawText(num((float) -d, 0), Rectangle<float>(r.getX(), y - 7, 25, 14), Justification::centredRight); }
    auto curve = [&](const xm::Curve& c) { return trace(top, 29, [&](int i) { return std::pair{xOf(top, jmax(25.0, xm::thirdHz(i))), yOf(top, c[(size_t) i], lo, hi)}; }); };
    { Path d; const float dash[]{6, 4}; PathStrokeType(1.5f).createDashedStroke(d, curve(T), dash, 2); g.setColour(col::ink2); g.fillPath(d); } line(g, curve(a), col::before); line(g, curve(b), col::after);
    const float amount = *processor.params.getRawParameterValue("tone") / 100; std::array<xm::Coeffs, xm::numBands> c; for (int k = 0; k < xm::numBands; ++k) c[(size_t) k] = xm::bandCoeffs(k, 96000, s.eqDb[(size_t) k] * amount);
    auto gain = [&](double hz) { double v = 0; for (auto& q : c) v += q.magDb(hz, 96000); return (float) v; }; constexpr float range = 8; g.setFont(font(12, true)); g.setColour(col::ink2); g.drawText(T8("EQ aplicado, em dB"), Rectangle<float>(low.getX(), low.getY() - 19, 200, 16), Justification::centredLeft); g.setFont(digits(10.5f));
    for (float v : {-6.f, 0.f, 6.f}) { const float y = yOf(low, v, -range, range); g.setColour(v == 0 ? col::ink3.withAlpha(.6f) : col::grid); g.fillRect(low.getX(), y, low.getWidth(), 1.0f); g.setColour(col::ink3); g.drawText(num(v, 0, true), Rectangle<float>(r.getX(), y - 7, 25, 14), Justification::centredRight); }
    auto e = trace(low, 200, [&](int i) { const double hz = 25 * std::pow(800.0, i / 199.0); return std::pair{xOf(low, hz), yOf(low, gain(hz), -range, range)}; }); auto f = e; const float zero = yOf(low, 0, -range, range); f.lineTo(low.getRight(), zero); f.lineTo(low.getX(), zero); f.closeSubPath(); g.setColour(col::process.withAlpha(.1f)); g.fillPath(f); line(g, e, col::process);
    if (hover.x >= top.getX() && hover.x <= top.getRight() && hover.y > 30) { const int i = jlimit(0, 28, roundToInt(16 + 10 * std::log10(25 * std::pow(800.0, (hover.x - top.getX()) / top.getWidth()) / 1000))); const auto k = (size_t) i; const double hz = xm::thirdHz(i); g.setColour(col::ink3); g.fillRect(xOf(low, hz), low.getY(), 1.0f, low.getHeight());
        bubble(g, top, xOf(top, hz), {hzText(hz), T8("mudou ") + num(b[k] - a[k], 1, true) + " dB", T8("falta para o alvo ") + num(T[k] - b[k], 1, true) + " dB", "EQ " + num(gain(hz), 1, true) + " dB"}); }
}
void GraphView::paintWave(Graphics& g, Rectangle<float> r, const xm::Solution& s) {
    g.setColour(col::ink3); g.setFont(font(12)); g.drawText(T8("os 20 segundos analisados, na mesma escala"), r.withHeight(16), Justification::centredRight); auto body = r.withTrimmedTop(26).withTrimmedBottom(4); auto up = body.removeFromTop(body.getHeight() / 2).withTrimmedBottom(6); auto down = body.withTrimmedTop(6);
    auto draw = [&](Rectangle<float> q, const auto& w, Colour c, const char* name, float lufs, float peak) {
        auto head = q.removeFromTop(20); g.setColour(c); g.fillRoundedRectangle(head.getX(), head.getY() + 6, 16, 3, 1.5f); g.setFont(font(12, true)); g.setColour(col::ink); g.drawText(name, head.withTrimmedLeft(21).withHeight(16), Justification::centredLeft); g.setFont(font(12)); g.setColour(col::ink2); g.drawText(num(lufs) + " LUFS, pico " + num(peak) + " dBTP", head.withTrimmedLeft(78).withHeight(16), Justification::centredLeft); g.setColour(col::ink3); g.drawText("linhas = 0 dB", head.withHeight(16), Justification::centredRight);
        g.setColour(Colours::white.withAlpha(.025f)); g.fillRoundedRectangle(q, 6); const float mid = q.getCentreY(), half = q.getHeight() / 2 - 4; g.setColour(col::cardLine); for (float k : {-1.f, 1.f}) g.fillRect(q.getX(), mid + k * half, q.getWidth(), 1.0f);
        const float step = q.getWidth() / (float) w.size(); g.setColour(c); for (size_t i = 0; i < w.size(); ++i) { const float h = jmax(1.0f, jmin(1.0f, w[i]) * half); g.fillRoundedRectangle(q.getX() + (float) i * step + .5f, mid - h, jmax(1.0f, step - 1), h * 2, 1); }
    };
    draw(up, s.report.waveIn, col::before, "antes", s.inputLufs, s.report.peakIn); draw(down, s.report.waveOut, col::after, "depois", s.outputLufs, s.report.peakOut);
}

struct KnobInfo { const char *id, *name, *unit, *about, *help; };
static const std::array<KnobInfo, 7> info{{
    {"tone", "Tom", "%", "quanto do EQ aplicar", "Tom: quanto do EQ automático entra. 0% deixa o timbre do mix; 100% aplica tudo o que falta para chegar perto da curva do estilo."},
    {"glue", "Glue", "%", "junta os elementos", "Glue: compressão suave no conjunto. Mais alto deixa o mix mais coeso; demais, tira a vida dos ataques."},
    {"punch", "Punch", "%", "realça os ataques", "Punch: reforça o começo do kick e da percussão. Parte desse reforço vira trabalho para o clipper."},
    {"width", "Largura", "%", "abertura do estéreo", "Largura: 100% mantém o estéreo do mix. Acima disso abre mais; confira sempre em mono."},
    {"mono", "Grave mono", " Hz", "abaixo disso, centro", "Grave mono: tudo abaixo desta frequência vai para o centro. 120 a 150 Hz é o comum em música eletrônica; 0 desliga."},
    {"loudness", "Volume", " LUFS", "alvo do drop", "Volume: loudness final do drop. Cada estilo começa num valor típico de lançamentos. Mais alto exige mais clipper e tira dinâmica."},
    {"ceiling", "Teto", " dBTP", "pico máximo real", "Teto: o pico real nunca passa daqui. −0,3 para tocar na pista; −1 para plataformas de streaming."}}};

MasterView::MasterView(MasterProcessor& p) : processor(p), graph(p) {
    setLookAndFeel(&theme); addAndMakeVisible(graph);
    for (size_t i = 0; i < knobs.size(); ++i) {
        auto& k = knobs[i]; const auto& n = info[i]; k.slider.setSliderStyle(Slider::RotaryHorizontalVerticalDrag); k.slider.setTextBoxStyle(Slider::TextBoxBelow, false, 98, 22); k.slider.setTitle(T8(n.name)); k.slider.setDescription(T8(n.help));
        k.name.setText(T8(n.name), dontSendNotification); k.name.setFont(font(14, true)); k.name.setColour(Label::textColourId, col::ink); k.about.setText(T8(n.about), dontSendNotification); k.about.setFont(font(12)); k.about.setColour(Label::textColourId, col::ink3); k.about.setMinimumHorizontalScale(.8f); for (auto* l : {&k.name, &k.about}) { l->setJustificationType(Justification::centred); l->setInterceptsMouseClicks(false, false); addAndMakeVisible(*l); } addAndMakeVisible(k.slider); k.slider.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack); k.slider.setColour(Slider::textBoxTextColourId, col::ink);
        k.attach = std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(p.params, n.id, k.slider); const int places = i >= 5 ? 1 : 0; k.slider.setNumDecimalPlacesToDisplay(places); k.slider.textFromValueFunction = [places, u = String(n.unit)](double v) { return num((float) v, places) + u; };
        k.slider.valueFromTextFunction = [](const String& t) { return t.replace(T8("−"), "-").replaceCharacter(',', '.').trim().getDoubleValue(); }; k.slider.updateText(); if (auto* q = p.params.getParameter(n.id)) k.slider.setDoubleClickReturnValue(true, q->convertFrom0to1(q->getDefaultValue()));
    }
    // O menu é agrupado, então a ordem dele não é a do parâmetro: o id de cada item é o índice do estilo + 1.
    for (int group = 0; group < (int) xm::styleGroups.size(); ++group) { style.addSectionHeading(xm::styleGroups[(size_t) group]); for (int i = 0; i < xm::numStyles; ++i) if (xm::styles[(size_t) i].group == group) style.addItem(T8(xm::styles[(size_t) i].name), i + 1); }
    style.addSeparator(); style.addItem(T8(xm::styles[(size_t) xm::referenceStyle].name), xm::referenceStyle + 1); style.setTitle("Estilo"); addAndMakeVisible(style);
    styleAttach = std::make_unique<ParameterAttachment>(*p.params.getParameter("style"), [this](float v) { const int now = roundToInt(v); if (now != xm::referenceStyle) lastStyle = now; style.setSelectedId(now + 1, dontSendNotification); }); styleAttach->sendInitialUpdate();
    style.onChange = [this] { if (const int id = style.getSelectedId(); id > 0) chooseStyle(id - 1); };
    output.addItemList({T8("Pista: teto −0,3"), T8("Streaming: teto −1")}, 1); output.setTextWhenNothingSelected("Teto manual"); output.setTitle(T8("Saída")); addAndMakeVisible(output); output.onChange = [this] { if (output.getSelectedId() > 0) setParam("ceiling", output.getSelectedId() == 1 ? -.3f : -1.0f); };
    auto button = [this](TextButton& b, const char* t, std::function<void()> f) { b.setButtonText(T8(t)); b.onClick = std::move(f); addAndMakeVisible(b); };
    button(master, "MASTERIZAR", [this] { if (processor.stage() == MasterProcessor::Stage::listening) processor.cancelMaster(); else processor.startMaster(); }); master.getProperties().set("main", true);
    button(hearOriginal, "Original", [this] { processor.listenOriginal = true; }); button(hearMaster, "Master", [this] { processor.listenOriginal = false; }); for (auto* b : {&hearOriginal, &hearMaster}) { b->setClickingTogglesState(true); b->setRadioGroupId(1); } (p.listenOriginal ? hearOriginal : hearMaster).setToggleState(true, dontSendNotification);
    button(match, "Mesmo volume", [this] { processor.matchVolume = match.getToggleState(); }); match.setClickingTogglesState(true); for (auto* b : {&hearOriginal, &hearMaster, &match, &play}) b->getProperties().set("lamp", true); match.setToggleState(p.matchVolume, dontSendNotification);
    button(reference, "Usar referência...", [this] { choose(1); });
    const char* names[]{"Ao vivo", "Antes e depois", "Forma de onda"}; for (int i = 0; i < 3; ++i) { auto& b = tabs[(size_t) i]; button(b, names[i], [this, i] { pickedTab = true; graph.setMode((GraphView::Mode) i); }); b.setClickingTogglesState(true); b.setRadioGroupId(2); b.getProperties().set("lamp", true); }
    if (p.fileMode) { button(open, "Abrir música...", [this] { choose(0); }); button(play, "Tocar", [this] { processor.playing = !processor.playing; }); button(save, "Exportar WAV...", [this] { choose(2); }); }
    status.setFont(font(14, true)); status.setColour(Label::textColourId, col::ink); helpLine.setFont(font(12)); helpLine.setColour(Label::textColourId, col::ink3); helpLine.setMinimumHorizontalScale(.9f); helpLine.setJustificationType(Justification::topLeft); for (auto* l : {&status, &helpLine}) l->setBorderSize({0, 0, 0, 0}); for (auto* l : {&status, &helpLine}) { l->setInterceptsMouseClicks(false, false); addAndMakeVisible(*l); }
    wasValid = p.solution().valid; showGraph(wasValid ? GraphView::tone : GraphView::live); setSize(width, p.fileMode ? heightApp : heightPlugin); plate = plates->get(getWidth(), getHeight()); setOpaque(true); startTimerHz(30); timerCallback();
}
MasterView::~MasterView() { stopTimer(); setLookAndFeel(nullptr); }
void MasterView::showGraph(GraphView::Mode m) { tabs[(size_t) m].setToggleState(true, dontSendNotification); graph.setMode(m); }
void MasterView::setParam(const char* id, float v) { if (auto* q = processor.params.getParameter(id)) { q->beginChangeGesture(); q->setValueNotifyingHost(q->convertTo0to1(v)); q->endChangeGesture(); } }
void MasterView::chooseStyle(int now) { // os controles acompanham o estilo, menos os que já foram ajustados à mão
    const auto &a = xm::styles[(size_t) lastStyle], &b = xm::styles[(size_t) now]; if (now != xm::referenceStyle) for (auto [id, from, to] : {std::tuple{"loudness", a.loudness, b.loudness}, {"glue", a.glue, b.glue}, {"punch", a.punch, b.punch}, {"mono", a.monoHz, b.monoHz}}) if (from != to && std::abs(processor.params.getRawParameterValue(id)->load() - from) < .05f) setParam(id, to);
    styleAttach->setValueAsCompleteGesture((float) now); if (now != xm::referenceStyle) lastStyle = now; // a Referência não mexe nos controles
}
void MasterView::choose(int what) {
    const auto start = what == 2 ? lastSong.getSiblingFile(lastSong.getFileNameWithoutExtension() + " - master.wav") : File();
    chooser = std::make_unique<FileChooser>(what == 2 ? T8("Exportar master") : what == 1 ? T8("Escolher referência") : T8("Abrir música"), start, what == 2 ? "*.wav" : "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    const int flags = what == 2 ? FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting : FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles;
    chooser->launchAsync(flags, [this, what](const FileChooser& c) {
        const auto f = c.getResult(); if (f == File()) return;
        if (what == 0) { lastSong = f; processor.loadSong(f); } else if (what == 1) processor.loadReference(f);
        else { const auto target = f.withFileExtension("wav"); if (target == lastSong) { AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon, "XMaster", T8("Escolha outro nome para não substituir a música original.")); return; } processor.exportSong(target); }
    });
}
void MasterView::filesDropped(const StringArray& f, int, int) { if (processor.fileMode && f.size() > 0) { lastSong = File(f[0]); processor.loadSong(lastSong); } }
void MasterView::mouseDown(const MouseEvent& e) {
    if (meterCard.contains(e.getPosition())) processor.resetMeters = true;
    if (processor.fileMode && seekBar.contains(e.getPosition())) processor.seekSong((e.x - seekBar.getX()) / (double) seekBar.getWidth());
}
String MasterView::help() const {
    auto over = [](const Component& c) { return c.isMouseOverOrDragging(true) || c.hasKeyboardFocus(true); };
    for (size_t i = 0; i < knobs.size(); ++i) if (knobs[i].slider.isMouseOverOrDragging(true)) return T8(info[i].help);
    if (over(match)) return T8("Mesmo volume: toca o master no volume do original, para comparar só o som. Não afeta o export.");
    if (hearOriginal.isMouseOver() || hearMaster.isMouseOver()) return T8("Troca entre o mix original e o master enquanto toca. Não afeta o export.");
    if (reference.isMouseOver()) return T8("Escolha uma música pronta. O EQ automático passa a mirar o espectro dela.");
    if (style.isMouseOver(true)) return T8("Estilo: define a curva que o EQ mira e ajusta volume, glue, punch e grave mono.");
    if (output.isMouseOver(true)) return T8("Saída: muda só o teto do pico.");
    if (master.isMouseOver()) return processor.fileMode ? T8("Acha o drop da música, analisa e monta o master.") : T8("Ouve 20 segundos do que estiver tocando, analisa e monta o master.");
    if (meterCard.contains(getMouseXYRelative())) return T8("Medidores do que está tocando. Clique para zerar.");
    if (graphCard.contains(getMouseXYRelative()) && graph.getMode() == GraphView::tone && processor.solution().valid) return T8("Passe o mouse no gráfico para ver cada frequência.");
    return T8("Passe o mouse sobre um controle para ver o que ele faz. Duplo clique volta ao valor inicial.");
}
void MasterView::timerCallback() {
    const auto st = processor.stage(); const bool ok = processor.solution().valid; if (++tick % 2 == 0 && graph.getMode() == GraphView::live) graph.readSpectrum();
    if (ok != wasValid) { wasValid = ok; if (ok && !pickedTab) showGraph(GraphView::tone); if (!ok) { pickedTab = false; showGraph(GraphView::live); } }
    const float top = *processor.params.getRawParameterValue("ceiling"); output.setSelectedId(std::abs(top + .3f) < .05f ? 1 : std::abs(top + 1) < .05f ? 2 : 0, dontSendNotification);
    master.setButtonText(st == MasterProcessor::Stage::listening ? T8("Ouvindo ") + String(roundToInt(processor.captureProgress() * 100)) + "%  (cancelar)" : st == MasterProcessor::Stage::analysing ? T8("Analisando...") : ok ? T8("MASTERIZAR DE NOVO") : T8("MASTERIZAR"));
    master.setEnabled(st != MasterProcessor::Stage::analysing && (!processor.fileMode || (processor.songReady() && !processor.busy()))); for (auto* b : {&hearOriginal, &hearMaster, &match}) b->setEnabled(ok);
    if (processor.fileMode) { play.setEnabled(processor.songReady()); play.setToggleState(processor.playing, dontSendNotification); play.setButtonText(processor.playing ? "Pausar" : "Tocar"); save.setEnabled(ok && processor.songReady() && !processor.busy()); open.setEnabled(!processor.busy()); }
    auto m = processor.message(); if (processor.exportProgress() > 0) m = "Exportando... " + String(roundToInt(processor.exportProgress() * 100)) + "%";
    if (st == MasterProcessor::Stage::listening) m = T8("Toque o drop. Preciso de 20 segundos com som."); else if (m.isEmpty()) m = ok ? T8("Master ativo.") : processor.fileMode ? T8("Abra ou arraste uma música para começar.") : T8("Toque o drop e aperte MASTERIZAR. Até lá, o som passa sem alteração.");
    status.setText(m, dontSendNotification); helpLine.setText(help(), dontSendNotification); if (graph.getMode() == GraphView::live || tick % 10 == 0) graph.repaint(); repaint(meterCard); if (tick % 6 == 0) { repaint(stepsCard); repaint(tiles); } if (processor.fileMode) repaint(seekBar);
}
void MasterView::resized() {
    constexpr int gap = 12, side = 372; auto r = getLocalBounds().withTrimmedLeft(38).withTrimmedRight(38).withTrimmedTop(26).withTrimmedBottom(26);
    auto top = r.removeFromTop(38); reference.setBounds(top.removeFromRight(150)); top.removeFromRight(8); output.setBounds(top.removeFromRight(176).reduced(0, 4)); top.removeFromRight(8); style.setBounds(top.removeFromRight(176).reduced(0, 4)); r.removeFromTop(gap);
    if (processor.fileMode) { auto f = r.removeFromTop(38); open.setBounds(f.removeFromLeft(150)); f.removeFromLeft(6); play.setBounds(f.removeFromLeft(100)); save.setBounds(f.removeFromRight(150)); seekBar = f.reduced(12, 8); r.removeFromTop(gap); }
    auto bar = r.removeFromBottom(66); r.removeFromBottom(gap); master.setBounds(bar.removeFromRight(side).expanded(2, 0)); bar.removeFromRight(gap); auto keys = bar.removeFromRight(330).reduced(0, 10); hearOriginal.setBounds(keys.removeFromLeft(98)); hearMaster.setBounds(keys.removeFromLeft(94)); match.setBounds(keys); bar.removeFromRight(gap - 2); lcd = bar;
    auto say = lcd.reduced(14, 9); status.setBounds(say.removeFromTop(18)); say.removeFromTop(2); helpLine.setBounds(say);
    auto row = r.removeFromBottom(188); r.removeFromBottom(gap); meterCard = row.removeFromRight(side); row.removeFromRight(gap); const int cell = (row.getWidth() - 2 * gap) / 7; const int sizes[]{3, 2, 2}; size_t n = 0;
    for (size_t k = 0; k < 3; ++k) { auto c = k == 2 ? row : row.removeFromLeft(cell * sizes[k]); row.removeFromLeft(gap); groups[k] = c; c.removeFromTop(8); for (int i = 0; i < sizes[k]; ++i) { auto q = c.removeFromLeft(cell).reduced(2, 0); auto& b = knobs[n++]; b.name.setBounds(q.removeFromTop(22)); b.slider.setBounds(q.removeFromTop(128)); b.about.setBounds(q.removeFromTop(22)); } }
    stepsCard = r.removeFromRight(side); r.removeFromRight(gap); tiles = r.removeFromTop(100); r.removeFromTop(gap); graphCard = r;
    auto g = r.reduced(10); auto tab = g.removeFromTop(32); int i = 0; for (auto& b : tabs) b.setBounds(tab.removeFromLeft(i++ ? 144 : 104)); g.removeFromTop(6); graph.setBounds(g);
}
void MasterView::paintTiles(Graphics& g) { // os números que importam, em destaque
    const auto s = processor.solution(); const auto& r = s.report; const bool ok = s.valid && r.valid; struct Tile { const char *name, *unit; String a, b; }; const String none("--");
    const std::array<Tile, 4> t{{{"Volume do drop", "LUFS", num(s.inputLufs), num(s.outputLufs)}, {"Pico real", "dBTP", num(r.peakIn), num(r.peakOut)}, {"Dinâmica", "dB", num(r.peakIn - s.inputLufs), num(r.peakOut - s.outputLufs)}, {"Grave perdido em mono", "dB", num(s.monoLossDb), num(r.monoLossAfter)}}};
    auto row = tiles; constexpr int gap = 12; const int w = (row.getWidth() - 3 * gap) / 4;
    for (size_t i = 0; i < t.size(); ++i) { const auto& x = t[i]; auto c = i == 3 ? row : row.removeFromLeft(w); row.removeFromLeft(gap); inlay(g, c.toFloat(), 5); screen(g, c); auto q = c.reduced(14, 9); const String big = ok ? x.b : none; text(g, T8(x.name), q.removeFromTop(16), 12, col::ink3, true); digit(g, ok ? "antes " + x.a : String(), q.removeFromBottom(16), 12.5f, col::ink3, Justification::centredLeft);
        digit(g, big, q, 40, col::ink, Justification::centredLeft); text(g, x.unit, q.withTrimmedLeft((int) GlyphArrangement::getStringWidth(digits(40), big) + 8).withTrimmedBottom(10), 13, col::ink3, true, Justification::bottomLeft); }
}
void MasterView::paintMeters(Graphics& g) {
    card(g, meterCard, "Tocando agora"); auto r = meterCard.reduced(16, 0).withTrimmedTop(34).withTrimmedBottom(12); auto& m = processor.meters; const float st = m.shortTerm, in = m.integrated, tp = m.truePeak; auto top = r.removeFromTop(56); const float roof = *processor.params.getRawParameterValue("ceiling");
    struct Now { const char* name; float v; bool over; }; const std::array<Now, 3> v{{{"LUFS 3 s", st, false}, {"LUFS integrado", in, false}, {"Pico real, dBTP", tp, tp > (processor.solution().valid && !processor.listenOriginal ? jmax(0.0f, roof) : 0.0f)}}}; const int w = top.getWidth() / 3;
    for (auto& x : v) { auto c = top.removeFromLeft(w); text(g, x.name, c.removeFromTop(16), 12, col::ink2); digit(g, num(x.v), c.removeFromTop(28), 25, x.over ? col::clip : col::ink, Justification::centredLeft); }
    const std::array<std::pair<const char*, float>, 3> k{{{"Glue", m.glue}, {"Clipper", m.clip}, {"Limiter", m.limiter}}}; const int h = r.getHeight() / 3; // redução de ganho, em dB
    for (auto& [n, x] : k) { auto c = r.removeFromTop(h); text(g, n, c.removeFromLeft(52), 12, col::ink2); digit(g, num(-x) + " dB", c.removeFromRight(68), 13, col::ink); ledBar(g, c.withSizeKeepingCentre(c.getWidth() - 8, 9).toFloat(), 32, x / 8); }
}
void MasterView::paintSteps(Graphics& g) {
    const auto s = processor.steps(); auto r = stepsCard; card(g, r, s.empty() ? T8("Como usar") : T8("O que foi feito")); r = r.reduced(16, 0).withTrimmedTop(36).withTrimmedBottom(8);
    auto number = [&](Rectangle<int> c, int n) { const auto b = c.toFloat().withSizeKeepingCentre(22, 22); g.setColour(Colours::black.withAlpha(.6f)); g.fillEllipse(b); g.setColour(Colours::white.withAlpha(.13f)); g.drawEllipse(b, 1); digit(g, String(n), b.toNearestInt(), 13, col::after, Justification::centred); };
    if (s.empty()) {
        const std::array<std::pair<const char*, const char*>, 3> how = processor.fileMode ? std::array<std::pair<const char*, const char*>, 3>{{{"Abra a música", "Use Abrir música ou arraste o arquivo para cá. Prefira um mix sem limiter, com alguma folga de pico."}, {"Aperte MASTERIZAR", "O drop é encontrado sozinho. O master sai em poucos segundos."}, {"Compare e exporte", "Ligue Mesmo volume, alterne entre Original e Master e ajuste o que quiser antes de exportar."}}}
            : std::array<std::pair<const char*, const char*>, 3>{{{"Ponha na pista Master", "Deixe o XMaster por último e tire outros limiters da pista."}, {"Toque o drop e aperte MASTERIZAR", "Ele ouve 20 segundos com som. Silêncio não conta."}, {"Compare e ajuste", "Ligue Mesmo volume, alterne entre Original e Master e mexa nos controles."}}};
        r.removeFromTop(8); int n = 0; for (auto& [a, b] : how) { auto c = r.removeFromTop(84); number(c.removeFromLeft(20).withHeight(20), ++n); c.removeFromLeft(12); g.setColour(col::ink); g.setFont(font(14, true)); g.drawText(T8(a), c.removeFromTop(20), Justification::centredLeft); g.setColour(col::ink2); g.setFont(font(12.5f)); g.drawFittedText(T8(b), c.withTrimmedTop(3).withTrimmedBottom(12), Justification::topLeft, 3, 1); } return;
    }
    const auto w = processor.warnings(); auto foot = w.isEmpty() ? Rectangle<int>() : r.removeFromBottom(26 + w.size() * 18); const int h = jmin(40, r.getHeight() / (int) s.size()); int n = 0;
    for (auto& x : s) { auto c = r.removeFromTop(h); if (n) { g.setColour(col::grid); g.fillRect(c.getX(), c.getY(), c.getWidth(), 1); } ++n; led(g, c.removeFromLeft(12).toFloat().getCentre(), 3, x.value != "desligado"); c.removeFromLeft(12); c = c.withSizeKeepingCentre(c.getWidth(), jmin(h, 32)); auto a = c.removeFromTop(c.getHeight() / 2); digit(g, x.value, a.removeFromRight(150), 13, col::ink); text(g, x.name, a, 13.5f, col::ink, true); text(g, x.text, c, 12, col::ink3); }
    if (!w.isEmpty()) { screen(g, foot.expanded(6, 0), 4); foot = foot.reduced(4, 4); auto t = foot.removeFromTop(18); Path tri; const auto i = t.removeFromLeft(14).toFloat().withSizeKeepingCentre(12, 11); tri.addTriangle(i.getCentreX(), i.getY(), i.getRight(), i.getBottom(), i.getX(), i.getBottom()); g.setColour(col::warning); g.fillPath(tri); g.setColour(col::ink); g.setFont(font(12, true)); g.drawText("Vale conferir", t.withTrimmedLeft(7), Justification::centredLeft); g.setFont(font(11.5f)); g.setColour(col::ink2); for (auto& x : w) g.drawFittedText(x, foot.removeFromTop(18), Justification::centredLeft, 1, .8f); }
}
void MasterView::paint(Graphics& g) {
    g.drawImageAt(plate, 0, 0); plateEdge(g, getLocalBounds()); auto seen = [&g](Rectangle<int> r) { return g.clipRegionIntersects(r.expanded(4)); };
    if (seen({0, 0, getWidth(), 66})) { // marca: barras de nível, com uma acesa
        const float h[]{9, 19, 28, 15, 21, 11}; for (int i = 0; i < 6; ++i) { const auto b = Rectangle<float>(42 + (float) i * 6, 45 - h[i] / 2, 4, h[i]); g.setColour(Colours::black.withAlpha(.65f)); g.fillRoundedRectangle(b.expanded(1), 2); g.setColour(i == 2 ? col::after : Colour(0xffd9dddb)); g.fillRoundedRectangle(b, 1.7f); }
        engraved(g, "XMaster", {88, 26, 110, 38}, 23, col::ink); engraved(g, T8("master automático"), {194, 27, 300, 38}, 13, Colour(0xffe3d6c4));
    }
    if (seen(graphCard)) card(g, graphCard); for (auto& c : groups) if (seen(c)) card(g, c); if (seen(lcd)) { inlay(g, lcd.toFloat(), 5); screen(g, lcd); }
    if (seen(tiles)) paintTiles(g); if (seen(stepsCard)) paintSteps(g); if (seen(meterCard)) paintMeters(g);
    if (processor.fileMode && seen(seekBar)) { inlay(g, seekBar.toFloat(), 4); screen(g, seekBar, 4); ledBar(g, seekBar.toFloat().reduced(8, 7), 96, (float) processor.songPosition()); }
}

MasterEditor::MasterEditor(MasterProcessor& p) : AudioProcessorEditor(p), view(p), processor(p) {
    addAndMakeVisible(view); const int w = view.getWidth(), h = view.getHeight(); const float scale = p.uiScale; limits.setFixedAspectRatio((double) w / h); limits.setSizeLimits(roundToInt(w * .7), roundToInt(h * .7), roundToInt(w * 1.6), roundToInt(h * 1.6)); setConstrainer(&limits); setResizable(true, true); setSize(roundToInt((float) w * scale), roundToInt((float) h * scale));
}
void MasterEditor::resized() { const float s = (float) getWidth() / (float) view.getWidth(); view.setTransform(AffineTransform::scale(s)); processor.uiScale = jlimit(.7f, 1.6f, s); }
