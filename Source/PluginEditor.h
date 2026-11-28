#pragma once
#include "PluginProcessor.h"
#include <juce_gui_extra/juce_gui_extra.h>

class ShamanPsyMorphFXEditor : public juce::AudioProcessorEditor {
public:
    explicit ShamanPsyMorphFXEditor(ShamanPsyMorphFXProcessor&);
    ~ShamanPsyMorphFXEditor() override = default;
    void resized() override;
private:
    ShamanPsyMorphFXProcessor& processor;
    std::unique_ptr<juce::WebBrowserComponent> webView;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShamanPsyMorphFXEditor)
};
