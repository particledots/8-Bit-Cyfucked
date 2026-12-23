#include "Controls.h"
#include <CyfFontData.h>

using namespace CyfStyle;

// ------------------------------------------------------------------------------------------------ fonts (as Anamnesis)

namespace
{
    juce::Typeface::Ptr load (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }
    struct Faces
    {
        juce::Typeface::Ptr regular = load (CyfFontData::SpaceGroteskRegular_ttf, CyfFontData::SpaceGroteskRegular_ttfSize);
        juce::Typeface::Ptr medium  = load (CyfFontData::SpaceGroteskMedium_ttf, CyfFontData::SpaceGroteskMedium_ttfSize);
        juce::Typeface::Ptr title   = load (CyfFontData::MarcellusRegular_ttf, CyfFontData::MarcellusRegular_ttfSize);
    };
    Faces& faces() { static Faces f; return f; }

    juce::Font make (juce::Typeface::Ptr face, float size, float spacing)
    {
        // If a font could not be read for any reason, fall back to the system font rather than draw nothing.
        juce::FontOptions o = face != nullptr ? juce::FontOptions (face) : juce::FontOptions();
        juce::Font f (o.withPointHeight (size));
        if (spacing > 0.0f)
            f = f.withExtraKerningFactor (spacing / f.getHeight());
        return f;
    }
}

juce::Font CyfStyle::font (float size, bool medium, float spacing) { return make (medium ? faces().medium : faces().regular, size, spacing); }
juce::Font CyfStyle::titleFont() { return make (faces().title, titleSize, 3.0f); }

namespace CyfDraw
{
    std::vector<Drawn>* recorder = nullptr;

    void put (const juce::Component& c, juce::Graphics& g, const juce::String& s, const juce::Font& f, float x, float y, juce::Colour colour,
              juce::Justification just)
    {
        textIn (g, s, f, x, y, colour, just);
        if (recorder == nullptr || s.isEmpty()) return;
        juce::GlyphArrangement ga;
        ga.addLineOfText (f, s, 0.0f, 0.0f);
        const auto ink = ga.getBoundingBox (0, -1, true);
        const float w = ink.getWidth();
        const float left = just == juce::Justification::centredLeft ? x : (just == juce::Justification::centredRight ? x - w : x - w * 0.5f);
        const float cap = f.getHeight() * 0.56f;                  // the height of the capitals
        juce::Rectangle<float> r (left, y - cap, w, cap + 1.0f);
        if (c.getParentComponent() != nullptr) r = r.translated ((float) c.getX(), (float) c.getY());
        recorder->push_back ({ s, r, c.getName() });
    }

    void lampFor (const juce::Component& c, juce::Graphics& g, float cx, float cy, bool lit, float r)
    {
        if (c.isEnabled()) { drawLamp (g, cx, cy, lit, r); return; }
        if (lit)
        {
            g.setColour (shade (c, lamp().withAlpha (0.22f)));
            g.fillEllipse (cx - r * 2.2f, cy - r * 2.2f, r * 4.4f, r * 4.4f);
            g.setColour (shade (c, lamp()));
            g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
        }
        else
        {
            g.setColour (shade (c, muted()));
            g.drawEllipse (cx - r + 0.3f, cy - r + 0.3f, r * 2.0f - 0.6f, r * 2.0f - 0.6f, 0.9f);
        }
    }

    const juce::Font& sectionFont() { static const juce::Font f = font (11.0f, false, 1.5f); return f; }
    const juce::Font& labelFont()   { static const juce::Font f = font (10.5f); return f; }
    const juce::Font& smallFont()   { static const juce::Font f = font (10.0f); return f; }
    const juce::Font& tinyFont()    { static const juce::Font f = font (9.5f); return f; }
    const juce::Font& bigFont()     { static const juce::Font f = font (12.0f); return f; }
}

// ------------------------------------------------------------------------------------------------ look

CyfLookAndFeel::CyfLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, menu());
    setColour (juce::PopupMenu::textColourId, text());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, lampFill());
    setColour (juce::PopupMenu::highlightedTextColourId, text());
    setColour (juce::ComboBox::textColourId, text());
    setColour (juce::ComboBox::backgroundColourId, panel());
    setColour (juce::ComboBox::outlineColourId, gold());
    setColour (juce::ComboBox::arrowColourId, gold());
    setColour (juce::BubbleComponent::backgroundColourId, menu());
    setColour (juce::BubbleComponent::outlineColourId, gold());
    setColour (juce::TooltipWindow::textColourId, text());
    setColour (juce::Label::textColourId, text());
}

void CyfLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& slider)
{
    const auto c = juce::Rectangle<int> (x, y, w, h).toFloat().getCentre();
    const float ring = (float) juce::jmin (w, h) * 0.5f - (float) CyfKnob::kRim - 0.5f, r = ring - CyfKnob::kGap;
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, ring, ring, 0.0f, start, end, true);
    g.setColour (CyfDraw::shade (slider, gold()));
    g.strokePath (arc, juce::PathStrokeType (1.4f));
    auto disc = [&] (float radius, juce::Colour fill, juce::Colour line, float lw)
    {
        g.setColour (CyfDraw::shade (slider, fill));
        g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
        g.setColour (CyfDraw::shade (slider, line));
        g.drawEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f, lw);
    };
    disc (r, skirt(), skirtLine(), 1.0f);
    disc (r * 0.68f, cap(), capLine(), 0.8f);

    const float a = start + pos * (end - start), sx = std::sin (a), sy = -std::cos (a);
    juce::Path p;
    p.startNewSubPath (c.x + 0.15f * r * sx, c.y + 0.15f * r * sy);
    p.lineTo (c.x + 0.62f * r * sx, c.y + 0.62f * r * sy);
    g.setColour (CyfDraw::shade (slider, pointer()));
    g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void CyfLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour (CyfDraw::shade (box, menu()));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (CyfDraw::shade (box, skirtLine()));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    juce::Path chevron;
    const float cx = (float) w - 10.0f, cy = (float) h * 0.5f;
    chevron.startNewSubPath (cx - 4.0f, cy - 2.0f);
    chevron.lineTo (cx, cy + 2.0f);
    chevron.lineTo (cx + 4.0f, cy - 2.0f);
    g.setColour (CyfDraw::shade (box, gold()));
    g.strokePath (chevron, juce::PathStrokeType (1.2f));
}

void CyfLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBorderSize (juce::BorderSize<int> (0));
    label.setBounds (0, 0, box.getWidth() - 14, box.getHeight());
    label.setFont (CyfDraw::labelFont());
}

// The text of a menu, on the same baseline as every other text of the panel.
void CyfLookAndFeel::drawLabel (juce::Graphics& g, juce::Label& label)
{
    auto* box = dynamic_cast<juce::ComboBox*> (label.getParentComponent());
    if (box == nullptr) { LookAndFeel_V4::drawLabel (g, label); return; }
    CyfDraw::put (*box, g, CyfMenu::shortName (label.getText()), CyfDraw::labelFont(), 8.0f, (float) label.getHeight() * 0.5f + 4.0f,
                  CyfDraw::shade (*box, text()));
}

// ------------------------------------------------------------------------------------------------ knob, menu

CyfKnob::CyfKnob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId)
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    setPopupDisplayEnabled (true, true, nullptr);
    setVelocityModeParameters (0.6, 1, 0.0, true, juce::ModifierKeys::shiftModifier);   // hold Shift for fine moves
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, *this);
    if (auto* p = state.getParameter (paramId))
        setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));     // double-click: back to default
}

CyfMenu::CyfMenu (juce::RangedAudioParameter& p, const juce::StringArray& items)
    : param (p), lowest (p.getNormalisableRange().start),
      attachment (p, [this] (float v) { setSelectedItemIndex (juce::roundToInt (v - lowest), juce::dontSendNotification); }, nullptr)
{
    addItemList (items, 1);
    onChange = [this] { if (getSelectedItemIndex() >= 0) attachment.setValueAsCompleteGesture (lowest + (float) getSelectedItemIndex()); };
    attachment.sendInitialUpdate();
}

juce::String CyfMenu::shortName (const juce::String& s)
{
    if (s.startsWith ("Octatonic")) return s.contains ("Whole-Half") ? "Octatonic W-H" : "Octatonic H-W";
    return s.startsWith ("Held") ? s : s.upToFirstOccurrenceOf (" (", false, false);
}

void CyfMenu::rename (const juce::StringArray& items)
{
    const int now = getSelectedItemIndex();
    for (int i = 0; i < items.size(); ++i) changeItemText (i + 1, items[i]);
    setSelectedItemIndex (-1, juce::dontSendNotification);
    setSelectedItemIndex (now, juce::dontSendNotification);
}

