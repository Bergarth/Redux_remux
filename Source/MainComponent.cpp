#include "MainComponent.h"
#include <cmath>
#include <algorithm>
#include <cstring>

// Color palette
static const juce::Colour kColors[] = {
    juce::Colour(0xFFFFAB70),  // Orange - FL
    juce::Colour(0xFF58A6FF),  // Blue - FR
    juce::Colour(0xFF7EE787),  // Green - C
    juce::Colour(0xFFD2A8FF),  // Purple - SL
    juce::Colour(0xFFFF7B72),  // Red - SR
    juce::Colour(0xFF79C0FF),  // Cyan - Sub
    juce::Colour(0xFFF0B72F),  // Yellow
};

MainComponent::MainComponent()
{
    // Load button
    loadBtn = std::make_unique<juce::TextButton>("Load File");
    loadBtn->onClick = [this] { loadFile(); };
    addAndMakeVisible(loadBtn.get());
    
    // Status label
    statusLabel = std::make_unique<juce::Label>();
    statusLabel->setText("Genesis Redux - Drop .mqx or .txt file, or click Load", juce::dontSendNotification);
    statusLabel->setColour(juce::Label::textColourId, juce::Colours::white);
    statusLabel->setFont(juce::Font(15.0f));
    addAndMakeVisible(statusLabel.get());
    
    // Channel selector
    channelSelector = std::make_unique<juce::ComboBox>();
    channelSelector->onChange = [this] {
        selectedIndex = channelSelector->getSelectedItemIndex();
        repaint();
    };
    addAndMakeVisible(channelSelector.get());
    
    // Bass shelf
    bassLabel = std::make_unique<juce::Label>();
    bassLabel->setText("Bass Shelf:", juce::dontSendNotification);
    bassLabel->setColour(juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible(bassLabel.get());
    
    bassShelfSlider = std::make_unique<juce::Slider>(juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
    bassShelfSlider->setRange(0.0, 12.0, 0.5);
    bassShelfSlider->setValue(0.0);
    bassShelfSlider->setTextValueSuffix(" dB");
    bassShelfSlider->onValueChange = [this] { 
        bassShelf = (float)bassShelfSlider->getValue();
        repaint(); 
    };
    addAndMakeVisible(bassShelfSlider.get());
    
    // Tilt
    tiltLabel = std::make_unique<juce::Label>();
    tiltLabel->setText("HF Tilt:", juce::dontSendNotification);
    tiltLabel->setColour(juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible(tiltLabel.get());
    
    tiltSlider = std::make_unique<juce::Slider>(juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
    tiltSlider->setRange(-3.0, 1.0, 0.1);
    tiltSlider->setValue(0.0);
    tiltSlider->setTextValueSuffix(" dB/oct");
    tiltSlider->onValueChange = [this] { 
        tilt = (float)tiltSlider->getValue();
        repaint(); 
    };
    addAndMakeVisible(tiltSlider.get());
    
    // Show target
    showTargetBtn = std::make_unique<juce::ToggleButton>("Show Target");
    showTargetBtn->setToggleState(true, juce::dontSendNotification);
    showTargetBtn->setColour(juce::ToggleButton::textColourId, juce::Colours::white);
    showTargetBtn->onClick = [this] { 
        showTarget = showTargetBtn->getToggleState();
        repaint(); 
    };
    addAndMakeVisible(showTargetBtn.get());
    
    // Create demo data
    createDemoData();
    
    setSize(1400, 900);
}

MainComponent::~MainComponent() {}

void MainComponent::createDemoData()
{
    speakers.clear();
    
    // Create demo speaker curves
    const char* names[] = { "Front L", "Front R", "Center", "Surround L", "Surround R", "Subwoofer" };
    float sensitivities[] = { 75.0f, 75.0f, 76.0f, 74.0f, 74.0f, 80.0f };
    float f3s[] = { 45.0f, 45.0f, 50.0f, 60.0f, 60.0f, 25.0f };
    
    std::srand(42);  // Consistent random
    
    for (int s = 0; s < 6; ++s)
    {
        SpeakerData spk;
        spk.name = names[s];
        spk.color = kColors[s];
        spk.isSub = (s == 5);
        
        float sens = sensitivities[s];
        float f3 = f3s[s];
        
        for (float f = 20.0f; f <= 20000.0f; f *= 1.02f)
        {
            spk.frequencies.push_back(f);
            
            float db = sens;
            
            // Bass rolloff (12dB/oct below f3)
            if (f < f3 * 2)
                db -= 12.0f * std::log2(f3 * 2 / std::max(f, 10.0f)) * std::max(0.0f, 1.0f - f / (f3 * 2));
            
            // High frequency rolloff for sub
            if (spk.isSub && f > 80)
                db -= 24.0f * std::log2(f / 80.0f);
            
            // Treble rolloff for mains
            if (!spk.isSub && f > 12000)
                db -= 6.0f * std::log2(f / 12000.0f);
            
            // Room modes / variation
            db += 3.0f * std::sin(f / 30.0f) * std::exp(-f / 500.0f);
            db += 2.0f * std::sin(f / 80.0f) * std::exp(-f / 2000.0f);
            db += ((std::rand() % 100) - 50) / 80.0f;
            
            spk.magnitude.push_back(db);
        }
        
        speakers.push_back(spk);
    }
    
    updateChannelSelector();
    selectedIndex = 0;
}

void MainComponent::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xFF0D1117));
    
    auto graphArea = getLocalBounds().reduced(40);
    graphArea.removeFromTop(60);
    graphArea.removeFromRight(200);
    
    drawGraph(g, graphArea);
}

void MainComponent::resized()
{
    auto b = getLocalBounds().reduced(15);
    
    auto topRow = b.removeFromTop(36);
    if (loadBtn) loadBtn->setBounds(topRow.removeFromLeft(100).reduced(2));
    if (channelSelector) channelSelector->setBounds(topRow.removeFromLeft(140).reduced(2));
    if (statusLabel) statusLabel->setBounds(topRow.reduced(8, 2));
    
    b.removeFromTop(10);
    
    auto rightPanel = b.removeFromRight(180);
    rightPanel.removeFromTop(30);
    
    if (bassLabel) bassLabel->setBounds(rightPanel.removeFromTop(20));
    if (bassShelfSlider) bassShelfSlider->setBounds(rightPanel.removeFromTop(28));
    rightPanel.removeFromTop(8);
    if (tiltLabel) tiltLabel->setBounds(rightPanel.removeFromTop(20));
    if (tiltSlider) tiltSlider->setBounds(rightPanel.removeFromTop(28));
    rightPanel.removeFromTop(15);
    if (showTargetBtn) showTargetBtn->setBounds(rightPanel.removeFromTop(24));
}

bool MainComponent::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase(".mqx") || f.endsWithIgnoreCase(".txt") || f.endsWithIgnoreCase(".frd"))
            return true;
    return false;
}

