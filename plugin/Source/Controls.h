// The panel's own controls: knobs, menus, lamps, number fields, scopes and live texts, and the look of menus and pop-ups.
// Built on CELLOMATA 1015's (themselves Anamnesis 0.3.1's), drawn as in the draft approved on 2026-12-22.

#pragma once

#include "PluginProcessor.h"
#include "Style.h"

#include <functional>
#include <vector>

namespace CyfDraw
{
    // Every text on the panel is drawn through here, so the check program can list them and prove that each fits and none
    // touches another. x, y are inside `c`; the list holds panel units.
    struct Drawn { juce::String text; juce::Rectangle<float> area; juce::String where; };
    extern std::vector<Drawn>* recorder;                    // null except in the check program
    void put (const juce::Component& c, juce::Graphics&, const juce::String&, const juce::Font&, float x, float y, juce::Colour,
              juce::Justification = juce::Justification::centredLeft);

    // A disabled control is drawn in dimmed colours (not through a transparency layer, which costs far more to draw).
    inline juce::Colour shade (const juce::Component& c, juce::Colour colour) { return c.isEnabled() ? colour : colour.withMultipliedAlpha (CyfStyle::dimAlpha); }
    void lampFor (const juce::Component& c, juce::Graphics&, float cx, float cy, bool lit, float r);

    const juce::Font& sectionFont();    // section titles
    const juce::Font& labelFont();      // control labels and menus (10.5)
    const juce::Font& smallFont();      // values and notes (10)
    const juce::Font& tinyFont();       // 9.5
    const juce::Font& bigFont();        // note names (12)
}

class CyfLookAndFeel : public juce::LookAndFeel_V4
{
public:
    CyfLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return CyfDraw::labelFont(); }
    juce::Font getPopupMenuFont() override { return CyfStyle::font (13.0f); }
    juce::Font getSliderPopupFont (juce::Slider&) override { return CyfStyle::font (13.0f); }
    juce::Font getLabelFont (juce::Label&) override { return CyfDraw::labelFont(); }
    void drawLabel (juce::Graphics&, juce::Label&) override;
};

// Anything that looks at the plugin 30 times a second and redraws itself only when what it shows has changed.
struct Live
{
    virtual ~Live() = default;
    virtual bool look() = 0;            // true: something changed (and it has asked to be redrawn)
};