void CyfPresetMenu::showPopup()
{
    juce::PopupMenu m;
    for (int i = 0; i < getNumItems(); ++i) m.addItem (i + 1, getItemText (i), true, i == getSelectedItemIndex());
    m.setLookAndFeel (&getLookAndFeel());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withItemThatMustBeVisible (getSelectedId())
                         .withInitiallySelectedItem (getSelectedId()).withMinimumWidth (getWidth()).withMaximumNumColumns (1),
                     [safe = juce::Component::SafePointer<CyfPresetMenu> (this)] (int result)
                     {
                         if (safe == nullptr) return;
                         safe->hidePopup();
                         if (result > 0) safe->chosen (result - 1);
                     });
}

void CyfPresetMenu::chosen (int i)
{
    if (i != getSelectedItemIndex()) setSelectedItemIndex (i, juce::sendNotificationSync);
    else if (onSameAgain) onSameAgain();
}

// ------------------------------------------------------------------------------------------------ lamps

CyfLamp::CyfLamp (juce::RangedAudioParameter& p, int b, float r, bool w)
    : param (p), bit (b), radius (r), words (w),
      attachment (p, [this] (float x)
      {
          const bool on = bit < 0 ? x >= 0.5f : ((juce::roundToInt (x) >> bit) & 1) != 0;
          if (on != lit) { lit = on; repaint(); }
      }, nullptr)
{
    attachment.sendInitialUpdate();
}

void CyfLamp::paint (juce::Graphics& g)
{
    const float cx = (float) getWidth() * 0.5f, cy = words ? 10.0f : (float) getHeight() * 0.5f;
    CyfDraw::lampFor (*this, g, cx, cy, lit, radius);
    if (words) CyfDraw::put (*this, g, lit ? "on" : "off", CyfDraw::tinyFont(), cx, 30.0f, CyfDraw::shade (*this, muted()), juce::Justification::centred);
}

void CyfLamp::mouseDown (const juce::MouseEvent&)
{
    if (! isEnabled()) return;
    if (bit < 0) attachment.setValueAsCompleteGesture (lit ? 0.0f : 1.0f);
    else         attachment.setValueAsCompleteGesture ((float) (juce::roundToInt (param.convertFrom0to1 (param.getValue())) ^ (1 << bit)));
}

CyfViewLamp::CyfViewLamp (juce::String w) : word (std::move (w)) {}
void CyfViewLamp::paint (juce::Graphics& g)
{
    CyfDraw::lampFor (*this, g, 8.0f, (float) getHeight() * 0.5f, lit, 3.2f);
    CyfDraw::put (*this, g, word, CyfDraw::labelFont(), 17.0f, (float) getHeight() * 0.5f + 4.0f, lit ? text() : muted());
}

CyfIndicator::CyfIndicator (std::function<bool()> s, float r) : source (std::move (s)), radius (r)
{
    setInterceptsMouseClicks (false, false);
    look();
}
bool CyfIndicator::look()
{
    const bool now = source();
    if (now == lit) return false;
    lit = now;
    repaint();
    return true;
}
void CyfIndicator::paint (juce::Graphics& g) { drawLamp (g, (float) getWidth() * 0.5f, (float) getHeight() * 0.5f, lit, radius); }

CyfClockLamp::CyfClockLamp (CyfProcessor& p) : proc (p), seen (p.getDisplay().count.load()) { setInterceptsMouseClicks (false, false); }
bool CyfClockLamp::look()
{
    const auto& d = proc.getDisplay();
    const unsigned n = d.count.load();
    const bool was = left > 0;
    if (! d.running.load()) left = 0;
    else if (n != seen) left = 3;                               // a tenth of a second
    else if (left > 0) --left;
    seen = n;
    if (was == (left > 0)) return false;
    repaint();
    return true;
}
void CyfClockLamp::paint (juce::Graphics& g) { drawLamp (g, (float) getWidth() * 0.5f, (float) getHeight() * 0.5f, left > 0, 4.5f); }

CyfXor::CyfXor (CyfProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); look(); }
bool CyfXor::look()
{
    const auto& d = proc.getDisplay();
    const int g = d.gates.load();
    const bool now = d.running.load() && ((g ^ (g >> 7)) & 1) != 0;
    if (now == lit) return false;
    lit = now;
    repaint();
    return true;
}
void CyfXor::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (26.0f, 26.0f);
    g.setColour (lit ? lampFill() : panel());
    g.fillEllipse (r);
    g.setColour (lit ? lamp() : gold());
    g.drawEllipse (r, 1.2f);
    static const juce::Font f = font (9.0f);
    CyfDraw::put (*this, g, "XOR", f, r.getCentreX(), r.getCentreY() + 3.5f, lit ? text() : goldText(), juce::Justification::centred);
}