void MainComponent::filesDropped(const juce::StringArray& files, int, int)
{
    for (const auto& filepath : files)
    {
        juce::File file(filepath);
        if (file.existsAsFile())
        {
            loadFromFile(file);
            break;
        }
    }
}

void MainComponent::loadFile()
{
    fileChooser = std::make_unique<juce::FileChooser>(
        "Select Measurement File",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
        "*.mqx;*.txt;*.frd"
    );
    
    auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    
    fileChooser->launchAsync(flags, [this](const juce::FileChooser& fc) {
        auto file = fc.getResult();
        if (file.existsAsFile())
            loadFromFile(file);
    });
}

void MainComponent::loadFromFile(const juce::File& file)
{
    auto content = file.loadFileAsString();
    auto ext = file.getFileExtension().toLowerCase();
    
    if (ext == ".mqx")
        parseMqxFile(content);
    else if (ext == ".txt" || ext == ".frd")
        parseTxtFile(content, file.getFileNameWithoutExtension());
    else
    {
        statusLabel->setText("Unknown file type: " + ext, juce::dontSendNotification);
        return;
    }
    
    if (!speakers.empty())
    {
        updateChannelSelector();
        selectedIndex = 0;
        channelSelector->setSelectedItemIndex(0);
        statusLabel->setText("Loaded: " + file.getFileName() + " (" + 
                            juce::String((int)speakers.size()) + " channels)", 
                            juce::dontSendNotification);
    }
    else
    {
        statusLabel->setText("No data found in: " + file.getFileName(), juce::dontSendNotification);
    }
    
    repaint();
}

