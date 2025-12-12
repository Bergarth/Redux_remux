#pragma once
#include "JuceIncludes.h"
#include <vector>
#include <map>
#include <memory>

struct SpeakerData
{
    juce::String name;
    std::vector<float> frequencies;
    std::vector<float> magnitude;
    juce::Colour color;
    bool isSub = false;
};

class MainComponent : public juce::Component,
                      public juce::FileDragAndDropTarget
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    // UI Components
    std::unique_ptr<juce::TextButton> loadBtn;
    std::unique_ptr<juce::Label> statusLabel;
    std::unique_ptr<juce::ComboBox> channelSelector;
    std::unique_ptr<juce::FileChooser> fileChooser;
    std::unique_ptr<juce::Slider> bassShelfSlider;
    std::unique_ptr<juce::Slider> tiltSlider;
    std::unique_ptr<juce::Label> bassLabel;
    std::unique_ptr<juce::Label> tiltLabel;
    std::unique_ptr<juce::ToggleButton> showTargetBtn;
    
    // Data
    std::vector<SpeakerData> speakers;
    int selectedIndex = -1;
    float bassShelf = 0.0f;
    float tilt = 0.0f;
    bool showTarget = true;
    
    // Methods
    void loadFile();
    void loadFromFile(const juce::File& file);
    void parseMqxFile(const juce::String& content);
    void parseTxtFile(const juce::String& content, const juce::String& name);
    void updateChannelSelector();
    void createDemoData();
    
    // Drawing
    void drawGraph(juce::Graphics& g, juce::Rectangle<int> area);
    void drawCurve(juce::Graphics& g, const SpeakerData& speaker, 
                   float left, float top, float width, float height, bool selected);
    void drawTargetCurve(juce::Graphics& g, float refLevel,
                         float left, float top, float width, float height);
    
    float freqToX(float freq, float left, float width);
    float dbToY(float db, float top, float height);
    
    // Helpers
    std::vector<uint8_t> base64Decode(const juce::String& input);
    void computeFFT(const std::vector<float>& ir, int sampleRate,
                    std::vector<float>& outFreq, std::vector<float>& outMag);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
