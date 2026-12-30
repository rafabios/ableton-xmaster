// Desenha o ícone com as mesmas peças da janela: madeira, visor de vidro e a marca. Uso: XMasterIcon <pasta assets>
#include "XTheme.h"
using namespace juce;
// fine: versão grande, com madeira e parafusos. Abaixo de 64 px só a marca aparece, maior.
static Image draw(int size, bool fine) {
    Image im(Image::ARGB, size, size, true, SoftwareImageType()); Graphics g(im); const float s = (float) size / 512; g.addTransform(AffineTransform::scale(s)); const Rectangle<float> all(0, 0, 512, 512); const float edge = fine ? 14.0f : 0.0f; const auto box = all.reduced(edge); const float round = fine ? 92.0f : 84.0f;
    { Graphics::ScopedSaveState keep(g); Path p; p.addRoundedRectangle(box, round); g.reduceClipRegion(p); g.setImageResamplingQuality(Graphics::highResamplingQuality); g.drawImage(xui::woodPlanks(fine ? 300 : 200, fine ? 300 : 200), all); g.setColour(Colours::white.withAlpha(.10f)); g.fillAll(); }
    g.setGradientFill({Colours::white.withAlpha(.45f), 0, box.getY(), Colours::black.withAlpha(.7f), 0, box.getBottom(), false}); g.drawRoundedRectangle(box.reduced(3), round - 3, 6);
    if (fine) { const float a[]{.5f, 1.1f, .2f, .8f}; int i = 0; for (float y : {60.f, 452.f}) for (float x : {60.f, 452.f}) xui::screw(g, {x, y}, a[i++], 13); }
    const auto glass = all.reduced(fine ? 86.0f : 46.0f); for (int i = 6; i > 0; --i) { g.setColour(Colours::black.withAlpha(.16f)); g.fillRoundedRectangle(glass.expanded((float) i * 2), 44 + (float) i * 2); }
    g.setGradientFill({Colour(0xff050706), 0, glass.getY(), Colour(0xff121917), 0, glass.getBottom(), false}); g.fillRoundedRectangle(glass, 44);
    // marca: barras de nível, com uma acesa
    const std::vector<float> h = fine ? std::vector<float>{.30f, .62f, 1.0f, .52f, .74f, .36f} : std::vector<float>{.45f, 1.0f, .6f, .8f}; const float lit = fine ? 2 : 1, n = (float) h.size(), step = glass.getWidth() * .8f / n, w = step * .62f, tall = glass.getHeight() * .74f, x0 = glass.getCentreX() - step * n / 2 + (step - w) / 2;
    for (size_t i = 0; i < h.size(); ++i) { const auto b = Rectangle<float>(w, tall * h[i]).withCentre({x0 + step * (float) i + w / 2, glass.getCentreY()}); const bool on = (float) i == lit;
        if (on) for (int k = 7; k > 0; --k) { g.setColour(xui::col::after.withAlpha(.055f)); g.fillRoundedRectangle(b.expanded((float) k * 5), w / 2 + (float) k * 5); }
        const Colour c = on ? xui::col::after : Colour(0xffdfe3e1); g.setGradientFill({c.brighter(.15f), 0, b.getY(), c.darker(.25f), 0, b.getBottom(), false}); g.fillRoundedRectangle(b, w * .38f); }
    if (fine) { Path clip, shine; clip.addRoundedRectangle(glass, 44); g.reduceClipRegion(clip); shine.startNewSubPath(glass.getTopLeft()); shine.lineTo(glass.getX() + glass.getWidth() * .62f, glass.getY()); shine.lineTo(glass.getX() + glass.getWidth() * .2f, glass.getBottom()); shine.lineTo(glass.getBottomLeft()); shine.closeSubPath(); g.setColour(Colours::white.withAlpha(.05f)); g.fillPath(shine); }
    return im;
}
int main(int argc, char** argv) {
    ScopedJuceInitialiser_GUI gui; const File dir(String(argc > 1 ? argv[1] : ".")); auto write = [&](const Image& im, const char* name) { const auto f = dir.getChildFile(name); f.deleteFile(); FileOutputStream o(f); return o.openedOk() && PNGImageFormat().writeImageToStream(im, o); };
    return write(draw(512, true), "icone.png") && write(draw(48, false), "icone-pequeno.png") ? 0 : 1;
}