void MainComponent::parseTxtFile(const juce::String& content, const juce::String& name)
{
    speakers.clear();
    
    SpeakerData spk;
    spk.name = name;
    spk.color = kColors[0];
    
    auto lines = juce::StringArray::fromLines(content);
    
    for (const auto& line : lines)
    {
        auto trimmed = line.trim();
        if (trimmed.isEmpty()) continue;
        if (trimmed.startsWithChar('*') || trimmed.startsWithChar('#') || 
            trimmed.startsWithChar('%') || trimmed.startsWithChar('!'))
            continue;
        
        // Split by whitespace, tab, or comma
        juce::StringArray parts;
        parts.addTokens(trimmed.replace(",", " ").replace("\t", " "), " ", "");
        parts.removeEmptyStrings();
        
        if (parts.size() >= 2)
        {
            float freq = parts[0].getFloatValue();
            float mag = parts[1].getFloatValue();
            
            if (freq > 0 && freq <= 100000)
            {
                spk.frequencies.push_back(freq);
                spk.magnitude.push_back(mag);
            }
        }
    }
    
    if (!spk.frequencies.empty())
        speakers.push_back(spk);
}

void MainComponent::parseMqxFile(const juce::String& content)
{
    speakers.clear();
    
    auto json = juce::JSON::parse(content);
    if (json.isVoid())
    {
        statusLabel->setText("Error: Invalid JSON in MQX file", juce::dontSendNotification);
        return;
    }
    
    // Get channel data map
    auto channelDataMap = json.getProperty("_channelDataMap", juce::var());
    auto measurements = json.getProperty("_measurements", juce::var());
    
    if (!channelDataMap.isObject())
    {
        statusLabel->setText("Error: No channel data in MQX", juce::dontSendNotification);
        return;
    }
    
    // Build map of channel GUID -> designation
    std::map<juce::String, juce::String> guidToName;
    std::map<juce::String, bool> guidIsSub;
    
    if (auto* obj = channelDataMap.getDynamicObject())
    {
        for (const auto& prop : obj->getProperties())
        {
            juce::String guid = prop.name.toString();
            auto chData = prop.value;
            
            juce::String designation = chData.getProperty("Designation", "").toString();
            if (designation.isEmpty())
                designation = "Ch " + juce::String(guidToName.size() + 1);
            
            // Clean up name
            designation = designation.replace("SPEAKER_", "").replace("_", " ");
            
            guidToName[guid] = designation;
            guidIsSub[guid] = designation.containsIgnoreCase("sub") || designation.containsIgnoreCase("sw");
        }
    }
    
    // Parse measurements
    if (measurements.isArray())
    {
        std::map<juce::String, std::vector<float>> irByChannel;
        std::map<juce::String, int> sampleRateByChannel;
        
        auto* measArray = measurements.getArray();
        for (int i = 0; i < measArray->size(); ++i)
        {
            auto& meas = measArray->getReference(i);
            
            juce::String channelGuid = meas.getProperty("ChannelGuid", "").toString();
            juce::String dataB64 = meas.getProperty("Data", "").toString();
            int sampleRate = (int)meas.getProperty("SampleRate", 48000);
            
            if (channelGuid.isEmpty() || dataB64.isEmpty())
                continue;
            
            // Only take first measurement per channel
            if (irByChannel.find(channelGuid) != irByChannel.end())
                continue;
            
            // Decode Base64
            auto decoded = base64Decode(dataB64);
            if (decoded.empty())
                continue;
            
            // Convert to float array
            int numSamples = (int)decoded.size() / 4;
            std::vector<float> ir(numSamples);
            
            for (int j = 0; j < numSamples; ++j)
            {
                uint32_t bits = decoded[j*4] | (decoded[j*4+1] << 8) | 
                               (decoded[j*4+2] << 16) | (decoded[j*4+3] << 24);
                std::memcpy(&ir[j], &bits, 4);
            }
            
            irByChannel[channelGuid] = ir;
            sampleRateByChannel[channelGuid] = sampleRate;
        }
        
        // Convert IRs to frequency response
        int colorIdx = 0;
        for (auto& [guid, ir] : irByChannel)
        {
            if (ir.size() < 1024)
                continue;
            
            SpeakerData spk;
            spk.name = guidToName.count(guid) ? guidToName[guid] : "Unknown";
            spk.color = kColors[colorIdx % 7];
            spk.isSub = guidIsSub.count(guid) ? guidIsSub[guid] : false;
            colorIdx++;
            
            int sr = sampleRateByChannel[guid];
            computeFFT(ir, sr, spk.frequencies, spk.magnitude);
            
            if (!spk.frequencies.empty())
                speakers.push_back(spk);
        }
    }
}