// A knob bound to one parameter: a cream cap on a black skirt inside its gold range arc. The arc ends kRim units from the
// component's edge; the skirt's radius is (width / 2 - kRim - kGap).
class CyfKnob : public juce::Slider
{
public:
    CyfKnob (juce::AudioProcessorValueTreeState&, const juce::String& paramId);
    static constexpr int kRim = 1;
    static constexpr float kGap = 4.5f;
    static int sizeFor (int skirt) { return 2 * (skirt + 6); }
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// A menu bound to one parameter: item i is the parameter's lowest value + i.
class CyfMenu : public juce::ComboBox
{
public:
    CyfMenu (juce::RangedAudioParameter&, const juce::StringArray& items);
    void rename (const juce::StringArray& items);           // the same entries under other names
    static constexpr float textRoom (float width) { return width - 26.0f; }
    // What the closed menu shows: the long scale names in short ("Double Harmonic"); the open menu has them in full.
    static juce::String shortName (const juce::String&);
private:
    juce::RangedAudioParameter& param;
    const float lowest;
    juce::ParameterAttachment attachment;
};

// The Preset menu: choosing the entry already shown loads it again (to undo changes).
class CyfPresetMenu : public CyfMenu
{
public:
    CyfPresetMenu (juce::RangedAudioParameter& p, const juce::StringArray& items) : CyfMenu (p, items) {}
    std::function<void()> onSameAgain;
    void showPopup() override;
    void chosen (int itemIndex);                            // what picking an entry does
};

// An on / off lamp bound to a switch, or to one bit of a number (bit >= 0: the start pattern). With words: "on" or "off" under it.
class CyfLamp : public juce::Component
{
public:
    CyfLamp (juce::RangedAudioParameter&, int bit, float radius, bool words);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    bool isLit() const { return lit; }
    void setWords (bool w) { if (w != words) { words = w; repaint(); } }
private:
    juce::RangedAudioParameter& param;
    const int bit;
    const float radius;
    bool words;
    bool lit = false;
    juce::ParameterAttachment attachment;
};

// One of the two lamps that choose the view of the register: a lamp and its word.
class CyfViewLamp : public juce::Component
{
public:
    explicit CyfViewLamp (juce::String word);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
    void setLit (bool on) { if (on != lit) { lit = on; repaint(); } }
    bool isLit() const { return lit; }
    std::function<void()> onClick;
private:
    const juce::String word;
    bool lit = false;
};

// A number to drag up or down (double-click: its default). For velocity and the MIDI channels.
class CyfNumber : public juce::Component
{
public:
    explicit CyfNumber (juce::RangedAudioParameter&);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    static constexpr float pixelsPerStep = 5.0f;
private:
    juce::RangedAudioParameter& param;
    int value = 0, dragFrom = 0;
    bool dragging = false;
    juce::ParameterAttachment attachment;
};

// A lamp that shows something of the plugin: a stage, a playing note, strobe.
class CyfIndicator : public juce::Component, public Live
{
public:
    CyfIndicator (std::function<bool()>, float radius);
    void paint (juce::Graphics&) override;
    bool look() override;
    bool isLit() const { return lit; }
private:
    std::function<bool()> source;
    const float radius;
    bool lit = false;
};

// The clock's lamp: a short flash on every clock.
class CyfClockLamp : public juce::Component, public Live
{
public:
    explicit CyfClockLamp (CyfProcessor&);
    void paint (juce::Graphics&) override;
    bool look() override;
    bool isLit() const { return left > 0; }
private:
    CyfProcessor& proc;
    unsigned seen = 0;
    int left = 0;
};

// The XOR of outputs 1 and 8: lit while the feedback is high.
class CyfXor : public juce::Component, public Live
{
public:
    explicit CyfXor (CyfProcessor&);
    void paint (juce::Graphics&) override;
    bool look() override;
    bool isLit() const { return lit; }
private:
    CyfProcessor& proc;
    bool lit = false;
};

// What goes into a data jack: the LFO over two of its cycles, with the voltages at which the data changes and the place the
// last clock looked at; or the feedback's voltage, or the keys'.
class CyfDataScope : public juce::Component, public Live
{
public:
    CyfDataScope (CyfProcessor&, int input);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    bool look() override;
    float shownVolts() const { return volts; }
    const std::vector<float>& tripLines() const { return trips; }
private:
    void work (const cyf::Settings&);
    CyfProcessor& proc;
    const int input;
    cyf::Lfo lfo;
    int data1 = -1, data2 = -1;
    bool isLfo = false, first = true;
    float volts = 0.0f, place = -1.0f;                      // place: 0..1 across the picture, -1 = none
    std::vector<float> trips;
};

// The last steps of one CV output.
class CyfCvScope : public juce::Component, public Live
{
public:
    CyfCvScope (CyfProcessor&, int cv);
    void paint (juce::Graphics&) override;
    bool look() override;
    static constexpr int kSteps = 13;
private:
    CyfProcessor& proc;
    const int cv;
    unsigned seen = 0;
    int newest = -1;
};

// A fixed word that dims together with its control.
class CyfWord : public juce::Component
{
public:
    CyfWord (juce::String, const juce::Font&, juce::Colour, juce::Justification);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
private:
    const juce::String text;
    const juce::Font font;
    const juce::Colour colour;
    const juce::Justification just;
};

// A text that follows the plugin (knob values, note names, the place in the song).
class CyfText : public juce::Component, public Live
{
public:
    CyfText (std::function<juce::String()>, const juce::Font&, juce::Colour, juce::Justification);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    bool look() override;
    const juce::String& shown() const { return text; }
private:
    std::function<juce::String()> source;
    const juce::Font font;
    juce::Colour colour;
    juce::Justification just;
    juce::String text;
};
