#include "MainComponent.h"
#include <cmath>
#include <algorithm>
#include <cstring>
#include <set>
#include <map>

// Colors
namespace Colors {
    const juce::Colour bg(0xFF0D1117);
    const juce::Colour panel(0xFF161B22);
    const juce::Colour panelLight(0xFF1C2128);
    const juce::Colour border(0xFF30363D);
    const juce::Colour text(0xFFE6EDF3);
    const juce::Colour textDim(0xFF8B949E);
    const juce::Colour accent(0xFF238636);
    const juce::Colour grid(0xFF21262D);
    const juce::Colour graphBg(0xFF0D1117);
}

static const juce::Colour kChannelColors[] = {
    juce::Colour(0xFF58A6FF), juce::Colour(0xFF7EE787), juce::Colour(0xFFFFAB70),
    juce::Colour(0xFFD2A8FF), juce::Colour(0xFFFF7B72), juce::Colour(0xFF79C0FF),
    juce::Colour(0xFFF0B72F), juce::Colour(0xFF56D4DD), juce::Colour(0xFFEC6547),
    juce::Colour(0xFF8BC34A), juce::Colour(0xFFE91E63), juce::Colour(0xFF00BCD4),
};

// Speaker layout: row, col, designation, display name
const MainComponent::SpeakerLayoutPos MainComponent::kLayoutPositions[] = {
    {0, 0, "SW1", "Sub 1"},   {0, 2, "C", "Center"},     {0, 4, "SW2", "Sub 2"},
    {1, 0, "FL", "Front L"},  {1, 4, "FR", "Front R"},
    {2, 0, "FWL", "Wide L"},  {2, 1, "TFL", "Top FL"},  {2, 3, "TFR", "Top FR"},  {2, 4, "FWR", "Wide R"},
    {3, 0, "SL", "Surr L"},   {3, 1, "TML", "Top ML"},   {3, 3, "TMR", "Top MR"},   {3, 4, "SR", "Surr R"},
    {4, 1, "TRL", "Top RL"},  {4, 3, "TRR", "Top RR"},
    {5, 0, "SW3", "Sub 3"},   {5, 1, "SBL", "Back L"},   {5, 3, "SBR", "Back R"},   {5, 4, "SW4", "Sub 4"},
    // Front Height speakers (Auro-3D) - row 6
    {6, 1, "FHL", "Frt Ht L"}, {6, 3, "FHR", "Frt Ht R"},
    // Surround Height (Auro-3D)
    {6, 0, "SHL", "Sur Ht L"}, {6, 4, "SHR", "Sur Ht R"},
};

void ChannelData::computeAverage()
{
    avgFrequencies.clear();
    avgMagnitude.clear();
    
    // Collect enabled positions
    std::vector<const MeasurementPosition*> enabled;
    for (const auto& pos : positions)
        if (pos.enabled && !pos.frequencies.empty())
            enabled.push_back(&pos);
    
    if (enabled.empty()) return;
    
    // Use first enabled position's frequencies as reference
    avgFrequencies = enabled[0]->frequencies;
    avgMagnitude.resize(avgFrequencies.size(), 0.0f);
    
    // Average magnitudes
    for (size_t i = 0; i < avgFrequencies.size(); ++i)
    {
        float sum = 0;
        int count = 0;
        for (auto* pos : enabled)
        {
            if (i < pos->magnitude.size())
            {
                sum += pos->magnitude[i];
                count++;
            }
        }
        avgMagnitude[i] = count > 0 ? sum / count : 0;
    }
}

// PEQ Filter response at frequency
float PEQFilter::getResponseAt(float freq) const
{
    if (type == Type::None || !enabled || std::abs(gain) < 0.01f)
        return 0.0f;
    
    float w = freq / frequency;
    float response = 0.0f;
    
    switch (type)
    {
        case Type::PeakingEQ:
        {
            // Parametric EQ bell curve
            float bw = 1.0f / q;  // bandwidth in octaves approximation
            float octaveDiff = std::log2(std::max(w, 0.001f));
            response = gain * std::exp(-octaveDiff * octaveDiff / (2.0f * bw * bw));
            break;
        }
        case Type::LowShelf:
        {
            if (freq < frequency)
                response = gain;
            else
            {
                float octavesAbove = std::log2(freq / frequency);
                float transitionOct = 1.0f / std::max(q, 0.5f);
                response = gain * std::max(0.0f, 1.0f - octavesAbove / transitionOct);
            }
            break;
        }
        case Type::HighShelf:
        {
            if (freq > frequency)
                response = gain;
            else
            {
                float octavesBelow = std::log2(frequency / std::max(freq, 1.0f));
                float transitionOct = 1.0f / std::max(q, 0.5f);
                response = gain * std::max(0.0f, 1.0f - octavesBelow / transitionOct);
            }
            break;
        }
        case Type::LowPass:
        {
            if (freq > frequency)
            {
                float octavesAbove = std::log2(freq / frequency);
                response = -gain * octavesAbove;  // gain = slope in dB/oct
            }
            break;
        }
        case Type::HighPass:
        {
            if (freq < frequency)
            {
                float octavesBelow = std::log2(frequency / std::max(freq, 1.0f));
                response = -gain * octavesBelow;  // gain = slope in dB/oct
            }
            break;
        }
        default:
            break;
    }
    
    return response;
}

// Generate target curve at given frequencies (REW-style)
std::vector<float> TargetCurve::generateCurve(const std::vector<float>& frequencies) const
{
    std::vector<float> result(frequencies.size());
    
    for (size_t i = 0; i < frequencies.size(); ++i)
    {
        float freq = frequencies[i];
        float db = levelDb;
        
        // LF Cutoff (high-pass rolloff)
        if (freq < lfCutoffFreq && lfCutoffFreq > 1.0f)
        {
            float octavesBelow = std::log2(lfCutoffFreq / std::max(freq, 1.0f));
            db -= lfCutoffSlope * octavesBelow;
        }
        
        // Room Curve / LF Rise (bass boost)
        if (addRoomCurve && lfRiseSlopePerOct > 0.01f)
        {
            if (freq < lfRiseStartFreq)
            {
                // Below LF Rise Start: apply slope
                float octavesBelow = std::log2(lfRiseStartFreq / std::max(freq, 1.0f));
                
                // Calculate max rise at LF Rise End
                float maxRiseOctaves = std::log2(lfRiseStartFreq / std::max(lfRiseEndFreq, 1.0f));
                float maxRise = lfRiseSlopePerOct * maxRiseOctaves;
                
                // Apply proportional rise, capped at max
                float rise = lfRiseSlopePerOct * octavesBelow;
                db += std::min(rise, maxRise);
            }
        }
        
        // HF Fall (treble rolloff)
        if (hfFallSlopePerOct > 0.01f && freq > hfFallStartFreq)
        {
            float octavesAbove = std::log2(freq / hfFallStartFreq);
            db -= hfFallSlopePerOct * octavesAbove;
        }
        
        result[i] = db;
    }
    
    return result;
}

MainComponent::MainComponent()
{
    // Title
    titleLabel = std::make_unique<juce::Label>();
    titleLabel->setText("Genesis Redux", juce::dontSendNotification);
    titleLabel->setFont(juce::Font(24.0f).boldened());
    titleLabel->setColour(juce::Label::textColourId, Colors::text);
    addAndMakeVisible(titleLabel.get());
    
    // Load buttons
    loadMqxBtn = std::make_unique<juce::TextButton>("Load MQX");
    loadMqxBtn->setColour(juce::TextButton::buttonColourId, Colors::accent);
    loadMqxBtn->onClick = [this] { loadMqxFile(); };
    addAndMakeVisible(loadMqxBtn.get());
    
    loadTxtBtn = std::make_unique<juce::TextButton>("Load TXT");
    loadTxtBtn->setColour(juce::TextButton::buttonColourId, Colors::panel);
    loadTxtBtn->onClick = [this] { loadTxtFile(); };
    addAndMakeVisible(loadTxtBtn.get());
    
    clearBtn = std::make_unique<juce::TextButton>("Clear");
    clearBtn->setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF8B0000));
    clearBtn->onClick = [this] { clearAllData(); };
    addAndMakeVisible(clearBtn.get());
    
    statusLabel = std::make_unique<juce::Label>();
    statusLabel->setColour(juce::Label::textColourId, Colors::textDim);
    statusLabel->setFont(juce::Font(11.0f));
    addAndMakeVisible(statusLabel.get());
    
    // Smoothing
    smoothingBox = std::make_unique<juce::ComboBox>();
    smoothingBox->addItem("No Smoothing", 1);
    smoothingBox->addItem("1/24 Octave", 2);
    smoothingBox->addItem("1/12 Octave", 3);
    smoothingBox->addItem("1/6 Octave", 4);
    smoothingBox->addItem("1/3 Octave", 5);
    smoothingBox->setSelectedId(1);
    smoothingBox->onChange = [this] {
        int sel = smoothingBox->getSelectedId();
        smoothingOctave = (sel == 1) ? 0 : (sel == 2) ? 24 : (sel == 3) ? 12 : (sel == 4) ? 6 : 3;
        repaint();
    };
    addAndMakeVisible(smoothingBox.get());
    
    // Enable/Disable all
    enableAllBtn = std::make_unique<juce::TextButton>("Enable All");
    enableAllBtn->setColour(juce::TextButton::buttonColourId, Colors::panel);
    enableAllBtn->onClick = [this] { enableAllPositions(); };
    addAndMakeVisible(enableAllBtn.get());
    
    disableAllBtn = std::make_unique<juce::TextButton>("Disable All");
    disableAllBtn->setColour(juce::TextButton::buttonColourId, Colors::panel);
    disableAllBtn->onClick = [this] { disableAllPositions(); };
    addAndMakeVisible(disableAllBtn.get());
    
    // Selected channel info
    selectedInfoLabel = std::make_unique<juce::Label>();
    selectedInfoLabel->setColour(juce::Label::textColourId, Colors::textDim);
    selectedInfoLabel->setFont(juce::Font(12.0f));
    addAndMakeVisible(selectedInfoLabel.get());
    
    // Tab buttons
    tabResponse = std::make_unique<juce::TextButton>("Response");
    tabResponse->setColour(juce::TextButton::buttonColourId, Colors::accent);
    tabResponse->onClick = [this] { activeTab = 0; updateTabButtons(); repaint(); };
    addAndMakeVisible(tabResponse.get());
    
    tabCurves = std::make_unique<juce::TextButton>("Curves");
    tabCurves->setColour(juce::TextButton::buttonColourId, Colors::panel);
    tabCurves->onClick = [this] { 
        activeTab = 1; 
        updateTabButtons();
        // Use currently selected channel for curves tab
        if (!selectedChannel.isEmpty())
            selectChannelForCurves(selectedChannel);
        repaint(); 
    };
    addAndMakeVisible(tabCurves.get());
    
    initializeChannelLayout();
    initCurvesTabControls();
    
    // Initialize global crossover defaults
    crossover.crossoverFreq = 80.0f;
    crossover.crossoverSlope = 24.0f;
    crossover.lfCurtainFreq = 10.0f;
    crossover.hfCurtainFreq = 20000.0f;
    
    setSize(1500, 900);
}