// ------------------------------------------------------------------------------------------------ number

CyfNumber::CyfNumber (juce::RangedAudioParameter& p)
    : param (p), attachment (p, [this] (float v) { value = juce::roundToInt (v); repaint(); }, nullptr)
{
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    attachment.sendInitialUpdate();
}
void CyfNumber::paint (juce::Graphics& g)
{
    CyfDraw::put (*this, g, juce::String (value), CyfDraw::labelFont(), 4.0f, (float) getHeight() * 0.5f + 4.0f, CyfDraw::shade (*this, muted()));
}
void CyfNumber::mouseDown (const juce::MouseEvent&)
{
    if (! isEnabled()) return;
    dragging = true;
    dragFrom = value;
    attachment.beginGesture();
}
void CyfNumber::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const auto& r = param.getNormalisableRange();
    const float to = juce::jlimit (r.start, r.end, (float) (dragFrom + juce::roundToInt ((e.mouseDownPosition.y - e.position.y) / pixelsPerStep)));
    if (juce::roundToInt (to) != value) attachment.setValueAsPartOfGesture (to);
}
void CyfNumber::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    attachment.endGesture();
}
void CyfNumber::mouseDoubleClick (const juce::MouseEvent&)
{
    if (isEnabled()) attachment.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue()));
}

// ------------------------------------------------------------------------------------------------ data scope

CyfDataScope::CyfDataScope (CyfProcessor& p, int i) : proc (p), input (i) { setInterceptsMouseClicks (false, false); look(); }

// Which voltages make the data change, given what is on the other jack. With an LFO on the other jack they move all the
// time, so none are drawn.
void CyfDataScope::work (const cyf::Settings& s)
{
    trips.clear();
    if (input == 0)
    {
        if (s.data1 == cyf::data1Empty || s.data2 == cyf::data2Lfo) return;
        if (s.data2 == cyf::data2Cut) { trips.push_back ((float) cyf::tripVolts (cyf::DataInput::open())); return; }
        for (bool high : { false, true }) trips.push_back ((float) cyf::tripVolts (cyf::DataInput::feedback (high)));
    }
    else if (s.data2 == cyf::data2Lfo)
    {
        if (s.data1 == cyf::data1Empty) trips.push_back ((float) cyf::tripVolts (cyf::DataInput::open()));
        if (s.data1 == cyf::data1Keys) for (double v : { 0.0, cyf::kKeyVolts }) trips.push_back ((float) cyf::tripVolts (cyf::DataInput::jack (v)));
    }
}

bool CyfDataScope::look()
{
    const auto s = proc.getReader().read();
    const auto& d = proc.getDisplay();
    const bool run = d.running.load();
    const auto& l = input == 0 ? s.lfo1 : s.lfo2;
    bool changed = first;
    if (first || ! (l == lfo) || s.data1 != data1 || s.data2 != data2)
    {
        lfo = l; data1 = s.data1; data2 = s.data2;
        isLfo = input == 0 ? s.data1HasLfo() : s.data2 == cyf::data2Lfo;
        work (s);
        first = false;
        changed = true;
    }
    const int n = d.clock.load(), g = d.gates.load();
    float at = -1.0f, v = 0.0f;
    if (isLfo && run)
    {
        const int span = 2 * lfo.steps, k = n % span;
        at = ((float) k + 0.5f) / (float) span;
        v = (float) lfo.volts (input, k % lfo.steps);
    }
    if (input == 0 && s.data1HasKeys() && run && d.dataKey.load()) v = (float) cyf::kKeyVolts;
    if (input == 1 && s.data2 == cyf::data2Feedback && run && ((g ^ (g >> 7)) & 1) != 0) v = (float) cyf::kFeedbackVolts;
    if (! juce::approximatelyEqual (at, place) || ! juce::approximatelyEqual (v, volts)) { place = at; volts = v; changed = true; }
    if (changed) repaint();
    return changed;
}

