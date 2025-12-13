#pragma once
#include "JuceIncludes.h"
#include <vector>
#include <map>
#include <memory>
#include <set>

// Individual measurement position
struct MeasurementPosition
{
    std::vector<float> frequencies;
    std::vector<float> magnitude;
    bool enabled = true;
    juce::String positionName;  // "P1", "P2", etc.
};

// Channel with multiple measurement positions
struct ChannelData
{
    juce::String name;           // "FL", "FR", etc.
    juce::String displayName;    // "Front Left"
    std::vector<MeasurementPosition> positions;
    juce::Colour color;
    bool hasData = false;
    int gridRow = -1;
    int gridCol = -1;
    
    // Computed average (from enabled positions)
    std::vector<float> avgFrequencies;
    std::vector<float> avgMagnitude;
    
    void computeAverage();
};

// PEQ Filter band
struct PEQFilter
{
    enum class Type { None, PeakingEQ, LowShelf, HighShelf, LowPass, HighPass };
    Type type = Type::None;
    float frequency = 1000.0f;   // Hz (10 to 20000)
    float gain = 0.0f;           // dB (-24 to +24)
    float q = 1.414f;            // Q factor (0.1 to 30)
    bool enabled = false;
    
    // Calculate filter response at given frequency
    float getResponseAt(float freq) const;
};

// Target curve parameters (REW-style comprehensive)
struct TargetCurve
{
    // Target type
    enum class TargetType { FullRange, BassLimited, Subwoofer };
    TargetType type = TargetType::FullRange;
    
    // Reference level (overall SPL)
    float levelDb = 75.0f;                // Target Level (dB SPL) - 0 to 150
    
    // LF Cutoff (high-pass for speakers / extension for subs)
    float lfCutoffFreq = 10.0f;           // 10 to 500 Hz
    float lfCutoffSlope = 24.0f;          // 6, 12, 18, 24, 48 dB/oct
    
    // Bass Management (for bass limited speakers)
    float bassManagementFreq = 80.0f;     // 40 to 200 Hz
    float bassManagementSlope = 24.0f;    // dB/oct
    
    // LF Rise (room curve / bass boost)
    bool addRoomCurve = true;
    float lfRiseStartFreq = 200.0f;       // 10 to 20000 Hz
    float lfRiseEndFreq = 20.0f;          // 10 to 20000 Hz  
    float lfRiseSlopePerOct = 1.0f;       // 0 to 6 dB/octave
    
    // HF Fall (treble rolloff)
    float hfFallStartFreq = 8000.0f;      // 10 to 20000 Hz
    float hfFallSlopePerOct = 1.5f;       // 0 to 6 dB/octave
    
    // Generate curve points
    std::vector<float> generateCurve(const std::vector<float>& frequencies) const;
};

// Per-channel EQ settings  
struct ChannelEQ
{
    TargetCurve target;
    std::array<PEQFilter, 12> filters;    // 12 PEQ bands per channel
    float matchRangeLow = 16.0f;          // Match range for auto-EQ (10 to 20000)
    float matchRangeHigh = 200.0f;        // (10 to 20000)
    float maxBoost = 3.0f;                // Max boost in dB (0 to 24)
    float maxCut = 12.0f;                 // Max cut in dB (0 to 24)
    bool useTargetCurve = true;
};

// Crossover/blending settings
struct CrossoverSettings
{
    float crossoverFreq = 80.0f;          // Main crossover frequency (40-200)
    float crossoverSlope = 24.0f;         // Slope in dB/octave
    
    // Correction range curtains (Dirac-style)
    float lfCurtainFreq = 10.0f;          // Below this: no correction (10-500)
    float hfCurtainFreq = 20000.0f;       // Above this: no correction (1000-20000)
};