MainComponent::~MainComponent() {}

void MainComponent::initializeChannelLayout()
{
    // Pre-create all possible channel positions with colors
    int colorIdx = 0;
    for (const auto& pos : kLayoutPositions)
    {
        ChannelData ch;
        ch.name = pos.name;
        ch.displayName = pos.display;
        ch.gridRow = pos.row;
        ch.gridCol = pos.col;
        ch.color = kChannelColors[colorIdx++ % 12];
        ch.hasData = false;
        channels[pos.name] = ch;
    }
}

void MainComponent::initCurvesTabControls()
{
    auto setupSlider = [this](std::unique_ptr<juce::Slider>& slider, double min, double max, double interval, double initial, const juce::String& suffix, const juce::String& tooltip) {
        slider = std::make_unique<juce::Slider>(juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
        slider->setRange(min, max, interval);
        slider->setValue(initial);
        slider->setTextValueSuffix(suffix);
        slider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 20);
        slider->setColour(juce::Slider::backgroundColourId, Colors::panelLight);
        slider->setColour(juce::Slider::trackColourId, Colors::accent);
        slider->setColour(juce::Slider::thumbColourId, Colors::text);
        slider->setColour(juce::Slider::textBoxTextColourId, Colors::text);
        slider->setColour(juce::Slider::textBoxBackgroundColourId, Colors::panel);
        slider->setColour(juce::Slider::textBoxOutlineColourId, Colors::border);
        slider->setTooltip(tooltip);
        slider->onValueChange = [this] { updateCurvesFromSliders(); repaint(); };
        addAndMakeVisible(slider.get());
    };
    
    auto setupLabel = [this](std::unique_ptr<juce::Label>& label, const juce::String& text, bool bold = false, int fontSize = 11) {
        label = std::make_unique<juce::Label>("", text);
        label->setColour(juce::Label::textColourId, bold ? Colors::text : Colors::textDim);
        label->setFont(juce::Font((float)fontSize).boldened());
        addAndMakeVisible(label.get());
    };
    
    // === TARGET SETTINGS SECTION ===
    setupLabel(targetSettingsLabel, "TARGET SETTINGS", true, 12);
    
    // Target Type dropdown
    targetTypeBox = std::make_unique<juce::ComboBox>();
    targetTypeBox->addItem("Full Range Speaker", 1);
    targetTypeBox->addItem("Bass Limited (Small)", 2);
    targetTypeBox->addItem("Subwoofer", 3);
    targetTypeBox->setSelectedId(1);
    targetTypeBox->setColour(juce::ComboBox::backgroundColourId, Colors::panel);
    targetTypeBox->setColour(juce::ComboBox::textColourId, Colors::text);
    targetTypeBox->setTooltip("Speaker type determines target curve shape");
    targetTypeBox->onChange = [this] { updateCurvesFromSliders(); repaint(); };
    addAndMakeVisible(targetTypeBox.get());
    
    // LF Cutoff (10-500 Hz)
    setupSlider(lfCutoffSlider, 10.0, 500.0, 1.0, 10.0, " Hz", "LF Cutoff - where response rolls off");
    
    // LF Slope dropdown
    lfSlopeBox = std::make_unique<juce::ComboBox>();
    lfSlopeBox->addItem("6 dB/oct", 1);
    lfSlopeBox->addItem("12 dB/oct", 2);
    lfSlopeBox->addItem("18 dB/oct", 3);
    lfSlopeBox->addItem("24 dB/oct", 4);
    lfSlopeBox->addItem("48 dB/oct", 5);
    lfSlopeBox->setSelectedId(4);  // 24 dB/oct default
    lfSlopeBox->setColour(juce::ComboBox::backgroundColourId, Colors::panel);
    lfSlopeBox->setColour(juce::ComboBox::textColourId, Colors::text);
    lfSlopeBox->setTooltip("LF cutoff slope");
    lfSlopeBox->onChange = [this] { updateCurvesFromSliders(); repaint(); };
    addAndMakeVisible(lfSlopeBox.get());
    
    // === ROOM CURVE SECTION ===
    setupLabel(roomCurveLabel, "ROOM CURVE", true, 12);
    
    addRoomCurveToggle = std::make_unique<juce::ToggleButton>("Add Room Curve");
    addRoomCurveToggle->setToggleState(true, juce::dontSendNotification);
    addRoomCurveToggle->setColour(juce::ToggleButton::textColourId, Colors::text);
    addRoomCurveToggle->setColour(juce::ToggleButton::tickColourId, Colors::accent);
    addRoomCurveToggle->setTooltip("Enable LF rise / HF fall for house curve");
    addRoomCurveToggle->onClick = [this] { updateCurvesFromSliders(); repaint(); };
    addAndMakeVisible(addRoomCurveToggle.get());
    
    // LF Rise parameters (10-20000 Hz, 0-6 dB/oct)
    setupSlider(lfRiseStartSlider, 10.0, 20000.0, 1.0, 200.0, " Hz", "LF Rise Start - where bass boost begins");
    setupSlider(lfRiseEndSlider, 10.0, 20000.0, 1.0, 20.0, " Hz", "LF Rise End - where bass boost reaches maximum");
    setupSlider(lfRiseSlopeSlider, 0.0, 6.0, 0.1, 1.0, " dB/oct", "LF Rise Slope - bass boost rate");
    
    // HF Fall parameters
    setupSlider(hfFallStartSlider, 10.0, 20000.0, 1.0, 8000.0, " Hz", "HF Fall Start - where treble rolloff begins");
    setupSlider(hfFallSlopeSlider, 0.0, 6.0, 0.1, 1.5, " dB/oct", "HF Fall Slope - treble rolloff rate");
    
    // Target Level (0-150 dB SPL)
    setupSlider(targetLevelSlider, 0.0, 150.0, 0.5, 75.0, " dB", "Target Level (dB SPL) - reference level");
    
    // === CROSSOVER SECTION ===
    setupLabel(crossoverLabel, "CROSSOVER / BASS MGMT", true, 12);
    
    setupSlider(crossoverFreqSlider, 40.0, 200.0, 1.0, 80.0, " Hz", "Crossover frequency between speakers and sub");
    
    crossoverSlopeBox = std::make_unique<juce::ComboBox>();
    crossoverSlopeBox->addItem("12 dB/oct", 1);
    crossoverSlopeBox->addItem("18 dB/oct", 2);
    crossoverSlopeBox->addItem("24 dB/oct (LR)", 3);
    crossoverSlopeBox->addItem("48 dB/oct", 4);
    crossoverSlopeBox->setSelectedId(3);
    crossoverSlopeBox->setColour(juce::ComboBox::backgroundColourId, Colors::panel);
    crossoverSlopeBox->setColour(juce::ComboBox::textColourId, Colors::text);
    crossoverSlopeBox->setTooltip("Crossover slope");
    crossoverSlopeBox->onChange = [this] { updateCurvesFromSliders(); repaint(); };
    addAndMakeVisible(crossoverSlopeBox.get());
    
    // Correction range curtains (10-20000 Hz)
    setupSlider(lfCurtainSlider, 10.0, 500.0, 1.0, 10.0, " Hz", "LF Correction Limit - no EQ below this");
    setupSlider(hfCurtainSlider, 1000.0, 20000.0, 100.0, 20000.0, " Hz", "HF Correction Limit - no EQ above this");
    
    // === FILTER TASKS SECTION ===
    setupLabel(filterTasksLabel, "FILTER TASKS", true, 12);
    
    // Match range (10-20000 Hz)
    setupSlider(matchRangeLowSlider, 10.0, 20000.0, 1.0, 16.0, " Hz", "Match Range Low - start of EQ region");
    setupSlider(matchRangeHighSlider, 10.0, 20000.0, 1.0, 200.0, " Hz", "Match Range High - end of EQ region");
    
    // Max boost/cut (0-24 dB)
    setupSlider(maxBoostSlider, 0.0, 24.0, 0.5, 3.0, " dB", "Maximum boost per filter");
    setupSlider(maxCutSlider, 0.0, 24.0, 0.5, 12.0, " dB", "Maximum cut per filter");
    
    // Selected channel label
    setupLabel(curvesChannelLabel, "No channel selected", true, 14);
    
    layoutCurvesTabControls();
}

void MainComponent::selectChannelForCurves(const juce::String& name)
{
    curvesSelectedChannel = name;
    
    // Update channel label
    if (curvesChannelLabel)
    {
        if (name.isEmpty())
            curvesChannelLabel->setText("No channel selected", juce::dontSendNotification);
        else if (channels.find(name) != channels.end())
            curvesChannelLabel->setText(channels[name].displayName + " (" + name + ")", juce::dontSendNotification);
        else
            curvesChannelLabel->setText(name, juce::dontSendNotification);
    }
    
    // Load this channel's EQ settings into UI
    if (!name.isEmpty())
    {
        auto& eq = getOrCreateChannelEQ(name);
        
        // Update sliders from channel's target
        if (targetLevelSlider) targetLevelSlider->setValue(eq.target.levelDb, juce::dontSendNotification);
        if (lfCutoffSlider) lfCutoffSlider->setValue(eq.target.lfCutoffFreq, juce::dontSendNotification);
        if (addRoomCurveToggle) addRoomCurveToggle->setToggleState(eq.target.addRoomCurve, juce::dontSendNotification);
        if (lfRiseStartSlider) lfRiseStartSlider->setValue(eq.target.lfRiseStartFreq, juce::dontSendNotification);
        if (lfRiseEndSlider) lfRiseEndSlider->setValue(eq.target.lfRiseEndFreq, juce::dontSendNotification);
        if (lfRiseSlopeSlider) lfRiseSlopeSlider->setValue(eq.target.lfRiseSlopePerOct, juce::dontSendNotification);
        if (hfFallStartSlider) hfFallStartSlider->setValue(eq.target.hfFallStartFreq, juce::dontSendNotification);
        if (hfFallSlopeSlider) hfFallSlopeSlider->setValue(eq.target.hfFallSlopePerOct, juce::dontSendNotification);
        if (matchRangeLowSlider) matchRangeLowSlider->setValue(eq.matchRangeLow, juce::dontSendNotification);
        if (matchRangeHighSlider) matchRangeHighSlider->setValue(eq.matchRangeHigh, juce::dontSendNotification);
        if (maxBoostSlider) maxBoostSlider->setValue(eq.maxBoost, juce::dontSendNotification);
        if (maxCutSlider) maxCutSlider->setValue(eq.maxCut, juce::dontSendNotification);
        
        // Set target type
        if (targetTypeBox)
        {
            int typeId = 1;
            if (eq.target.type == TargetCurve::TargetType::BassLimited) typeId = 2;
            else if (eq.target.type == TargetCurve::TargetType::Subwoofer) typeId = 3;
            targetTypeBox->setSelectedId(typeId, juce::dontSendNotification);
        }
        
        // Set slope boxes
        if (lfSlopeBox)
        {
            int slopeId = 4;  // default 24
            if (eq.target.lfCutoffSlope <= 6) slopeId = 1;
            else if (eq.target.lfCutoffSlope <= 12) slopeId = 2;
            else if (eq.target.lfCutoffSlope <= 18) slopeId = 3;
            else if (eq.target.lfCutoffSlope <= 24) slopeId = 4;
            else slopeId = 5;
            lfSlopeBox->setSelectedId(slopeId, juce::dontSendNotification);
        }
    }
    
    repaint();
}