std::vector<uint8_t> MainComponent::base64Decode(const juce::String& input)
{
    static const char* b64chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    static int b64index[256] = {0};
    static bool initialized = false;
    
    if (!initialized)
    {
        for (int i = 0; i < 256; ++i) b64index[i] = -1;
        for (int i = 0; i < 64; ++i) b64index[(int)b64chars[i]] = i;
        initialized = true;
    }
    
    std::vector<uint8_t> result;
    result.reserve(input.length() * 3 / 4);
    
    int val = 0, valb = -8;
    for (int i = 0; i < input.length(); ++i)
    {
        char c = (char)input[i];
        if (b64index[(int)(unsigned char)c] == -1) continue;
        
        val = (val << 6) + b64index[(int)(unsigned char)c];
        valb += 6;
        
        if (valb >= 0)
        {
            result.push_back((uint8_t)((val >> valb) & 0xFF));
            valb -= 8;
        }
    }
    
    return result;
}

void MainComponent::computeFFT(const std::vector<float>& ir, int sampleRate,
                                std::vector<float>& outFreq, std::vector<float>& outMag)
{
    outFreq.clear();
    outMag.clear();
    
    // Use power of 2 FFT size
    int fftOrder = 13;  // 8192
    int fftSize = 1 << fftOrder;
    
    if ((int)ir.size() < fftSize)
        return;
    
    juce::dsp::FFT fft(fftOrder);
    
    // Prepare data (interleaved real/imag)
    std::vector<float> fftData(fftSize * 2, 0.0f);
    
    // Apply window and copy IR
    for (int i = 0; i < fftSize; ++i)
    {
        float window = 0.5f * (1.0f - std::cos(2.0f * juce::MathConstants<float>::pi * i / (fftSize - 1)));
        fftData[i] = ir[i] * window;
    }
    
    fft.performRealOnlyForwardTransform(fftData.data());
    
    // Extract magnitude spectrum
    for (int i = 1; i < fftSize / 2; ++i)
    {
        float freq = (float)i * sampleRate / fftSize;
        
        if (freq < 15 || freq > 22000)
            continue;
        
        float re = fftData[i * 2];
        float im = fftData[i * 2 + 1];
        float mag = std::sqrt(re * re + im * im);
        float db = 20.0f * std::log10(std::max(mag, 1e-10f));
        
        // Offset to reasonable SPL range
        db += 90.0f;
        
        outFreq.push_back(freq);
        outMag.push_back(db);
    }
    
    // Smooth the response (1/12 octave)
    if (outFreq.size() > 20)
    {
        std::vector<float> smoothed = outMag;
        for (size_t i = 5; i < outMag.size() - 5; ++i)
        {
            float sum = 0;
            int count = 0;
            float centerFreq = outFreq[i];
            float lowFreq = centerFreq / 1.03f;
            float highFreq = centerFreq * 1.03f;
            
            for (size_t j = 0; j < outFreq.size(); ++j)
            {
                if (outFreq[j] >= lowFreq && outFreq[j] <= highFreq)
                {
                    sum += outMag[j];
                    count++;
                }
            }
            if (count > 0)
                smoothed[i] = sum / count;
        }
        outMag = smoothed;
    }
}

void MainComponent::updateChannelSelector()
{
    channelSelector->clear();
    for (size_t i = 0; i < speakers.size(); ++i)
        channelSelector->addItem(speakers[i].name, (int)i + 1);
    
    if (!speakers.empty())
        channelSelector->setSelectedItemIndex(0);
}