class MainComponent : public juce::Component,
                      public juce::FileDragAndDropTarget
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    // UI
    std::unique_ptr<juce::TextButton> loadMqxBtn;
    std::unique_ptr<juce::TextButton> loadTxtBtn;
    std::unique_ptr<juce::TextButton> clearBtn;
    std::unique_ptr<juce::ComboBox> smoothingBox;
    std::unique_ptr<juce::TextButton> enableAllBtn;
    std::unique_ptr<juce::TextButton> disableAllBtn;
    std::unique_ptr<juce::Label> titleLabel;
    std::unique_ptr<juce::Label> statusLabel;
    std::unique_ptr<juce::Label> selectedInfoLabel;
    std::unique_ptr<juce::FileChooser> fileChooser;
    
    // Tab buttons
    std::unique_ptr<juce::TextButton> tabResponse;
    std::unique_ptr<juce::TextButton> tabCurves;
    int activeTab = 0;  // 0 = Response, 1 = Curves
    
    // === CURVES TAB UI (REW-style) ===
    // Target Settings Panel
    std::unique_ptr<juce::ComboBox> targetTypeBox;         // Full Range, Bass Limited, Subwoofer
    std::unique_ptr<juce::Slider> lfCutoffSlider;          // 10-500 Hz
    std::unique_ptr<juce::ComboBox> lfSlopeBox;            // 6,12,18,24,48 dB/oct
    std::unique_ptr<juce::ToggleButton> addRoomCurveToggle;
    std::unique_ptr<juce::Slider> lfRiseStartSlider;       // 10-20000 Hz
    std::unique_ptr<juce::Slider> lfRiseEndSlider;         // 10-20000 Hz  
    std::unique_ptr<juce::Slider> lfRiseSlopeSlider;       // 0-6 dB/oct
    std::unique_ptr<juce::Slider> hfFallStartSlider;       // 10-20000 Hz
    std::unique_ptr<juce::Slider> hfFallSlopeSlider;       // 0-6 dB/oct
    std::unique_ptr<juce::Slider> targetLevelSlider;       // 0-150 dB SPL
    
    // Crossover Panel
    std::unique_ptr<juce::Slider> crossoverFreqSlider;     // 40-200 Hz
    std::unique_ptr<juce::ComboBox> crossoverSlopeBox;     // 12,18,24,48 dB/oct
    
    // Correction Range (Curtains)
    std::unique_ptr<juce::Slider> lfCurtainSlider;         // 10-500 Hz
    std::unique_ptr<juce::Slider> hfCurtainSlider;         // 1000-20000 Hz
    
    // Filter Tasks Panel  
    std::unique_ptr<juce::Slider> matchRangeLowSlider;     // 10-20000 Hz
    std::unique_ptr<juce::Slider> matchRangeHighSlider;    // 10-20000 Hz
    std::unique_ptr<juce::Slider> maxBoostSlider;          // 0-24 dB
    std::unique_ptr<juce::Slider> maxCutSlider;            // 0-24 dB
    
    // Labels
    std::unique_ptr<juce::Label> targetSettingsLabel;
    std::unique_ptr<juce::Label> roomCurveLabel;
    std::unique_ptr<juce::Label> crossoverLabel;
    std::unique_ptr<juce::Label> filterTasksLabel;
    std::unique_ptr<juce::Label> curvesChannelLabel;       // Shows selected channel name
    
    // EQ data - per channel (stored separately for each speaker)
    std::map<juce::String, ChannelEQ> channelEQ;
    juce::String curvesSelectedChannel;  // Currently selected channel in curves tab
    
    // Global crossover settings
    CrossoverSettings crossover;
    
    // Dragging state for curves tab
    enum class DragTarget { None, LFCurtain, HFCurtain, Crossover, TargetLevel };
    DragTarget currentDrag = DragTarget::None;
    juce::Rectangle<int> curvesGraphArea;  // Graph area for curves tab
    
    // Position toggle buttons for selected channel
    std::vector<std::unique_ptr<juce::ToggleButton>> positionToggles;
    
    // Data
    std::map<juce::String, ChannelData> channels;  // keyed by designation
    juce::String selectedChannel;
    juce::Rectangle<int> graphArea;
    juce::Rectangle<int> layoutArea;
    
    // Cursor
    float cursorFreq = 0;
    float cursorDb = 0;
    bool cursorInGraph = false;
    
    // Smoothing
    int smoothingOctave = 0;  // 0=none, 3=1/3, 6=1/6, 12=1/12, 24=1/24
    
    // Y-axis auto-scale
    float yAxisMin = 50.0f;   // SPL min
    float yAxisMax = 100.0f;  // SPL max
    void calculateYAxisRange();
    void updateTabButtons();
    
    // Speaker layout positions
    struct SpeakerLayoutPos { int row; int col; const char* name; const char* display; };
    static const SpeakerLayoutPos kLayoutPositions[];
    static const int kLayoutRows = 7;
    static const int kLayoutCols = 5;
    
    // Methods
    void loadMqxFile();
    void loadTxtFile();
    void clearAllData();
    void parseMqxFile(const juce::File& file);
    void parseTxtFile(const juce::File& file);
    void selectChannel(const juce::String& name);
    void updatePositionToggles();
    void onPositionToggled(int index);
    void enableAllPositions();
    void disableAllPositions();
    void applySmoothing(std::vector<float>& mag, const std::vector<float>& freq, int octaveFraction);
    
    // Drawing
    void drawSpeakerLayout(juce::Graphics& g);
    void drawGraph(juce::Graphics& g);
    void drawCurvesTab(juce::Graphics& g);
    void drawCurve(juce::Graphics& g, const std::vector<float>& freq, const std::vector<float>& mag,
                   juce::Colour color, float thickness, bool dashed = false);
    void drawSelectedChannelInfo(juce::Graphics& g);
    void drawTargetCurve(juce::Graphics& g, const TargetCurve& curve, juce::Colour color, bool isSub);
    void drawCurtains(juce::Graphics& g);
    void drawCrossover(juce::Graphics& g);
    
    // Curves tab
    void initCurvesTabControls();
    void updateCurvesFromSliders();
    void layoutCurvesTabControls();
    std::vector<float> getStandardFrequencies() const;
    void selectChannelForCurves(const juce::String& name);
    ChannelEQ& getOrCreateChannelEQ(const juce::String& name);
    
    float freqToX(float freq);
    float dbToY(float db);
    float xToFreq(float x);
    float yToDb(float y);
    
    // Helpers
    std::vector<uint8_t> base64Decode(const juce::String& input);
    void initializeChannelLayout();
    bool isSubwooferChannel(const juce::String& name) const;
    void collectMeasurementsForCurvesTab(std::vector<float>& spkFreqs, std::vector<float>& spkMag,
                                          std::vector<float>& subFreqs, std::vector<float>& subMag);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