ChannelEQ& MainComponent::getOrCreateChannelEQ(const juce::String& name)
{
    if (channelEQ.find(name) == channelEQ.end())
    {
        // Create default EQ for this channel
        ChannelEQ eq;
        
        // Set defaults based on channel type
        if (isSubwooferChannel(name))
        {
            eq.target.type = TargetCurve::TargetType::Subwoofer;
            eq.target.levelDb = 78.0f;
            eq.target.lfCutoffFreq = 15.0f;
            eq.target.lfRiseStartFreq = 80.0f;
            eq.target.lfRiseEndFreq = 20.0f;
            eq.target.lfRiseSlopePerOct = 2.0f;
            eq.target.hfFallStartFreq = 80.0f;
            eq.target.hfFallSlopePerOct = 24.0f;  // Sub rolls off at xover
            eq.matchRangeLow = 16.0f;
            eq.matchRangeHigh = 120.0f;
        }
        else
        {
            eq.target.type = TargetCurve::TargetType::FullRange;
            eq.target.levelDb = 75.0f;
            eq.target.lfCutoffFreq = 10.0f;
            eq.target.lfRiseStartFreq = 200.0f;
            eq.target.lfRiseEndFreq = 20.0f;
            eq.target.lfRiseSlopePerOct = 1.0f;
            eq.target.hfFallStartFreq = 8000.0f;
            eq.target.hfFallSlopePerOct = 1.5f;
            eq.matchRangeLow = 16.0f;
            eq.matchRangeHigh = 500.0f;
        }
        
        channelEQ[name] = eq;
    }
    return channelEQ[name];
}

void MainComponent::updateCurvesFromSliders()
{
    // Save to currently selected channel
    if (!curvesSelectedChannel.isEmpty())
    {
        auto& eq = getOrCreateChannelEQ(curvesSelectedChannel);
        
        // Target type
        int typeId = targetTypeBox ? targetTypeBox->getSelectedId() : 1;
        eq.target.type = (typeId == 2) ? TargetCurve::TargetType::BassLimited :
                         (typeId == 3) ? TargetCurve::TargetType::Subwoofer :
                                         TargetCurve::TargetType::FullRange;
        
        // Target level
        eq.target.levelDb = targetLevelSlider ? (float)targetLevelSlider->getValue() : 75.0f;
        
        // LF cutoff
        eq.target.lfCutoffFreq = lfCutoffSlider ? (float)lfCutoffSlider->getValue() : 10.0f;
        
        // LF slope
        int slopeId = lfSlopeBox ? lfSlopeBox->getSelectedId() : 4;
        eq.target.lfCutoffSlope = (slopeId == 1) ? 6.0f : (slopeId == 2) ? 12.0f : (slopeId == 3) ? 18.0f : (slopeId == 4) ? 24.0f : 48.0f;
        
        // Room curve
        eq.target.addRoomCurve = addRoomCurveToggle ? addRoomCurveToggle->getToggleState() : true;
        eq.target.lfRiseStartFreq = lfRiseStartSlider ? (float)lfRiseStartSlider->getValue() : 200.0f;
        eq.target.lfRiseEndFreq = lfRiseEndSlider ? (float)lfRiseEndSlider->getValue() : 20.0f;
        eq.target.lfRiseSlopePerOct = lfRiseSlopeSlider ? (float)lfRiseSlopeSlider->getValue() : 1.0f;
        eq.target.hfFallStartFreq = hfFallStartSlider ? (float)hfFallStartSlider->getValue() : 8000.0f;
        eq.target.hfFallSlopePerOct = hfFallSlopeSlider ? (float)hfFallSlopeSlider->getValue() : 1.5f;
        
        // Filter tasks
        eq.matchRangeLow = matchRangeLowSlider ? (float)matchRangeLowSlider->getValue() : 16.0f;
        eq.matchRangeHigh = matchRangeHighSlider ? (float)matchRangeHighSlider->getValue() : 200.0f;
        eq.maxBoost = maxBoostSlider ? (float)maxBoostSlider->getValue() : 3.0f;
        eq.maxCut = maxCutSlider ? (float)maxCutSlider->getValue() : 12.0f;
    }
    
    // Global crossover settings
    crossover.crossoverFreq = crossoverFreqSlider ? (float)crossoverFreqSlider->getValue() : 80.0f;
    int xoverSlopeId = crossoverSlopeBox ? crossoverSlopeBox->getSelectedId() : 3;
    crossover.crossoverSlope = (xoverSlopeId == 1) ? 12.0f : (xoverSlopeId == 2) ? 18.0f : (xoverSlopeId == 3) ? 24.0f : 48.0f;
    crossover.lfCurtainFreq = lfCurtainSlider ? (float)lfCurtainSlider->getValue() : 10.0f;
    crossover.hfCurtainFreq = hfCurtainSlider ? (float)hfCurtainSlider->getValue() : 20000.0f;
}

void MainComponent::layoutCurvesTabControls()
{
    bool showCurves = (activeTab == 1);
    
    // Helper to set visibility
    auto setVis = [showCurves](juce::Component* c) { if (c) c->setVisible(showCurves); };
    
    // All curves controls
    setVis(targetSettingsLabel.get());
    setVis(targetTypeBox.get());
    setVis(lfCutoffSlider.get());
    setVis(lfSlopeBox.get());
    setVis(roomCurveLabel.get());
    setVis(addRoomCurveToggle.get());
    setVis(lfRiseStartSlider.get());
    setVis(lfRiseEndSlider.get());
    setVis(lfRiseSlopeSlider.get());
    setVis(hfFallStartSlider.get());
    setVis(hfFallSlopeSlider.get());
    setVis(targetLevelSlider.get());
    setVis(crossoverLabel.get());
    setVis(crossoverFreqSlider.get());
    setVis(crossoverSlopeBox.get());
    setVis(lfCurtainSlider.get());
    setVis(hfCurtainSlider.get());
    setVis(filterTasksLabel.get());
    setVis(matchRangeLowSlider.get());
    setVis(matchRangeHighSlider.get());
    setVis(maxBoostSlider.get());
    setVis(maxCutSlider.get());
    setVis(curvesChannelLabel.get());
    
    if (!showCurves) return;
    
    // Layout: Graph on left (~65%), controls panel on right (~35%)
    int graphW = (int)(graphArea.getWidth() * 0.65f);
    int panelX = graphArea.getX() + graphW + 15;
    int panelW = graphArea.getRight() - panelX;
    
    curvesGraphArea = juce::Rectangle<int>(graphArea.getX(), graphArea.getY(), graphW, graphArea.getHeight());
    
    // Controls layout
    int y = graphArea.getY() + 5;
    int sliderH = 22;
    int comboH = 24;
    int labelH = 18;
    int gap = 3;
    int halfW = (panelW - 10) / 2;
    
    // Selected channel label at top
    curvesChannelLabel->setBounds(panelX, y, panelW, 20);
    y += 24;
    
    // TARGET SETTINGS
    targetSettingsLabel->setBounds(panelX, y, panelW, labelH);
    y += labelH + gap;
    
    targetTypeBox->setBounds(panelX, y, panelW, comboH);
    y += comboH + gap;
    
    lfCutoffSlider->setBounds(panelX, y, halfW, sliderH);
    lfSlopeBox->setBounds(panelX + halfW + 10, y, halfW, comboH);
    y += sliderH + gap;
    
    targetLevelSlider->setBounds(panelX, y, panelW, sliderH);
    y += sliderH + gap + 5;
    
    // ROOM CURVE
    roomCurveLabel->setBounds(panelX, y, panelW, labelH);
    y += labelH + gap;
    
    addRoomCurveToggle->setBounds(panelX, y, panelW, sliderH);
    y += sliderH + gap;
    
    lfRiseStartSlider->setBounds(panelX, y, halfW, sliderH);
    lfRiseEndSlider->setBounds(panelX + halfW + 10, y, halfW, sliderH);
    y += sliderH + gap;
    
    lfRiseSlopeSlider->setBounds(panelX, y, panelW, sliderH);
    y += sliderH + gap;
    
    hfFallStartSlider->setBounds(panelX, y, halfW, sliderH);
    hfFallSlopeSlider->setBounds(panelX + halfW + 10, y, halfW, sliderH);
    y += sliderH + gap + 5;
    
    // CROSSOVER
    crossoverLabel->setBounds(panelX, y, panelW, labelH);
    y += labelH + gap;
    
    crossoverFreqSlider->setBounds(panelX, y, halfW, sliderH);
    crossoverSlopeBox->setBounds(panelX + halfW + 10, y, halfW, comboH);
    y += sliderH + gap;
    
    lfCurtainSlider->setBounds(panelX, y, halfW, sliderH);
    hfCurtainSlider->setBounds(panelX + halfW + 10, y, halfW, sliderH);
    y += sliderH + gap + 5;
    
    // FILTER TASKS
    filterTasksLabel->setBounds(panelX, y, panelW, labelH);
    y += labelH + gap;
    
    matchRangeLowSlider->setBounds(panelX, y, halfW, sliderH);
    matchRangeHighSlider->setBounds(panelX + halfW + 10, y, halfW, sliderH);
    y += sliderH + gap;
    
    maxBoostSlider->setBounds(panelX, y, halfW, sliderH);
    maxCutSlider->setBounds(panelX + halfW + 10, y, halfW, sliderH);
}

bool MainComponent::isSubwooferChannel(const juce::String& name) const
{
    juce::String n = name.toUpperCase();
    return n.startsWith("SW") || n.startsWith("SUB") || n.startsWith("LFE");
}

