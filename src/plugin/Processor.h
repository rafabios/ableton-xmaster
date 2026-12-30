#pragma once
#include "AutoMaster.h"
#include "XTheme.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <memory>

class MasterProcessor final : public juce::AudioProcessor, private juce::Thread, private juce::AsyncUpdater, private juce::AudioProcessorValueTreeState::Listener {
public:
    enum class Stage { idle, listening, analysing };
    static constexpr double captureSeconds = 20;
    MasterProcessor();
    ~MasterProcessor() override;

    // Botão principal: ouve ~20 s do que estiver tocando (ou usa o arquivo aberto) e monta o master.
    void startMaster();
    void cancelMaster();
    Stage stage() const { return currentStage.load(); }
    float captureProgress() const { return captureTarget > 0 ? juce::jlimit(0.0f, 1.0f, (float) capturePos.load() / (float) captureTarget) : 0.0f; }
    xm::Solution solution() const { const juce::SpinLock::ScopedLockType g(solutionLock); return current; }
    bool hasReference() const { return referenceSet.load(); }
    juce::StringArray warnings() const;
    struct Step { juce::String name, value, text; };
    std::vector<Step> steps() const;               // "O que foi feito", em ordem
    xm::Curve targetCurve() const { return controls().target; }
    std::atomic<float> uiScale{1};
    juce::String message() const { const juce::ScopedLock g(textLock); return text; }

    // Só para audição: não entram no projeto e são ignorados no export da DAW.
    std::atomic<bool> listenOriginal{false}, matchVolume{false};

    void loadReference(const juce::File&);
    // Modo arquivo (aplicativo).
    bool fileMode = false;
    void loadSong(const juce::File&);
    void exportSong(const juce::File&);
    bool songReady() const { return songLoaded.load(); }
    bool busy() const { return working.load(); }
    float exportProgress() const { return progress.load(); }
    std::atomic<bool> playing{false};
    double songPosition() const { return playLength.load() > 0 ? (double) playPos.load() / playLength.load() : 0; }
    void seekSong(double p) { seekTo = juce::jlimit(0.0, 1.0, p); }

    struct Meters { std::atomic<float> shortTerm{-100}, integrated{-100}, truePeak{-100}, glue{0}, clip{0}, limiter{0}; } meters;
    std::atomic<bool> resetMeters{false};
    static constexpr int scopeSize = 8192;
    std::array<std::atomic<float>, scopeSize> scopeIn{}, scopeOut{}; std::atomic<int> scopePos{0};
    juce::AudioProcessorValueTreeState params;

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    bool isBusesLayoutSupported(const BusesLayout& b) const override { return b.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() && b.getMainInputChannelSet() == juce::AudioChannelSet::stereo(); }
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
private:
    void run() override;
    void handleAsyncUpdate() override { if (auto* s = params.getParameter("style")) s->setValueNotifyingHost(s->convertTo0to1((float) xm::referenceStyle)); } // passa para "Referência"
    void parameterChanged(const juce::String&, float) override { changedAt = juce::Time::getMillisecondCounter(); dirty = true; }
    xm::Controls controls() const;
    void say(const juce::String& s) { const juce::ScopedLock g(textLock); text = s; }
    void analyse();
    void doLoadSong(const juce::File&); void doExport(const juce::File&); void doReference(const juce::File&); void refreshPlayback();
    bool decode(const juce::File&, xm::Audio&, juce::String& error);

    std::array<std::atomic<float>*, 8> raw{};
    mutable juce::SpinLock solutionLock; xm::Solution current; xm::Curve reference{};
    juce::CriticalSection textLock, jobLock; juce::String text; juce::File songJob, exportJob, referenceJob;
    std::atomic<Stage> currentStage{Stage::idle}; std::atomic<int> capturePos{0}; int captureTarget = 0;
    std::vector<float> capL, capR; double captureRate = 48000; xm::Audio material; // material: só a thread de trabalho usa
    std::atomic<bool> referenceSet{false}, dirty{false}, wantAnalyse{false}, cancelWork{false}, songLoaded{false}, working{false};
    std::atomic<juce::uint32> changedAt{0}; std::atomic<float> progress{0};

    xm::Audio song; juce::SpinLock playLock; std::shared_ptr<xm::Audio> playback; std::atomic<int> playPos{0}, playLength{0}; std::atomic<double> seekTo{-1}, deviceRate{0};

    xm::Chain chain; std::array<xm::Delay, 2> dry; std::array<xm::TruePeak8, 2> tp; xm::LoudnessMeter meter; juce::AudioBuffer<float> dryBuffer;
    xm::Solution active; float wetMix = 0, dryGain = 1, wetGain = 1, mixStep = 0.001f, maxPeak = 0; int scopeWrite = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MasterProcessor)
};
