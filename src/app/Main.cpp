#include "Editor.h"
#include <JuceHeader.h>
// Aplicativo: abre um arquivo, masteriza, compara e exporta. Usa o mesmo processador do VST3.
class XMasterApplication final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return "XMaster"; }
    const juce::String getApplicationVersion() override { return ProjectInfo::versionString; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void initialise(const juce::String&) override {
        processor = std::make_unique<MasterProcessor>(); processor->fileMode = true;
        const auto error = devices.initialiseWithDefaultDevices(0, 2); player.setProcessor(processor.get()); devices.addAudioCallback(&player);
        window = std::make_unique<Window>(*processor); if (error.isNotEmpty()) juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "XMaster", T8("Sem saída de áudio: ") + error);
        const auto args = getCommandLineParameterArray(); if (args.size() == 1 && juce::File::isAbsolutePath(args[0]) && juce::File(args[0]).existsAsFile()) processor->loadSong(juce::File(args[0]));
    }
    void shutdown() override { window.reset(); devices.removeAudioCallback(&player); player.setProcessor(nullptr); devices.closeAudioDevice(); processor.reset(); }
    void systemRequestedQuit() override { quit(); }
private:
    struct Window final : juce::DocumentWindow {
        explicit Window(MasterProcessor& p) : DocumentWindow("XMaster", juce::Colour(0xff1f2125), allButtons) { setUsingNativeTitleBar(true); setContentOwned(p.createEditor(), true); setResizable(true, false); if (auto* c = dynamic_cast<juce::AudioProcessorEditor*>(getContentComponent())) if (auto* k = c->getConstrainer()) setConstrainer(k); centreWithSize(getWidth(), getHeight()); setVisible(true); }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
    std::unique_ptr<MasterProcessor> processor; juce::AudioDeviceManager devices; juce::AudioProcessorPlayer player; std::unique_ptr<Window> window;
};
START_JUCE_APPLICATION(XMasterApplication)