void MainComponent::collectMeasurementsForCurvesTab(std::vector<float>& spkFreqs, std::vector<float>& spkMag,
                                                    std::vector<float>& subFreqs, std::vector<float>& subMag)
{
    spkFreqs.clear(); spkMag.clear();
    subFreqs.clear(); subMag.clear();
    
    // Collect all enabled measurements
    std::vector<std::pair<std::vector<float>*, std::vector<float>*>> spkData, subData;
    
    for (auto& [name, ch] : channels)
    {
        if (!ch.hasData || ch.avgFrequencies.empty()) continue;
        
        if (isSubwooferChannel(name))
        {
            if (subFreqs.empty())
            {
                subFreqs = ch.avgFrequencies;
                subMag = ch.avgMagnitude;
            }
            else
            {
                // Average with existing
                for (size_t i = 0; i < std::min(subMag.size(), ch.avgMagnitude.size()); ++i)
                    subMag[i] = (subMag[i] + ch.avgMagnitude[i]) / 2.0f;
            }
        }
        else
        {
            if (spkFreqs.empty())
            {
                spkFreqs = ch.avgFrequencies;
                spkMag = ch.avgMagnitude;
            }
            else
            {
                // Average with existing
                for (size_t i = 0; i < std::min(spkMag.size(), ch.avgMagnitude.size()); ++i)
                    spkMag[i] = (spkMag[i] + ch.avgMagnitude[i]) / 2.0f;
            }
        }
    }
}

std::vector<float> MainComponent::getStandardFrequencies() const
{
    std::vector<float> freqs;
    // Log-spaced from 15 Hz to 20 kHz
    for (int i = 0; i < 300; ++i)
    {
        float t = (float)i / 299.0f;
        freqs.push_back(15.0f * std::pow(20000.0f / 15.0f, t));
    }
    return freqs;
}

void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(Colors::bg);
    
    // Left panel
    g.setColour(Colors::panel);
    g.fillRoundedRectangle(15.0f, 60.0f, 280.0f, (float)getHeight() - 75.0f, 10.0f);
    
    // Section headers
    g.setColour(Colors::text);
    g.setFont(juce::Font(13.0f).boldened());
    g.drawText("SPEAKER LAYOUT", 25, 70, 200, 20, juce::Justification::left);
    
    drawSpeakerLayout(g);
    drawSelectedChannelInfo(g);
    
    // Draw based on active tab
    if (activeTab == 0)
    {
        drawGraph(g);
    }
    else
    {
        drawCurvesTab(g);
    }
}

void MainComponent::drawSpeakerLayout(juce::Graphics& g)
{
    int startX = 30;
    int startY = 95;
    int cellW = 46;
    int cellH = 36;
    
    // Draw listening position
    int lpX = startX + cellW * 2 + cellW/2;
    int lpY = startY + cellH * 3;
    g.setColour(Colors::border);
    g.drawRoundedRectangle((float)lpX - 10, (float)lpY - 6, 20, 12, 3, 1.5f);
    g.setColour(Colors::textDim);
    g.setFont(8.0f);
    g.drawText("LP", lpX - 10, lpY - 6, 20, 12, juce::Justification::centred);
    
    // Draw grid positions
    for (const auto& [name, ch] : channels)
    {
        if (ch.gridRow < 0) continue;  // Skip non-grid channels for now
        
        int x = startX + ch.gridCol * cellW;
        int y = startY + ch.gridRow * cellH;
        auto bounds = juce::Rectangle<float>((float)x, (float)y, (float)cellW - 3, (float)cellH - 4);
        
        bool isSelected = (name == selectedChannel);
        bool hasData = ch.hasData;
        
        // Background
        if (isSelected)
        {
            g.setColour(ch.color);
            g.fillRoundedRectangle(bounds, 5.0f);
        }
        else if (hasData)
        {
            g.setColour(ch.color.withAlpha(0.25f));
            g.fillRoundedRectangle(bounds, 5.0f);
            g.setColour(ch.color);
            g.drawRoundedRectangle(bounds, 5.0f, 2.0f);
        }
        else
        {
            g.setColour(Colors::panelLight);
            g.fillRoundedRectangle(bounds, 5.0f);
            g.setColour(Colors::border);
            g.drawRoundedRectangle(bounds, 5.0f, 1.0f);
        }
        
        // Text
        g.setColour(isSelected ? juce::Colours::white : (hasData ? Colors::text : Colors::textDim));
        g.setFont(juce::Font(10.0f).boldened());
        g.drawText(name, bounds, juce::Justification::centred);
    }
    
    // Draw non-grid channels (loaded but without predefined position) as a list
    int listY = startY + cellH * 6 + 10;
    int listX = startX;
    g.setColour(Colors::textDim);
    g.setFont(10.0f);
    
    for (const auto& [name, ch] : channels)
    {
        if (ch.gridRow >= 0 || !ch.hasData) continue;
        
        auto bounds = juce::Rectangle<float>((float)listX, (float)listY, 60.0f, 22.0f);
        bool isSelected = (name == selectedChannel);
        
        if (isSelected)
        {
            g.setColour(ch.color);
            g.fillRoundedRectangle(bounds, 4.0f);
            g.setColour(juce::Colours::white);
        }
        else
        {
            g.setColour(ch.color.withAlpha(0.3f));
            g.fillRoundedRectangle(bounds, 4.0f);
            g.setColour(ch.color);
            g.drawRoundedRectangle(bounds, 4.0f, 1.5f);
            g.setColour(Colors::text);
        }
        
        g.setFont(juce::Font(10.0f).boldened());
        g.drawText(name, bounds, juce::Justification::centred);
        
        listX += 65;
        if (listX > 230) { listX = startX; listY += 26; }
    }
    
    layoutArea = juce::Rectangle<int>(startX - 5, startY - 5, cellW * 5 + 10, cellH * 7 + 60);
}

void MainComponent::drawSelectedChannelInfo(juce::Graphics& g)
{
    int infoY = 380;
    
    g.setColour(Colors::text);
    g.setFont(juce::Font(13.0f).boldened());
    g.drawText("SELECTED CHANNEL", 25, infoY, 200, 20, juce::Justification::left);
    
    if (selectedChannel.isEmpty() || channels.find(selectedChannel) == channels.end())
    {
        g.setColour(Colors::textDim);
        g.setFont(12.0f);
        g.drawText("Click a speaker to select", 25, infoY + 25, 250, 20, juce::Justification::left);
        return;
    }
    
    auto& ch = channels[selectedChannel];
    
    // Channel name with color
    g.setColour(ch.color);
    g.setFont(juce::Font(18.0f).boldened());
    g.drawText(ch.name, 25, infoY + 25, 100, 25, juce::Justification::left);
    
    g.setColour(Colors::textDim);
    g.setFont(12.0f);
    g.drawText(ch.displayName, 70, infoY + 28, 150, 20, juce::Justification::left);
    
    // Measurement count
    int enabledCount = 0;
    for (const auto& pos : ch.positions)
        if (pos.enabled) enabledCount++;
    
    g.drawText("Positions: " + juce::String(enabledCount) + "/" + juce::String((int)ch.positions.size()),
               25, infoY + 55, 200, 18, juce::Justification::left);
    
    // Position toggles section
    g.setColour(Colors::text);
    g.setFont(juce::Font(12.0f).boldened());
    g.drawText("MEASUREMENTS", 25, infoY + 85, 200, 20, juce::Justification::left);
}

void MainComponent::drawGraph(juce::Graphics& g)
{
    // Graph panel
    g.setColour(Colors::panel);
    g.fillRoundedRectangle(graphArea.toFloat(), 10.0f);
    
    float left = (float)graphArea.getX() + 55;
    float top = (float)graphArea.getY() + 35;
    float w = (float)graphArea.getWidth() - 75;
    float h = (float)graphArea.getHeight() - 70;
    
    // Graph background
    g.setColour(Colors::graphBg);
    g.fillRect(left, top, w, h);
    
    // Grid lines
    g.setColour(Colors::grid);
    float freqs[] = {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000};
    for (float f : freqs)
    {
        float x = freqToX(f);
        if (x >= left && x <= left + w)
        {
            g.drawVerticalLine((int)x, top, top + h);
            g.setColour(Colors::textDim);
            g.setFont(10.0f);
            juce::String lbl = f >= 1000 ? juce::String((int)(f/1000)) + "k" : juce::String((int)f);
            g.drawText(lbl, (int)x - 20, (int)(top + h + 5), 40, 14, juce::Justification::centred);
            g.setColour(Colors::grid);
        }
    }
    
    for (float db = yAxisMin; db <= yAxisMax; db += 5)
    {
        float y = dbToY(db);
        if (y >= top && y <= top + h)
        {
            g.drawHorizontalLine((int)y, left, left + w);
            g.setColour(Colors::textDim);
            g.drawText(juce::String((int)db), (int)left - 35, (int)y - 8, 30, 16, juce::Justification::right);
            g.setColour(Colors::grid);
        }
    }
    
    // Axis labels
    g.setColour(Colors::textDim);
    g.setFont(11.0f);
    g.drawText("Frequency (Hz)", (int)(left + w/2 - 50), (int)(top + h + 22), 100, 16, juce::Justification::centred);
    
    g.saveState();
    g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi, left - 40, top + h/2));
    g.drawText("Magnitude (dB)", (int)(left - 90), (int)(top + h/2 - 8), 100, 16, juce::Justification::centred);
    g.restoreState();
    
    // Draw curves
    if (!selectedChannel.isEmpty() && channels.find(selectedChannel) != channels.end())
    {
        auto& ch = channels[selectedChannel];
        
        // Draw individual positions (dimmed)
        for (size_t i = 0; i < ch.positions.size(); ++i)
        {
            auto& pos = ch.positions[i];
            if (!pos.enabled || pos.frequencies.empty()) continue;
            
            auto mag = pos.magnitude;
            if (smoothingOctave > 0)
                applySmoothing(mag, pos.frequencies, smoothingOctave);
            
            drawCurve(g, pos.frequencies, mag, ch.color.withAlpha(0.4f), 1.2f);
        }
        
        // Draw average (bright)
        if (!ch.avgFrequencies.empty())
        {
            auto mag = ch.avgMagnitude;
            if (smoothingOctave > 0)
                applySmoothing(mag, ch.avgFrequencies, smoothingOctave);
            
            drawCurve(g, ch.avgFrequencies, mag, juce::Colours::white, 2.5f);
        }
        
        // Title
        g.setColour(Colors::text);
        g.setFont(juce::Font(18.0f).boldened());
        g.drawText(ch.name + " Response", graphArea.getX() + 15, graphArea.getY() + 8, 300, 24, juce::Justification::left);
    }
    else
    {
        g.setColour(Colors::textDim);
        g.setFont(16.0f);
        g.drawText("Select a speaker to view response", graphArea.getCentreX() - 150, graphArea.getCentreY() - 10, 300, 20, juce::Justification::centred);
    }
    
    // Cursor info
    if (cursorInGraph && !selectedChannel.isEmpty())
    {
        float x = freqToX(cursorFreq);
        g.setColour(juce::Colour(0xFFFF7B72).withAlpha(0.6f));
        g.drawVerticalLine((int)x, top, top + h);
        
        // Info box
        g.setColour(Colors::panel.withAlpha(0.95f));
        g.fillRoundedRectangle((float)graphArea.getRight() - 140, (float)graphArea.getY() + 40, 130, 55, 6);
        
        g.setColour(Colors::textDim);
        g.setFont(10.0f);
        g.drawText("CURSOR", graphArea.getRight() - 135, graphArea.getY() + 45, 50, 12, juce::Justification::left);
        
        g.setColour(juce::Colour(0xFFFF7B72));
        g.setFont(juce::Font(14.0f).boldened());
        juce::String freqStr = cursorFreq >= 1000 ? juce::String(cursorFreq/1000.0f, 1) + " kHz" : juce::String((int)cursorFreq) + " Hz";
        g.drawText(freqStr, graphArea.getRight() - 135, graphArea.getY() + 58, 120, 16, juce::Justification::left);
        
        g.setColour(Colors::text);
        g.drawText(juce::String(cursorDb, 1) + " dB", graphArea.getRight() - 135, graphArea.getY() + 75, 120, 16, juce::Justification::left);
    }
}

