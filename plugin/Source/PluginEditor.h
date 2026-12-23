// The 8-Bit Cyfucked panel. Laid out at 1040 x 744 units like the approved draft (2026-12-22) and scaled to the window by the
// Zoom menu (75% to 200%).
//
// The register has two views, chosen with the lamps Line and Rotary: the eight stages in a row, or in a ring with the serial
// lamp in the middle (the mock approved on 2026-12-22). Both use the same controls, moved to other places.
//
// Drawing is split so the panel stays light to draw:
//   - the fixed artwork (frames, titles, labels, flow lines) is a child component drawn once into a stored picture (redrawn
//     only when the window opens or the zoom changes);
//   - 30 times a second the live parts (stages, notes, scopes, values, the place in the song) look at the plugin, and each
//     redraws itself only if what it shows has changed.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"

class CyfPanel : public juce::Component, private juce::Timer
{
public:
    explicit CyfPanel (CyfProcessor&);
    ~CyfPanel() override;

    std::function<void (int)> onZoomChosen;
    juce::ComboBox& getZoomMenu() { return zoomMenu; }

    // For the check program.
    juce::Component& getBackdrop() { return backdrop; }
    CyfIndicator& getStage (int i) { return *stages[(size_t) i]; }          // 0..7, 8 = serial
    CyfIndicator& getPlaying (int i) { return *playing[(size_t) i]; }
    CyfIndicator& getStrobe() { return *strobeLamp; }
    CyfXor& getXor() { return *xorLamp; }
    CyfClockLamp& getClock() { return *clockLamp; }
    CyfDataScope& getDataScope (int i) { return *dataScopes[(size_t) i]; }
    juce::String placeText() const { return place->shown(); }
    juce::String noteText (int i) const { return noteTexts[(size_t) i]->shown(); }
    juce::String melodyNoteText() const { return melodyText->shown(); }
    CyfIndicator& getMelodyLamp() { return *melodyLamp; }
    juce::Array<juce::Rectangle<int>> liveAreas() const;       // everything that can change by itself
    int tick();                                                // what the timer does; returns how many parts were redrawn
    void chooseView (int view);                                // as a click on Line or Rotary
    int shownViewNow() const { return shownView; }

private:
    struct Backdrop : public juce::Component
    {
        explicit Backdrop (CyfPanel& p) : owner (p) { setName ("artwork"); }
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g); }
        CyfPanel& owner;
    };
    using Group = std::vector<juce::Component*>;

    void timerCallback() override { tick(); }
    juce::RangedAudioParameter& param (const juce::String& id);
    template <typename T> T& own (T* c, const juce::String& id, juce::Rectangle<int> r);
    CyfKnob& knob (const juce::String& id, int cx, int cy, int skirt);
    CyfMenu& menu (const juce::String& id, const juce::StringArray& items, int x, int y, int w);
    CyfNumber& number (const juce::String& id, int x, int baseline, int w);
    CyfIndicator& indicator (std::function<bool()>, float cx, float cy, float r, const juce::String& name);
    CyfWord& word (const juce::String&, float x, float baseline, const juce::Font&, juce::Colour, juce::Justification = juce::Justification::centredLeft);
    CyfText& text (std::function<juce::String()>, int cx, int baseline, int w, const juce::Font&, juce::Colour);
    void buildData (int input, int x);
    void updateDims();
    void layoutView (int view);
    void paintBackdrop (juce::Graphics&);

    CyfProcessor& proc;
    CyfLookAndFeel lnf;
    Backdrop backdrop { *this };
    std::vector<std::unique_ptr<juce::Component>> parts;
    std::vector<Live*> live;
    juce::ComboBox zoomMenu;
    std::vector<CyfIndicator*> stages, playing;
    std::vector<CyfDataScope*> dataScopes;
    std::vector<CyfText*> noteTexts;
    CyfIndicator* strobeLamp = nullptr;
    CyfXor* xorLamp = nullptr;
    CyfClockLamp* clockLamp = nullptr;
    CyfText* place = nullptr;
    CyfMenu* lowestMenu = nullptr;
    CyfText* strobeText = nullptr;
    CyfText* melodyText = nullptr;
    CyfIndicator* melodyLamp = nullptr;
    std::vector<CyfKnob*> noteKnobs;
    std::vector<CyfLamp*> sendLamps;
    CyfViewLamp* viewLamps[2] {};
    int shownView = -1;
    Group lfoParts[2], strobeLfoParts, strobeKeyParts, keyParts, lengthParts, melodyParts, melodyScaleParts;
    int shownKey = -1;
};

class CyfEditor : public juce::AudioProcessorEditor
{
public:
    explicit CyfEditor (CyfProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    CyfPanel& getPanel() { return panel; }
    void applyZoom (int zoomIndex);

private:
    CyfProcessor& proc;
    CyfPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CyfEditor)
};
