#pragma once
#include "Processor.h"

// Gráficos: ao vivo, antes e depois (espectro + EQ) e forma de onda.
class GraphView final : public juce::Component {
public:
    enum Mode { live, tone, wave };
    explicit GraphView(MasterProcessor& p) : processor(p) { specIn.fill(-100); specOut.fill(-100); setTitle(T8("Gráfico")); }
    void setMode(Mode m) { mode = m; repaint(); }
    Mode getMode() const { return mode; }
    void readSpectrum();
    void paint(juce::Graphics&) override;
    void mouseMove(const juce::MouseEvent& e) override { hover = e.getPosition(); repaint(); }
    void mouseExit(const juce::MouseEvent&) override { hover = {-1, -1}; repaint(); }
private:
    void paintLive(juce::Graphics&, juce::Rectangle<float>); void paintTone(juce::Graphics&, juce::Rectangle<float>, const xm::Solution&); void paintWave(juce::Graphics&, juce::Rectangle<float>, const xm::Solution&);
    void hzGrid(juce::Graphics&, juce::Rectangle<float>, bool labels); void bubble(juce::Graphics&, juce::Rectangle<float>, float x, const juce::StringArray&);
    MasterProcessor& processor; Mode mode = live; juce::Point<int> hover{-1, -1}; std::array<float, 120> specIn{}, specOut{};
};
// Tudo é desenhado num tamanho fixo e escalado junto, então nada se sobrepõe ao redimensionar.
class MasterView final : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer {
public:
    explicit MasterView(MasterProcessor&);
    ~MasterView() override;
    static constexpr int width = 1240, heightPlugin = 866, heightApp = 916;
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    bool isInterestedInFileDrag(const juce::StringArray&) override { return processor.fileMode; }
    void filesDropped(const juce::StringArray&, int, int) override;
    void showGraph(GraphView::Mode);
    void chooseStyle(int);
private:
    void timerCallback() override;
    void choose(int what); // 0 música, 1 referência, 2 exportar
    void setParam(const char* id, float value);
    void paintSteps(juce::Graphics&); void paintTiles(juce::Graphics&); void paintMeters(juce::Graphics&);
    juce::String help() const;
    MasterProcessor& processor; xui::LookAndFeel theme; juce::SharedResourcePointer<xui::Plates> plates; juce::Image plate; GraphView graph;
    struct Knob { juce::Slider slider; juce::Label name, about; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach; };
    std::array<Knob, 7> knobs; juce::ComboBox style, output; std::unique_ptr<juce::ParameterAttachment> styleAttach; int lastStyle = 0;
    juce::TextButton master, hearOriginal, hearMaster, match, reference, open, play, save; std::array<juce::TextButton, 3> tabs; juce::Label status, helpLine;
    std::unique_ptr<juce::FileChooser> chooser; juce::File lastSong; bool pickedTab = false, wasValid = false; int tick = 0;
    juce::Rectangle<int> graphCard, tiles, stepsCard, meterCard, seekBar, lcd; std::array<juce::Rectangle<int>, 3> groups;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MasterView)
};
class MasterEditor final : public juce::AudioProcessorEditor {
public:
    explicit MasterEditor(MasterProcessor&);
    void resized() override;
    MasterView view;
private:
    MasterProcessor& processor; juce::TooltipWindow tips{this, 600}; juce::ComponentBoundsConstrainer limits;
};