void MainComponent::drawCurvesTab(juce::Graphics& g)
{
    // Use curves graph area (controls panel on right)
    if (curvesGraphArea.isEmpty())
        curvesGraphArea = juce::Rectangle<int>(graphArea.getX(), graphArea.getY(), 
                                               (int)(graphArea.getWidth() * 0.65f), graphArea.getHeight());
    
    // Graph panel background
    g.setColour(Colors::panel);
    g.fillRoundedRectangle(curvesGraphArea.toFloat(), 10.0f);
    
    // Control panel background (right side)
    int panelX = curvesGraphArea.getRight() + 10;
    g.setColour(Colors::panel);
    g.fillRoundedRectangle((float)panelX, (float)curvesGraphArea.getY(), 
                           (float)(graphArea.getRight() - panelX), (float)curvesGraphArea.getHeight(), 10.0f);
    
    float left = (float)curvesGraphArea.getX() + 55;
    float top = (float)curvesGraphArea.getY() + 35;
    float w = (float)curvesGraphArea.getWidth() - 75;
    float h = (float)curvesGraphArea.getHeight() - 70;
    
    // Graph background
    g.setColour(Colors::graphBg);
    g.fillRect(left, top, w, h);
    
    // Y range - auto scale based on data
    float curveYMin = 40.0f, curveYMax = 100.0f;
    
    // Helper lambdas
    auto freqToXCurve = [&](float f) { 
        return left + w * (std::log10(std::max(f, 10.0f) / 10.0f) / std::log10(20000.0f / 10.0f)); 
    };
    auto dbToYCurve = [&](float db) { 
        return top + h * (1.0f - (db - curveYMin) / (curveYMax - curveYMin)); 
    };
    
    // Draw correction range curtains
    float lfCurtainX = freqToXCurve(crossover.lfCurtainFreq);
    float hfCurtainX = freqToXCurve(crossover.hfCurtainFreq);
    
    g.setColour(juce::Colour(0x25404040));
    g.fillRect(left, top, lfCurtainX - left, h);
    g.fillRect(hfCurtainX, top, left + w - hfCurtainX, h);
    
    // Curtain edges (draggable bars)
    g.setColour(juce::Colour(0xFFFFAB70));
    g.fillRect(lfCurtainX - 2, top, 4.0f, h);
    g.fillRect(hfCurtainX - 2, top, 4.0f, h);
    
    // Crossover frequency line (red dashed)
    float xoverX = freqToXCurve(crossover.crossoverFreq);
    g.setColour(juce::Colour(0xFFFF7B72));
    for (float yPos = top; yPos < top + h; yPos += 10.0f)
        g.fillRect(xoverX - 1.5f, yPos, 3.0f, 5.0f);
    
    // Grid lines
    g.setColour(Colors::grid);
    float gridFreqs[] = {10, 20, 30, 50, 80, 100, 200, 500, 1000, 2000, 5000, 10000, 20000};
    for (float f : gridFreqs)
    {
        float x = freqToXCurve(f);
        if (x >= left && x <= left + w)
        {
            g.drawVerticalLine((int)x, top, top + h);
            g.setColour(Colors::textDim);
            g.setFont(9.0f);
            juce::String lbl = f >= 1000 ? juce::String((int)(f/1000)) + "k" : juce::String((int)f);
            g.drawText(lbl, (int)x - 20, (int)(top + h + 2), 40, 12, juce::Justification::centred);
            g.setColour(Colors::grid);
        }
    }
    
    // Y-axis grid
    for (float db = curveYMin; db <= curveYMax; db += 10)
    {
        float yPos = dbToYCurve(db);
        g.drawHorizontalLine((int)yPos, left, left + w);
        g.setColour(Colors::textDim);
        g.drawText(juce::String((int)db), (int)left - 32, (int)yPos - 7, 28, 14, juce::Justification::right);
        g.setColour(Colors::grid);
    }
    
    // Axis labels
    g.setColour(Colors::textDim);
    g.setFont(10.0f);
    g.drawText("Frequency (Hz)", (int)(left + w/2 - 40), (int)(top + h + 14), 80, 14, juce::Justification::centred);
    
    g.saveState();
    g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi, left - 38, top + h/2));
    g.drawText("Level (dB SPL)", (int)(left - 85), (int)(top + h/2 - 7), 90, 14, juce::Justification::centred);
    g.restoreState();
    
    // Standard frequencies for curves
    auto stdFreqs = getStandardFrequencies();
    
    // === DRAW SELECTED CHANNEL'S DATA ===
    if (!curvesSelectedChannel.isEmpty() && channels.find(curvesSelectedChannel) != channels.end())
    {
        auto& ch = channels[curvesSelectedChannel];
        auto& eq = getOrCreateChannelEQ(curvesSelectedChannel);
        
        // Draw measurement (blue for speakers, orange for subs)
        if (!ch.avgFrequencies.empty())
        {
            juce::Path measPath;
            bool first = true;
            bool isSub = isSubwooferChannel(curvesSelectedChannel);
            
            for (size_t i = 0; i < ch.avgFrequencies.size(); ++i)
            {
                float x = freqToXCurve(ch.avgFrequencies[i]);
                float yPos = dbToYCurve(ch.avgMagnitude[i]);
                yPos = juce::jlimit(top, top + h, yPos);
                if (x < left || x > left + w) continue;
                if (first) { measPath.startNewSubPath(x, yPos); first = false; }
                else measPath.lineTo(x, yPos);
            }
            
            // Measured = thinner, dimmer
            g.setColour(isSub ? juce::Colour(0xA0FFAB70) : juce::Colour(0xA079C0FF));
            g.strokePath(measPath, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved));
        }
        
        // Draw target curve for selected channel
        auto targetCurve = eq.target.generateCurve(stdFreqs);
        {
            juce::Path targetPath;
            bool first = true;
            bool isSub = isSubwooferChannel(curvesSelectedChannel);
            
            for (size_t i = 0; i < stdFreqs.size(); ++i)
            {
                float x = freqToXCurve(stdFreqs[i]);
                float yPos = dbToYCurve(targetCurve[i]);
                yPos = juce::jlimit(top, top + h, yPos);
                if (x < left || x > left + w) continue;
                if (first) { targetPath.startNewSubPath(x, yPos); first = false; }
                else targetPath.lineTo(x, yPos);
            }
            
            // Target = thick, solid
            g.setColour(isSub ? juce::Colour(0xFFFFAB70) : juce::Colour(0xFF79C0FF));
            g.strokePath(targetPath, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved));
        }
        
        // Draw PREDICTED response (measurement + filter corrections)
        if (!ch.avgFrequencies.empty())
        {
            juce::Path predPath;
            bool first = true;
            bool isSub = isSubwooferChannel(curvesSelectedChannel);
            
            for (size_t i = 0; i < ch.avgFrequencies.size(); ++i)
            {
                float freq = ch.avgFrequencies[i];
                float measured = ch.avgMagnitude[i];
                
                // Calculate difference from target and apply correction
                // Find closest target value
                float targetVal = eq.target.levelDb;
                for (size_t j = 0; j < stdFreqs.size(); ++j)
                {
                    if (stdFreqs[j] >= freq) {
                        targetVal = targetCurve[j];
                        break;
                    }
                }
                
                // Predicted = measured corrected toward target (simple model)
                float diff = targetVal - measured;
                // Limit correction to match range
                float corrected = measured;
                if (freq >= eq.matchRangeLow && freq <= eq.matchRangeHigh)
                {
                    // Apply correction limited by max boost/cut
                    float correction = juce::jlimit(-eq.maxCut, eq.maxBoost, diff);
                    corrected = measured + correction;
                }
                
                float x = freqToXCurve(freq);
                float yPos = dbToYCurve(corrected);
                yPos = juce::jlimit(top, top + h, yPos);
                if (x < left || x > left + w) continue;
                if (first) { predPath.startNewSubPath(x, yPos); first = false; }
                else predPath.lineTo(x, yPos);
            }
            
            // Predicted = dashed green
            g.setColour(juce::Colour(0xFF7EE787));
            juce::PathStrokeType stroke(2.0f);
            float dashLengths[] = {6.0f, 4.0f};
            stroke.createDashedStroke(predPath, predPath, dashLengths, 2);
            g.strokePath(predPath, stroke);
        }
        
        // Draw match range indicators
        float matchLowX = freqToXCurve(eq.matchRangeLow);
        float matchHighX = freqToXCurve(eq.matchRangeHigh);
        g.setColour(juce::Colour(0x407EE787));
        g.fillRect(matchLowX, top, matchHighX - matchLowX, h);
    }
    else
    {
        // No channel selected - show message
        g.setColour(Colors::textDim);
        g.setFont(14.0f);
        g.drawText("Click a speaker to edit its target curve", 
                   (int)left, (int)(top + h/2 - 10), (int)w, 20, juce::Justification::centred);
    }
    
    // Title
    g.setColour(Colors::text);
    g.setFont(juce::Font(14.0f).boldened());
    g.drawText("Target Curve Editor", curvesGraphArea.getX() + 15, curvesGraphArea.getY() + 8, 200, 20, juce::Justification::left);
    
    // Legend
    int legendX = curvesGraphArea.getX() + 220;
    int legendY = curvesGraphArea.getY() + 10;
    g.setFont(9.0f);
    
    g.setColour(juce::Colour(0xA079C0FF));
    g.fillRect(legendX, legendY + 3, 14, 2);
    g.setColour(Colors::text);
    g.drawText("Measured", legendX + 18, legendY, 55, 12, juce::Justification::left);
    
    g.setColour(juce::Colour(0xFF79C0FF));
    g.fillRect(legendX + 75, legendY + 3, 14, 3);
    g.setColour(Colors::text);
    g.drawText("Target", legendX + 93, legendY, 40, 12, juce::Justification::left);
    
    g.setColour(juce::Colour(0xFF7EE787));
    g.fillRect(legendX + 140, legendY + 3, 14, 2);
    g.setColour(Colors::text);
    g.drawText("Predicted", legendX + 158, legendY, 55, 12, juce::Justification::left);
    
    g.setColour(juce::Colour(0xFFFF7B72));
    g.fillRect(legendX + 220, legendY + 3, 14, 2);
    g.setColour(Colors::text);
    g.drawText("Xover", legendX + 238, legendY, 40, 12, juce::Justification::left);
}