void MainComponent::drawGraph(juce::Graphics& g, juce::Rectangle<int> area)
{
    float left = (float)area.getX();
    float top = (float)area.getY();
    float width = (float)area.getWidth();
    float height = (float)area.getHeight();
    
    // Background
    g.setColour(juce::Colour(0xFF161B22));
    g.fillRoundedRectangle(area.toFloat(), 8.0f);
    
    // Grid
    g.setColour(juce::Colour(0xFF30363D));
    
    float freqLines[] = { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };
    for (float f : freqLines)
    {
        float x = freqToX(f, left, width);
        g.drawVerticalLine((int)x, top, top + height);
        
        g.setColour(juce::Colour(0xFF8B949E));
        g.setFont(11.0f);
        juce::String label = (f >= 1000) ? juce::String(f / 1000.0f, 0) + "k" : juce::String((int)f);
        g.drawText(label, (int)x - 20, (int)(top + height + 5), 40, 15, juce::Justification::centred);
        g.setColour(juce::Colour(0xFF30363D));
    }
    
    for (float db = 50.0f; db <= 95.0f; db += 5.0f)
    {
        float y = dbToY(db, top, height);
        g.drawHorizontalLine((int)y, left, left + width);
        
        g.setColour(juce::Colour(0xFF8B949E));
        g.drawText(juce::String((int)db), (int)left - 32, (int)y - 8, 28, 16, juce::Justification::right);
        g.setColour(juce::Colour(0xFF30363D));
    }
    
    // Draw target if enabled
    if (showTarget && selectedIndex >= 0 && selectedIndex < (int)speakers.size())
    {
        float refLevel = 75.0f;
        auto& sel = speakers[selectedIndex];
        if (!sel.magnitude.empty())
        {
            // Find median in 500-2000Hz
            std::vector<float> mids;
            for (size_t i = 0; i < sel.frequencies.size(); ++i)
                if (sel.frequencies[i] >= 500 && sel.frequencies[i] <= 2000)
                    mids.push_back(sel.magnitude[i]);
            if (!mids.empty())
            {
                std::sort(mids.begin(), mids.end());
                refLevel = mids[mids.size() / 2];
            }
        }
        drawTargetCurve(g, refLevel, left, top, width, height);
    }
    
    // Draw all curves
    for (size_t i = 0; i < speakers.size(); ++i)
        drawCurve(g, speakers[i], left, top, width, height, (int)i == selectedIndex);
    
    // Title
    g.setColour(juce::Colours::white);
    g.setFont(16.0f);
    juce::String title = "Frequency Response";
    if (selectedIndex >= 0 && selectedIndex < (int)speakers.size())
        title += " - " + speakers[selectedIndex].name;
    g.drawText(title, area.getX(), area.getY() - 25, area.getWidth(), 20, juce::Justification::centred);
    
    // Legend
    int legendY = (int)top + 10;
    for (size_t i = 0; i < speakers.size(); ++i)
    {
        g.setColour(speakers[i].color);
        g.fillRoundedRectangle(left + width - 100, (float)legendY, 10.0f, 10.0f, 2.0f);
        g.setColour(juce::Colours::white.withAlpha((int)i == selectedIndex ? 1.0f : 0.5f));
        g.setFont(11.0f);
        g.drawText(speakers[i].name, (int)(left + width - 85), legendY - 1, 80, 14, juce::Justification::left);
        legendY += 16;
    }
}

void MainComponent::drawCurve(juce::Graphics& g, const SpeakerData& speaker,
                               float left, float top, float width, float height, bool selected)
{
    if (speaker.frequencies.size() < 2) return;
    
    juce::Path path;
    bool first = true;
    
    for (size_t i = 0; i < speaker.frequencies.size(); ++i)
    {
        float x = freqToX(speaker.frequencies[i], left, width);
        float y = dbToY(speaker.magnitude[i], top, height);
        y = juce::jlimit(top, top + height, y);
        
        if (first) { path.startNewSubPath(x, y); first = false; }
        else path.lineTo(x, y);
    }
    
    if (selected)
    {
        // Glow
        g.setColour(speaker.color.withAlpha(0.25f));
        g.strokePath(path, juce::PathStrokeType(7.0f, juce::PathStrokeType::curved));
    }
    
    g.setColour(selected ? speaker.color : speaker.color.withAlpha(0.35f));
    g.strokePath(path, juce::PathStrokeType(selected ? 2.5f : 1.2f, juce::PathStrokeType::curved));
}

void MainComponent::drawTargetCurve(juce::Graphics& g, float refLevel,
                                     float left, float top, float width, float height)
{
    juce::Path path;
    bool first = true;
    
    for (float f = 20.0f; f <= 20000.0f; f *= 1.05f)
    {
        float db = refLevel;
        
        // Bass shelf
        if (bassShelf > 0 && f < 200)
            db += bassShelf * std::exp(-f / 60.0f);
        
        // Tilt
        if (std::abs(tilt) > 0.01f && f > 1000)
            db += tilt * std::log2(f / 1000.0f);
        
        float x = freqToX(f, left, width);
        float y = dbToY(db, top, height);
        y = juce::jlimit(top, top + height, y);
        
        if (first) { path.startNewSubPath(x, y); first = false; }
        else path.lineTo(x, y);
    }
    
    // Dashed green line
    float dashPattern[] = { 8.0f, 4.0f };
    juce::PathStrokeType stroke(2.5f);
    stroke.createDashedStroke(path, path, dashPattern, 2);
    
    g.setColour(juce::Colour(0xFF7EE787));
    g.strokePath(path, juce::PathStrokeType(2.5f));
}

float MainComponent::freqToX(float freq, float left, float width)
{
    float minLog = std::log10(20.0f);
    float maxLog = std::log10(20000.0f);
    return left + width * (std::log10(std::max(20.0f, freq)) - minLog) / (maxLog - minLog);
}

float MainComponent::dbToY(float db, float top, float height)
{
    return top + height * (1.0f - (db - 50.0f) / 45.0f);
}