void CyfDataScope::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (CyfDraw::shade (*this, skirtLine()));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    const float w = r.getWidth() - 6.0f, x0 = r.getX() + 3.0f, mid = r.getCentreY(), scale = (r.getHeight() * 0.5f - 4.0f) / 5.0f;
    auto y = [&] (double v) { return mid - (float) juce::jlimit (-5.0, 5.0, v) * scale; };
    g.setColour (CyfDraw::shade (*this, muted()));
    for (float t : trips)
    {
        const float dash[] = { 2.0f, 3.0f };
        g.drawDashedLine ({ x0, y (t), x0 + w, y (t) }, dash, 2, 0.7f);
    }
    juce::Path p;
    if (isLfo && lfo.shape == cyf::shapeRandom)
    {
        for (int i = 0; i < 2 * lfo.steps; ++i)
        {
            const float a = x0 + w * (float) i / (float) (2 * lfo.steps), b = x0 + w * (float) (i + 1) / (float) (2 * lfo.steps), v = y (lfo.volts (input, i % lfo.steps));
            if (i == 0) p.startNewSubPath (a, v); else p.lineTo (a, v);
            p.lineTo (b, v);
        }
    }
    else if (isLfo)
    {
        const int n = 64;
        for (int i = 0; i <= n; ++i)
        {
            const double v = 5.0 * lfo.level / 100.0 * cyf::shapeAt (lfo.shape, 2.0 * i / n + (i == n ? -1.0e-9 : 0.0)) + lfo.offset;
            if (i == 0) p.startNewSubPath (x0, y (v)); else p.lineTo (x0 + w * (float) i / (float) n, y (v));
        }
    }
    else
    {
        p.startNewSubPath (x0, y (volts));
        p.lineTo (x0 + w, y (volts));
    }
    g.setColour (CyfDraw::shade (*this, text().withAlpha (0.78f)));
    g.strokePath (p, juce::PathStrokeType (1.1f));
    if (place >= 0.0f)
    {
        g.setColour (lamp());
        g.fillEllipse (x0 + w * place - 2.6f, y (volts) - 2.6f, 5.2f, 5.2f);
    }
}

// ------------------------------------------------------------------------------------------------ CV scope

CyfCvScope::CyfCvScope (CyfProcessor& p, int c) : proc (p), cv (c) { setInterceptsMouseClicks (false, false); }

bool CyfCvScope::look()
{
    const auto& d = proc.getDisplay();
    const unsigned n = d.count.load();
    const int last = n == 0 ? -1 : d.history[(n - 1) % CyfDisplay::kHistory].load();
    if (n == seen && last == newest) return false;
    seen = n;
    newest = last;
    repaint();
    return true;
}

void CyfCvScope::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (skirtLine());
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    const int have = (int) juce::jmin ((unsigned) kSteps, seen);
    if (have == 0) return;
    const auto& d = proc.getDisplay();
    const float w = (float) getWidth() - 10.0f, h = (float) getHeight() - 10.0f, stepW = w / (float) kSteps;
    juce::Path p;
    float x = 5.0f + stepW * (float) (kSteps - have), y = 0.0f;
    for (int i = 0; i < have; ++i)
    {
        const int outputs = d.history[(seen - (unsigned) (have - i)) % CyfDisplay::kHistory].load();
        y = 5.0f + h * (1.0f - (float) cyf::cvValue ((unsigned) outputs, cv));
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        x += stepW;
        p.lineTo (x, y);
    }
    g.setColour (text().withAlpha (0.78f));
    g.strokePath (p, juce::PathStrokeType (1.1f));
    g.setColour (lamp());
    g.fillEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f);
}

// ------------------------------------------------------------------------------------------------ texts

namespace
{
    float anchor (const juce::Component& c, juce::Justification j)
    {
        return j == juce::Justification::centredLeft ? 0.0f : (j == juce::Justification::centredRight ? (float) c.getWidth() : (float) c.getWidth() * 0.5f);
    }
}

CyfWord::CyfWord (juce::String s, const juce::Font& f, juce::Colour c, juce::Justification j) : text (std::move (s)), font (f), colour (c), just (j)
{
    setInterceptsMouseClicks (false, false);
}
void CyfWord::paint (juce::Graphics& g) { CyfDraw::put (*this, g, text, font, anchor (*this, just), (float) getHeight() - 4.0f, CyfDraw::shade (*this, colour), just); }

CyfText::CyfText (std::function<juce::String()> s, const juce::Font& f, juce::Colour c, juce::Justification j)
    : source (std::move (s)), font (f), colour (c), just (j)
{
    setInterceptsMouseClicks (false, false);
    look();
}
bool CyfText::look()
{
    const auto now = source();
    if (now == text) return false;
    text = now;
    repaint();
    return true;
}
void CyfText::paint (juce::Graphics& g) { CyfDraw::put (*this, g, text, font, anchor (*this, just), (float) getHeight() - 4.0f, CyfDraw::shade (*this, colour), just); }