void MainComponent::drawCurve(juce::Graphics& g, const std::vector<float>& freq, const std::vector<float>& mag,
                               juce::Colour color, float thickness, bool dashed)
{
    if (freq.size() < 2) return;
    
    juce::Path path;
    bool first = true;
    
    float left = (float)graphArea.getX() + 55;
    float top = (float)graphArea.getY() + 35;
    float w = (float)graphArea.getWidth() - 75;
    float h = (float)graphArea.getHeight() - 70;
    
    for (size_t i = 0; i < freq.size(); ++i)
    {
        float x = freqToX(freq[i]);
        float y = dbToY(mag[i]);
        
        // Clamp to graph area
        y = juce::jlimit(top, top + h, y);
        if (x < left || x > left + w) continue;
        
        if (first) { path.startNewSubPath(x, y); first = false; }
        else path.lineTo(x, y);
    }
    
    g.setColour(color);
    g.strokePath(path, juce::PathStrokeType(thickness, juce::PathStrokeType::curved));
}

void MainComponent::resized()
{
    // Top bar
    titleLabel->setBounds(20, 15, 200, 35);
    loadMqxBtn->setBounds(getWidth() - 340, 18, 100, 30);
    loadTxtBtn->setBounds(getWidth() - 230, 18, 100, 30);
    clearBtn->setBounds(getWidth() - 120, 18, 70, 30);
    
    // Status under title
    statusLabel->setBounds(20, 48, 400, 18);
    
    // Tab buttons (above graph area)
    tabResponse->setBounds(310, 35, 100, 28);
    tabCurves->setBounds(420, 35, 100, 28);
    
    // Left panel controls
    smoothingBox->setBounds(25, getHeight() - 120, 250, 28);
    enableAllBtn->setBounds(25, getHeight() - 80, 120, 28);
    disableAllBtn->setBounds(155, getHeight() - 80, 120, 28);
    
    // Position toggles (start at 490, relative to measurement section)
    int toggleY = 490;
    int toggleX = 25;
    for (size_t i = 0; i < positionToggles.size(); ++i)
    {
        positionToggles[i]->setBounds(toggleX, toggleY + (int)i * 22, 120, 20);
    }
    
    // Graph area
    graphArea = juce::Rectangle<int>(310, 70, getWidth() - 330, getHeight() - 90);
    
    // Layout curves tab controls
    layoutCurvesTabControls();
}

void MainComponent::mouseMove(const juce::MouseEvent& e)
{
    bool wasInGraph = cursorInGraph;
    cursorInGraph = graphArea.contains(e.getPosition());
    
    if (cursorInGraph)
    {
        cursorFreq = xToFreq((float)e.x);
        cursorDb = yToDb((float)e.y);
    }
    
    if (cursorInGraph || wasInGraph)
        repaint();
}

void MainComponent::mouseDown(const juce::MouseEvent& e)
{
    // Curves tab: check for curtain/crossover/target drag
    if (activeTab == 1 && !curvesGraphArea.isEmpty())
    {
        float left = (float)curvesGraphArea.getX() + 55;
        float top = (float)curvesGraphArea.getY() + 35;
        float w = (float)curvesGraphArea.getWidth() - 75;
        float h = (float)curvesGraphArea.getHeight() - 70;
        
        float curveYMin = 40.0f, curveYMax = 100.0f;
        auto freqToXCurve = [&](float f) { 
            return left + w * (std::log10(std::max(f, 10.0f) / 10.0f) / std::log10(20000.0f / 10.0f)); 
        };
        auto dbToYCurve = [&](float db) { 
            return top + h * (1.0f - (db - curveYMin) / (curveYMax - curveYMin)); 
        };
        
        // Check if near LF curtain
        float lfCurtainX = freqToXCurve(crossover.lfCurtainFreq);
        if (std::abs(e.x - lfCurtainX) < 8 && e.y >= top && e.y <= top + h)
        {
            currentDrag = DragTarget::LFCurtain;
            return;
        }
        
        // Check if near HF curtain
        float hfCurtainX = freqToXCurve(crossover.hfCurtainFreq);
        if (std::abs(e.x - hfCurtainX) < 8 && e.y >= top && e.y <= top + h)
        {
            currentDrag = DragTarget::HFCurtain;
            return;
        }
        
        // Check if near crossover
        float xoverX = freqToXCurve(crossover.crossoverFreq);
        if (std::abs(e.x - xoverX) < 8 && e.y >= top && e.y <= top + h)
        {
            currentDrag = DragTarget::Crossover;
            return;
        }
        
        // Check if clicking in graph area to drag target level
        if (!curvesSelectedChannel.isEmpty() && e.x >= left && e.x <= left + w && e.y >= top && e.y <= top + h)
        {
            currentDrag = DragTarget::TargetLevel;
            return;
        }
    }
    
    // Check grid positions
    int startX = 30, startY = 95;
    int cellW = 46, cellH = 36;
    
    for (const auto& [name, ch] : channels)
    {
        if (ch.gridRow >= 0)
        {
            int x = startX + ch.gridCol * cellW;
            int y = startY + ch.gridRow * cellH;
            if (e.x >= x && e.x < x + cellW - 3 && e.y >= y && e.y < y + cellH - 4)
            {
                selectChannel(name);
                return;
            }
        }
    }
    
    // Check non-grid channels list
    int listY = startY + cellH * 6 + 10;
    int listX = startX;
    for (const auto& [name, ch] : channels)
    {
        if (ch.gridRow >= 0 || !ch.hasData) continue;
        
        if (e.x >= listX && e.x < listX + 60 && e.y >= listY && e.y < listY + 22)
        {
            selectChannel(name);
            return;
        }
        
        listX += 65;
        if (listX > 230) { listX = startX; listY += 26; }
    }
}

void MainComponent::mouseDrag(const juce::MouseEvent& e)
{
    if (currentDrag == DragTarget::None || curvesGraphArea.isEmpty()) return;
    
    float left = (float)curvesGraphArea.getX() + 55;
    float top = (float)curvesGraphArea.getY() + 35;
    float w = (float)curvesGraphArea.getWidth() - 75;
    float h = (float)curvesGraphArea.getHeight() - 70;
    
    float curveYMin = 40.0f, curveYMax = 100.0f;
    
    // Convert x position to frequency
    float normX = ((float)e.x - left) / w;
    normX = juce::jlimit(0.0f, 1.0f, normX);
    float freq = 10.0f * std::pow(20000.0f / 10.0f, normX);
    
    // Convert y position to dB
    float normY = 1.0f - ((float)e.y - top) / h;
    normY = juce::jlimit(0.0f, 1.0f, normY);
    float db = curveYMin + normY * (curveYMax - curveYMin);
    
    switch (currentDrag)
    {
        case DragTarget::TargetLevel:
            if (!curvesSelectedChannel.isEmpty())
            {
                auto& eq = getOrCreateChannelEQ(curvesSelectedChannel);
                eq.target.levelDb = juce::jlimit(0.0f, 150.0f, db);
                if (targetLevelSlider) 
                    targetLevelSlider->setValue(eq.target.levelDb, juce::dontSendNotification);
            }
            break;
            
        case DragTarget::LFCurtain:
            crossover.lfCurtainFreq = juce::jlimit(10.0f, 500.0f, freq);
            if (lfCurtainSlider)
                lfCurtainSlider->setValue(crossover.lfCurtainFreq, juce::dontSendNotification);
            break;
            
        case DragTarget::HFCurtain:
            crossover.hfCurtainFreq = juce::jlimit(1000.0f, 20000.0f, freq);
            if (hfCurtainSlider)
                hfCurtainSlider->setValue(crossover.hfCurtainFreq, juce::dontSendNotification);
            break;
            
        case DragTarget::Crossover:
            crossover.crossoverFreq = juce::jlimit(40.0f, 200.0f, freq);
            if (crossoverFreqSlider)
                crossoverFreqSlider->setValue(crossover.crossoverFreq, juce::dontSendNotification);
            break;
            
        default:
            break;
    }
    
    repaint();
}

void MainComponent::mouseUp(const juce::MouseEvent&)
{
    currentDrag = DragTarget::None;
}

bool MainComponent::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase(".mqx") || f.endsWithIgnoreCase(".txt"))
            return true;
    return false;
}

void MainComponent::filesDropped(const juce::StringArray& files, int, int)
{
    for (const auto& fp : files)
    {
        juce::File file(fp);
        if (file.getFileExtension().equalsIgnoreCase(".mqx"))
            parseMqxFile(file);
        else if (file.getFileExtension().equalsIgnoreCase(".txt"))
            parseTxtFile(file);
    }
}

void MainComponent::clearAllData()
{
    for (auto& [name, ch] : channels)
    {
        ch.positions.clear();
        ch.hasData = false;
        ch.avgFrequencies.clear();
        ch.avgMagnitude.clear();
    }
    selectedChannel = "";
    positionToggles.clear();
    statusLabel->setText("Cleared all data", juce::dontSendNotification);
    repaint();
}

void MainComponent::loadMqxFile()
{
    fileChooser = std::make_unique<juce::FileChooser>("Load MQX", juce::File(), "*.mqx");
    fileChooser->launchAsync(juce::FileBrowserComponent::openMode, [this](const juce::FileChooser& fc) {
        if (fc.getResult().existsAsFile())
            parseMqxFile(fc.getResult());
    });
}

void MainComponent::loadTxtFile()
{
    fileChooser = std::make_unique<juce::FileChooser>("Load TXT Files", juce::File(), "*.txt");
    fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectMultipleItems, 
        [this](const juce::FileChooser& fc) {
            auto results = fc.getResults();
            for (const auto& file : results)
            {
                if (file.existsAsFile())
                    parseTxtFile(file);
            }
        });
}

void MainComponent::selectChannel(const juce::String& name)
{
    selectedChannel = name;
    calculateYAxisRange();
    updatePositionToggles();
    
    // Also select for curves tab
    if (activeTab == 1)
        selectChannelForCurves(name);
    
    repaint();
}

void MainComponent::updatePositionToggles()
{
    // Remove old toggles
    positionToggles.clear();
    
    if (selectedChannel.isEmpty() || channels.find(selectedChannel) == channels.end())
        return;
    
    auto& ch = channels[selectedChannel];
    
    for (size_t i = 0; i < ch.positions.size(); ++i)
    {
        auto toggle = std::make_unique<juce::ToggleButton>(ch.positions[i].positionName);
        toggle->setToggleState(ch.positions[i].enabled, juce::dontSendNotification);
        toggle->setColour(juce::ToggleButton::textColourId, Colors::text);
        int idx = (int)i;
        toggle->onClick = [this, idx] { onPositionToggled(idx); };
        addAndMakeVisible(toggle.get());
        positionToggles.push_back(std::move(toggle));
    }
    
    resized();
}

void MainComponent::onPositionToggled(int index)
{
    if (selectedChannel.isEmpty() || channels.find(selectedChannel) == channels.end())
        return;
    
    auto& ch = channels[selectedChannel];
    if (index >= 0 && index < (int)ch.positions.size())
    {
        ch.positions[index].enabled = positionToggles[index]->getToggleState();
        ch.computeAverage();
        calculateYAxisRange();
        repaint();
    }
}

void MainComponent::enableAllPositions()
{
    if (selectedChannel.isEmpty() || channels.find(selectedChannel) == channels.end())
        return;
    
    auto& ch = channels[selectedChannel];
    for (size_t i = 0; i < ch.positions.size(); ++i)
    {
        ch.positions[i].enabled = true;
        if (i < positionToggles.size())
            positionToggles[i]->setToggleState(true, juce::dontSendNotification);
    }
    ch.computeAverage();
    calculateYAxisRange();
    repaint();
}

void MainComponent::disableAllPositions()
{
    if (selectedChannel.isEmpty() || channels.find(selectedChannel) == channels.end())
        return;
    
    auto& ch = channels[selectedChannel];
    for (size_t i = 0; i < ch.positions.size(); ++i)
    {
        ch.positions[i].enabled = false;
        if (i < positionToggles.size())
            positionToggles[i]->setToggleState(false, juce::dontSendNotification);
    }
    ch.computeAverage();
    calculateYAxisRange();
    repaint();
}

void MainComponent::applySmoothing(std::vector<float>& mag, const std::vector<float>& freq, int octaveFraction)
{
    if (mag.size() < 3 || freq.size() != mag.size() || octaveFraction <= 0) return;
    
    std::vector<float> smoothed(mag.size());
    float octaveWidth = 1.0f / (float)octaveFraction;
    
    // Use sliding window approach - O(n) instead of O(n²)
    for (size_t i = 0; i < mag.size(); ++i)
    {
        float centerFreq = freq[i];
        if (centerFreq <= 0) { smoothed[i] = mag[i]; continue; }
        
        float lowFreq = centerFreq * std::pow(2.0f, -octaveWidth / 2.0f);
        float highFreq = centerFreq * std::pow(2.0f, octaveWidth / 2.0f);
        
        // Find window bounds using binary search-like approach
        size_t jStart = i, jEnd = i;
        
        // Expand left
        while (jStart > 0 && freq[jStart - 1] >= lowFreq) jStart--;
        // Expand right
        while (jEnd < mag.size() - 1 && freq[jEnd + 1] <= highFreq) jEnd++;
        
        // Calculate average
        float sum = 0;
        for (size_t j = jStart; j <= jEnd; ++j)
            sum += mag[j];
        
        smoothed[i] = sum / (float)(jEnd - jStart + 1);
    }
    
    mag = smoothed;
}

void MainComponent::parseTxtFile(const juce::File& file)
{
    auto content = file.loadFileAsString();
    auto lines = juce::StringArray::fromLines(content);
    
    // Get filename without extension, uppercase
    juce::String filename = file.getFileNameWithoutExtension().toUpperCase();
    
    // Replace common separators with underscores for consistent parsing
    filename = filename.replace("-", "_").replace(" ", "_").replace(".", "_");
    
    // Split by underscore to get parts
    juce::StringArray parts;
    parts.addTokens(filename, "_", "");
    parts.removeEmptyStrings();
    
    // Standard speaker codes in order of specificity (longer codes first)
    static const char* speakerCodes[] = {
        // Height speakers (check first - they're longer)
        "TFL", "TFR", "TML", "TMR", "TRL", "TRR",  // Top (Dolby Atmos)
        "FHL", "FHR", "SHL", "SHR", "RHL", "RHR",  // Height (Auro-3D)
        "FWL", "FWR",  // Front Wide
        "SBL", "SBR",  // Surround Back
        // Main speakers (check last - they're shorter)
        "FL", "FR", "SL", "SR",  // Standard
        "SW1", "SW2", "SW3", "SW4",  // Subs
        "SUB", "SW", "LFE",  // Sub aliases -> SW1
        "C", "CC", "CNT",  // Center aliases -> C
        nullptr
    };
    
    // Map aliases to standard names
    auto normalizeCode = [](const juce::String& code) -> juce::String {
        if (code == "SUB" || code == "SW" || code == "LFE") return "SW1";
        if (code == "CC" || code == "CNT" || code == "CENTER") return "C";
        if (code == "L" || code == "LEFT" || code == "LF" || code == "FRONTL" || code == "FRONTLEFT") return "FL";
        if (code == "R" || code == "RIGHT" || code == "RF" || code == "FRONTR" || code == "FRONTRIGHT") return "FR";
        if (code == "LS" || code == "SURROUNDL" || code == "SURROUNDLEFT") return "SL";
        if (code == "RS" || code == "SURROUNDR" || code == "SURROUNDRIGHT") return "SR";
        if (code == "LRS" || code == "RLS" || code == "SURRBACKL") return "SBL";
        if (code == "RRS" || code == "SURRBACKR") return "SBR";
        return code;
    };
    
    // Find channel name - check each part of filename
    juce::String channelName;
    for (const auto& part : parts)
    {
        // First check if this part is a known speaker code
        for (int i = 0; speakerCodes[i] != nullptr; ++i)
        {
            if (part == speakerCodes[i])
            {
                channelName = normalizeCode(part);
                break;
            }
        }
        if (channelName.isNotEmpty()) break;
        
        // Also check if part can be normalized
        juce::String normalized = normalizeCode(part);
        if (normalized != part)
        {
            channelName = normalized;
            break;
        }
    }
    
    // If still no channel, check if filename STARTS with a code
    if (channelName.isEmpty())
    {
        for (int i = 0; speakerCodes[i] != nullptr; ++i)
        {
            if (filename.startsWith(speakerCodes[i]))
            {
                channelName = normalizeCode(speakerCodes[i]);
                break;
            }
        }
    }
    
    // Still nothing? Default to unknown channel with filename as name
    if (channelName.isEmpty())
    {
        channelName = "UNK";  // Unknown - will create new channel
    }
    
    // Extract position number from filename
    juce::String positionName = file.getFileNameWithoutExtension();
    for (int p = 1; p <= 20; ++p)
    {
        juce::String pStr = juce::String(p);
        for (const auto& part : parts)
        {
            if (part == "P" + pStr || part == "POS" + pStr || part == pStr)
            {
                positionName = "P" + pStr;
                break;
            }
        }
        if (positionName.startsWith("P") && positionName.length() <= 3) break;
    }
    
    MeasurementPosition pos;
    pos.positionName = positionName;
    pos.enabled = true;
    
    // Parse frequency/magnitude data
    for (const auto& line : lines)
    {
        auto trimmed = line.trim();
        if (trimmed.isEmpty() || trimmed[0] == '*' || trimmed[0] == '#') continue;
        
        juce::StringArray dataParts;
        dataParts.addTokens(trimmed.replace(",", " ").replace("\t", " "), " ", "");
        dataParts.removeEmptyStrings();
        
        if (dataParts.size() >= 2)
        {
            float freq = dataParts[0].getFloatValue();
            float mag = dataParts[1].getFloatValue();
            if (freq > 0 && freq <= 24000)
            {
                pos.frequencies.push_back(freq);
                pos.magnitude.push_back(mag);
            }
        }
    }
    
    if (!pos.frequencies.empty())
    {
        // Create channel if needed
        if (channels.find(channelName) == channels.end())
        {
            ChannelData ch;
            ch.name = channelName;
            ch.displayName = channelName;
            ch.color = kChannelColors[channels.size() % 12];
            ch.hasData = false;
            ch.gridRow = -1;
            
            for (const auto& lp : kLayoutPositions)
            {
                if (juce::String(lp.name) == channelName)
                {
                    ch.gridRow = lp.row;
                    ch.gridCol = lp.col;
                    ch.displayName = lp.display;
                    break;
                }
            }
            channels[channelName] = ch;
        }
        
        auto& ch = channels[channelName];
        ch.positions.push_back(pos);
        ch.hasData = true;
        ch.computeAverage();
        selectChannel(channelName);
        
        statusLabel->setText("TXT: " + file.getFileNameWithoutExtension() + " -> " + channelName + 
                            " (" + juce::String((int)ch.positions.size()) + " pos)",
                            juce::dontSendNotification);
    }
    
    repaint();
}

void MainComponent::parseMqxFile(const juce::File& file)
{
    juce::MouseCursor::showWaitCursor();
    statusLabel->setText("Loading MQX: " + file.getFileName(), juce::dontSendNotification);
    repaint();
    
    auto content = file.loadFileAsString();
    auto json = juce::JSON::parse(content);
    
    if (json.isVoid())
    {
        statusLabel->setText("MQX Error: Failed to parse JSON", juce::dontSendNotification);
        juce::MouseCursor::hideWaitCursor();
        return;
    }
    
    auto channelDataMap = json.getProperty("_channelDataMap", juce::var());
    auto measurements = json.getProperty("_measurements", juce::var());
    
    if (!channelDataMap.isObject() || !measurements.isArray())
    {
        statusLabel->setText("MQX Error: Missing _channelDataMap or _measurements", juce::dontSendNotification);
        juce::MouseCursor::hideWaitCursor();
        return;
    }
    
    // Clear existing data
    for (auto& [name, ch] : channels)
    {
        ch.positions.clear();
        ch.hasData = false;
        ch.avgFrequencies.clear();
        ch.avgMagnitude.clear();
    }
    
    // Build GUID -> designation map (check Metadata.AvrOriginatingDesignation or Metadata.Location)
    std::map<juce::String, juce::String> guidToDesignation;
    std::map<juce::String, juce::String> guidToDisplayName;
    juce::String foundDesignations;
    if (auto* obj = channelDataMap.getDynamicObject())
    {
        for (const auto& prop : obj->getProperties())
        {
            auto metadata = prop.value.getProperty("Metadata", juce::var());
            juce::String desig;
            juce::String displayName;
            
            if (metadata.isObject())
            {
                // Try AvrOriginatingDesignation first, then Location
                desig = metadata.getProperty("AvrOriginatingDesignation", "").toString();
                if (desig.isEmpty())
                    desig = metadata.getProperty("Location", "").toString();
                displayName = metadata.getProperty("DisplayName", "").toString();
            }
            
            // Fallback to old structure
            if (desig.isEmpty())
                desig = prop.value.getProperty("Designation", "").toString();
            
            if (desig.isNotEmpty())
            {
                guidToDesignation[prop.name.toString()] = desig;
                guidToDisplayName[prop.name.toString()] = displayName;
                if (foundDesignations.isNotEmpty()) foundDesignations += ", ";
                foundDesignations += desig;
            }
        }
    }
    
    statusLabel->setText("MQX found: " + foundDesignations, juce::dontSendNotification);
    repaint();
    
    // Track position counts per channel
    std::map<juce::String, int> positionCounts;
    
    // Process measurements
    juce::dsp::FFT fft(13);  // 2^13 = 8192
    const int fftSize = 8192;
    int colorIdx = 0;
    
    // Normalization function
    auto normalizeDesignation = [](const juce::String& desig) -> juce::String {
        juce::String d = desig.toUpperCase().trim();
        
        // Subwoofers
        if (d.contains("SWMIX") || d == "SW" || d == "SUB" || d == "LFE" || d == "SUBWOOFER") return "SW1";
        if (d == "SW1" || d == "SUB1") return "SW1";
        if (d == "SW2" || d == "SUB2") return "SW2";
        if (d == "SW3" || d == "SUB3") return "SW3";
        if (d == "SW4" || d == "SUB4") return "SW4";
        
        // Front
        if (d == "FL" || d == "L" || d == "LF" || d == "FRONTL" || d == "FRONT LEFT" || d == "LEFT") return "FL";
        if (d == "FR" || d == "R" || d == "RF" || d == "FRONTR" || d == "FRONT RIGHT" || d == "RIGHT") return "FR";
        if (d == "C" || d == "CNT" || d == "CC" || d == "CENTER" || d == "CENTRE") return "C";
        
        // Surround (SRA/SLA are Denon's "Surround A" = regular surround)
        if (d == "SL" || d == "LS" || d == "SLA" || d == "SURROUNDL" || d == "SURROUND LEFT") return "SL";
        if (d == "SR" || d == "RS" || d == "SRA" || d == "SURROUNDR" || d == "SURROUND RIGHT") return "SR";
        
        // Surround Back
        if (d == "SBL" || d == "LRS" || d == "RLS" || d == "SLB" || d == "SURRBACKL") return "SBL";
        if (d == "SBR" || d == "RRS" || d == "SRB" || d == "SURRBACKR") return "SBR";
        
        // Top Front (Dolby Atmos)
        if (d == "TFL" || d == "TOPFRONTL") return "TFL";
        if (d == "TFR" || d == "TOPFRONTR") return "TFR";
        
        // Top Middle
        if (d == "TML" || d == "TOPMIDL") return "TML";
        if (d == "TMR" || d == "TOPMIDR") return "TMR";
        
        // Top Rear
        if (d == "TRL" || d == "TOPREARL" || d == "RHL") return "TRL";
        if (d == "TRR" || d == "TOPREARR" || d == "RHR") return "TRR";
        
        // Front Height (Auro-3D) - Keep separate from Top Front
        if (d == "FHL" || d == "FRONTHEIGHTL") return "FHL";
        if (d == "FHR" || d == "FRONTHEIGHTR") return "FHR";
        
        // Surround Height
        if (d == "SHL" || d == "SURRHEIGHTL") return "SHL";
        if (d == "SHR" || d == "SURRHEIGHTR") return "SHR";
        
        // Front Wide
        if (d == "FWL" || d == "FRONTWL") return "FWL";
        if (d == "FWR" || d == "FRONTWR") return "FWR";
        
        // Return as-is if not recognized
        return d;
    };
    
    auto* arr = measurements.getArray();
    for (int m = 0; m < arr->size(); ++m)
    {
        auto& meas = arr->getReference(m);
        juce::String guid = meas.getProperty("ChannelGuid", "").toString();
        juce::String b64 = meas.getProperty("Data", "").toString();
        int sr = (int)meas.getProperty("SampleRate", 48000);
        
        if (guid.isEmpty() || b64.isEmpty()) continue;
        
        juce::String designation = guidToDesignation.count(guid) ? guidToDesignation[guid] : "";
        if (designation.isEmpty()) continue;
        
        juce::String normalizedDesig = normalizeDesignation(designation);
        
        // Create channel if it doesn't exist
        if (channels.find(normalizedDesig) == channels.end())
        {
            ChannelData ch;
            ch.name = normalizedDesig;
            ch.displayName = normalizedDesig;
            ch.color = kChannelColors[colorIdx++ % 12];
            ch.hasData = false;
            ch.gridRow = -1;  // Will be placed in overflow list
            
            // Try to find grid position
            for (const auto& pos : kLayoutPositions)
            {
                if (juce::String(pos.name) == normalizedDesig)
                {
                    ch.gridRow = pos.row;
                    ch.gridCol = pos.col;
                    ch.displayName = pos.display;
                    break;
                }
            }
            channels[normalizedDesig] = ch;
        }
        
        auto decoded = base64Decode(b64);
        if (decoded.size() < 4096) continue;
        
        std::vector<float> fftData(fftSize * 2, 0.0f);
        int samplesToUse = std::min(fftSize, (int)decoded.size() / 4);
        for (int i = 0; i < samplesToUse; ++i)
        {
            uint32_t bits = decoded[i*4] | (decoded[i*4+1]<<8) | (decoded[i*4+2]<<16) | (decoded[i*4+3]<<24);
            float sample; std::memcpy(&sample, &bits, 4);
            fftData[i] = sample * (0.5f - 0.5f * std::cos(6.283185f * i / (samplesToUse-1)));
        }
        fft.performRealOnlyForwardTransform(fftData.data());
        
        MeasurementPosition pos;
        positionCounts[normalizedDesig]++;
        pos.positionName = "P" + juce::String(positionCounts[normalizedDesig]);
        pos.enabled = true;
        
        // Find peak for normalization
        float maxMag = 0;
        for (int i = 10; i < fftSize/2; i++)
        {
            float re = fftData[i*2], im = fftData[i*2+1];
            float mag = re*re + im*im;
            if (mag > maxMag) maxMag = mag;
        }
        float normOffset = maxMag > 0 ? -10.0f * std::log10(maxMag) : 0;
        
        // Extract magnitude at logarithmically spaced frequencies
        for (float freq = 20.0f; freq <= 20000.0f; freq *= 1.02f)
        {
            int bin = (int)(freq * fftSize / sr);
            if (bin < 1 || bin >= fftSize/2) continue;
            
            float re = fftData[bin*2], im = fftData[bin*2+1];
            float db = 10.0f * std::log10(re*re + im*im + 1e-10f) + normOffset;
            
            pos.frequencies.push_back(freq);
            pos.magnitude.push_back(db);
        }
        
        if (!pos.frequencies.empty())
        {
            // Apply light built-in smoothing
            std::vector<float> smoothed = pos.magnitude;
            for (size_t i = 1; i < pos.magnitude.size() - 1; ++i)
                smoothed[i] = (pos.magnitude[i-1] + pos.magnitude[i] + pos.magnitude[i+1]) / 3.0f;
            pos.magnitude = smoothed;
            
            auto& ch = channels[normalizedDesig];
            ch.positions.push_back(pos);
            ch.hasData = true;
        }
    }
    
    // Compute averages
    for (auto& [name, ch] : channels)
    {
        if (ch.hasData)
            ch.computeAverage();
    }
    
    // Select first channel with data
    int loadedChannels = 0;
    int totalPositions = 0;
    juce::String channelList;
    for (const auto& [name, ch] : channels)
    {
        if (ch.hasData)
        {
            loadedChannels++;
            totalPositions += (int)ch.positions.size();
            if (channelList.isNotEmpty()) channelList += ", ";
            channelList += name;
            if (selectedChannel.isEmpty())
                selectChannel(name);
        }
    }
    
    statusLabel->setText("MQX: " + juce::String(loadedChannels) + " channels, " + 
                        juce::String(totalPositions) + " positions (" + channelList + ")", 
                        juce::dontSendNotification);
    
    juce::MouseCursor::hideWaitCursor();
    repaint();
}

std::vector<uint8_t> MainComponent::base64Decode(const juce::String& input)
{
    static const char* b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    static int idx[256]; static bool init = false;
    if (!init) { for (int i=0;i<256;++i) idx[i]=-1; for (int i=0;i<64;++i) idx[(int)b64[i]]=i; init=true; }
    std::vector<uint8_t> out; out.reserve(input.length()*3/4);
    int val=0, valb=-8;
    for (int i=0; i<input.length(); ++i) {
        int c = (unsigned char)input[i]; if (idx[c]<0) continue;
        val = (val<<6)+idx[c]; valb += 6;
        if (valb>=0) { out.push_back((uint8_t)((val>>valb)&0xFF)); valb-=8; }
    }
    return out;
}

float MainComponent::freqToX(float freq)
{
    float left = (float)graphArea.getX() + 55;
    float w = (float)graphArea.getWidth() - 75;
    return left + w * (std::log10(std::max(20.0f, freq)) - std::log10(20.0f)) / (std::log10(20000.0f) - std::log10(20.0f));
}

float MainComponent::dbToY(float db)
{
    float top = (float)graphArea.getY() + 35;
    float h = (float)graphArea.getHeight() - 70;
    float range = yAxisMax - yAxisMin;
    return top + h * (1.0f - (db - yAxisMin) / range);
}

float MainComponent::xToFreq(float x)
{
    float left = (float)graphArea.getX() + 55;
    float w = (float)graphArea.getWidth() - 75;
    float norm = (x - left) / w;
    return std::pow(10.0f, std::log10(20.0f) + norm * (std::log10(20000.0f) - std::log10(20.0f)));
}

float MainComponent::yToDb(float y)
{
    float top = (float)graphArea.getY() + 35;
    float h = (float)graphArea.getHeight() - 70;
    float range = yAxisMax - yAxisMin;
    return yAxisMin + range * (1.0f - (y - top) / h);
}

void MainComponent::calculateYAxisRange()
{
    if (selectedChannel.isEmpty() || channels.find(selectedChannel) == channels.end())
    {
        yAxisMin = 50.0f;
        yAxisMax = 100.0f;
        return;
    }
    
    auto& ch = channels[selectedChannel];
    float minVal = 1e9f, maxVal = -1e9f;
    
    for (const auto& pos : ch.positions)
    {
        if (!pos.enabled) continue;
        for (float m : pos.magnitude)
        {
            if (m < minVal) minVal = m;
            if (m > maxVal) maxVal = m;
        }
    }
    
    if (minVal > maxVal)
    {
        yAxisMin = 50.0f;
        yAxisMax = 100.0f;
        return;
    }
    
    // Add padding and round to nice values
    float padding = (maxVal - minVal) * 0.1f;
    if (padding < 5.0f) padding = 5.0f;
    
    yAxisMin = std::floor((minVal - padding) / 5.0f) * 5.0f;
    yAxisMax = std::ceil((maxVal + padding) / 5.0f) * 5.0f;
    
    // Ensure minimum range
    if (yAxisMax - yAxisMin < 20.0f)
    {
        float mid = (yAxisMin + yAxisMax) / 2.0f;
        yAxisMin = mid - 10.0f;
        yAxisMax = mid + 10.0f;
    }
}

void MainComponent::updateTabButtons()
{
    tabResponse->setColour(juce::TextButton::buttonColourId, activeTab == 0 ? Colors::accent : Colors::panel);
    tabCurves->setColour(juce::TextButton::buttonColourId, activeTab == 1 ? Colors::accent : Colors::panel);
    layoutCurvesTabControls();
}
