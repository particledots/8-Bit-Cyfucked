#include "PluginEditor.h"

using namespace CyfStyle;
using namespace CyfDraw;

// ------------------------------------------------------------------------------------------------ the layout (units)

namespace
{
    constexpr auto kLeft = juce::Justification::centredLeft, kMid = juce::Justification::centred, kRight = juce::Justification::centredRight;

    struct Frame { float x, y, w, h; const char* title; float titleX; };
    constexpr Frame kClock  { 16, 62, 176, 170, "CLOCK", 32 },      kData1  { 204, 62, 290, 170, "DATA 1", 220 },
                    kData2  { 506, 62, 290, 170, "DATA 2", 522 },   kStrobe { 808, 62, 216, 170, "STROBE", 824 },
                    kReg    { 16, 260, 1008, 108, "8-STAGE REGISTER", 166 },
                    kGates  { 16, 396, 766, 148, "GATES", 32 },     kNotes  { 796, 396, 228, 148, "NOTES", 812 },
                    kCv     { 16, 572, 766, 156, "CV OUTPUTS", 32 }, kMelody { 796, 572, 228, 156, "MELODY", 812 };
    // The Rotary view: one frame in place of the register and the gates.
    constexpr Frame kRotary { 16, 260, 766, 284, "ROTARY", 62 };

    constexpr int kMenuH = 20;
    constexpr float kStageY = 330.0f, kXorX = 700.0f, kXorY = 282.0f, kStrobeX = 916.0f, kClockX = 40.0f;
    float columnX (int gate) { return gate < 8 ? 122.0f + 70.0f * (float) gate : 700.0f; }
    int cvX (int i) { return 34 + i * 176; }

    // The Rotary view. The ring: stage 1 at the top, then clockwise; the serial lamp in the middle.
    constexpr float kRingX = 399.0f, kRingY = 403.0f, kRingR = 58.0f;
    constexpr float kRingXorX = 850.0f, kRingXorY = 311.0f, kRingStrobeX = 970.0f, kRingStrobeY = 313.0f;
    juce::Point<float> ringAt (int stage, float r)             // stage 0..7
    {
        const float a = juce::MathConstants<float>::pi * 0.25f * (float) stage;
        return { kRingX + r * std::sin (a), kRingY - r * std::cos (a) };
    }
    // Where each gate's knob is: out from its stage lamp; the serial's in the top right corner.
    constexpr int kStation[9][2] = { { 399, 293 }, { 590, 325 }, { 668, 403 }, { 590, 481 }, { 399, 515 },
                                     { 208, 481 }, { 130, 403 }, { 208, 325 }, { 718, 304 } };

    void line (juce::Graphics& g, std::initializer_list<juce::Point<float>> pts, bool arrow, bool dashed = false)
    {
        juce::Path p;
        const std::vector<juce::Point<float>> v (pts);
        p.startNewSubPath (v[0]);
        for (size_t i = 1; i < v.size(); ++i) p.lineTo (v[i]);
        const juce::PathStrokeType s (1.3f);
        g.setColour (gold());
        if (dashed) { const float d[] = { 3.0f, 3.0f }; juce::Path q; s.createDashedStroke (q, p, d, 2); g.fillPath (q); }
        else g.strokePath (p.createPathWithRoundedCorners (3.0f), s);
        if (! arrow) return;
        const auto a = v[v.size() - 2], b = v.back();
        const float an = std::atan2 (b.y - a.y, b.x - a.x);
        juce::Path t;
        t.addTriangle (b, { b.x - 7.0f * std::cos (an - 0.45f), b.y - 7.0f * std::sin (an - 0.45f) }, { b.x - 7.0f * std::cos (an + 0.45f), b.y - 7.0f * std::sin (an + 0.45f) });
        g.fillPath (t);
    }

    juce::StringArray steps()
    {
        juce::StringArray a;
        for (int i = 1; i <= cyf::kMaxLfoSteps; ++i) a.add (juce::String (i) + (i == 1 ? " step" : " steps"));
        return a;
    }
    juce::StringArray percents (int lo, int hi)
    {
        juce::StringArray a;
        for (int i = lo; i <= hi; ++i) a.add (juce::String (i) + "%");
        return a;
    }
    juce::StringArray allNotes()
    {
        juce::StringArray a;
        for (int i = 0; i < 128; ++i) a.add (CyfParams::noteName (i));
        return a;
    }
    juce::StringArray lowestNotes (int key)
    {
        juce::StringArray a;
        for (int o = 0; o <= 6; ++o) a.add (CyfParams::noteName (24 + 12 * o + key));
        return a;
    }
}

// ------------------------------------------------------------------------------------------------ building the panel

juce::RangedAudioParameter& CyfPanel::param (const juce::String& id)
{
    auto* p = proc.getValueTreeState().getParameter (id);
    jassert (p != nullptr);
    return *p;
}

template <typename T> T& CyfPanel::own (T* c, const juce::String& id, juce::Rectangle<int> r)
{
    parts.emplace_back (c);
    c->setBounds (r);
    c->setComponentID (id);
    c->setName (id);
    addAndMakeVisible (*c);
    if (auto* l = dynamic_cast<Live*> (c)) live.push_back (l);
    return *c;
}

CyfKnob& CyfPanel::knob (const juce::String& id, int cx, int cy, int skirt)
{
    return own (new CyfKnob (proc.getValueTreeState(), id), id, juce::Rectangle<int> (CyfKnob::sizeFor (skirt), CyfKnob::sizeFor (skirt)).withCentre ({ cx, cy }));
}
CyfMenu& CyfPanel::menu (const juce::String& id, const juce::StringArray& items, int x, int y, int w)
{
    return own (new CyfMenu (param (id), items), id, { x, y, w, kMenuH });
}
CyfNumber& CyfPanel::number (const juce::String& id, int x, int baseline, int w)
{
    return own (new CyfNumber (param (id)), id, { x - 4, baseline - 13, w, 18 });
}
CyfIndicator& CyfPanel::indicator (std::function<bool()> source, float cx, float cy, float r, const juce::String& name)
{
    const int side = 2 * (int) std::ceil (r * 2.2f + 1.0f);
    auto& c = own (new CyfIndicator (std::move (source), r), "live " + name, juce::Rectangle<int> (side, side).withCentre (juce::Point<float> (cx, cy).roundToInt()));
    return c;
}
CyfWord& CyfPanel::word (const juce::String& s, float x, float baseline, const juce::Font& f, juce::Colour c, juce::Justification j)
{
    const int w = (int) std::ceil (widthOf (s, f)) + 4, ix = juce::roundToInt (x), b = juce::roundToInt (baseline);
    return own (new CyfWord (s, f, c, j), "word " + s, { j == kLeft ? ix : (j == kRight ? ix - w : ix - w / 2), b - 12, w, 16 });
}
CyfText& CyfPanel::text (std::function<juce::String()> source, int cx, int baseline, int w, const juce::Font& f, juce::Colour c)
{
    return own (new CyfText (std::move (source), f, c, kMid), "text", { cx - w / 2, baseline - 12, w, 16 });
}

void CyfPanel::buildData (int i, int x)
{
    using namespace CyfParams;
    menu (source[i], i == 0 ? data1Names : data2Names, x + 70, 80, 120);
    dataScopes.push_back (&own (new CyfDataScope (proc, i), "scope data " + juce::String (i + 1), { x + 202, 78, 76, 46 }));
    auto& group = lfoParts[i];
    group.push_back (&word ("Shape", (float) x + 54.0f, 148.0f, smallFont(), CyfStyle::text(), kMid));
    group.push_back (&menu (shape[i], shapeNames, x + 14, 158, 84));
    group.push_back (&word ("Length", (float) x + 140.0f, 148.0f, smallFont(), CyfStyle::text(), kMid));
    group.push_back (&menu (cycle[i], steps(), x + 103, 158, 74));
    group.push_back (&word ("Level", (float) x + 202.0f, 144.0f, smallFont(), CyfStyle::text(), kMid));
    group.push_back (&word ("Offset", (float) x + 252.0f, 144.0f, smallFont(), CyfStyle::text(), kMid));
    group.push_back (&knob (level[i], x + 202, 170, 15));
    group.push_back (&knob (offset[i], x + 252, 170, 15));
    auto* l = &param (level[i]);
    auto* o = &param (offset[i]);
    group.push_back (&text ([l] { return juce::String (juce::roundToInt (l->convertFrom0to1 (l->getValue()))) + "%"; }, x + 202, 200, 46, smallFont(), muted()));
    group.push_back (&text ([o]
    {
        const int tenths = juce::roundToInt (o->convertFrom0to1 (o->getValue()) * 10.0f);
        return (tenths > 0 ? "+" : (tenths < 0 ? "-" : "")) + juce::String (std::abs (tenths) / 10) + "." + juce::String (std::abs (tenths) % 10) + " V";
    }, x + 252, 200, 46, smallFont(), muted()));
}

CyfPanel::CyfPanel (CyfProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    using namespace CyfParams;
    const auto& d = proc.getDisplay();

    // The fixed artwork, drawn once into a stored picture
    backdrop.setBounds (0, 0, panelW, panelH);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    // ---- header
    for (int i = 0; i < CyfProcessor::kNumZooms; ++i)
        zoomMenu.addItem (juce::String (juce::roundToInt (CyfProcessor::kZooms[i] * 100.0f)) + "%", i + 1);
    zoomMenu.setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
    zoomMenu.setBounds (950, 17, 72, kMenuH);
    zoomMenu.setName ("zoom");
    zoomMenu.setComponentID ("zoom");
    zoomMenu.onChange = [this]
    {
        const int z = zoomMenu.getSelectedId() - 1;
        if (z >= 0 && onZoomChosen) onZoomChosen (z);
    };
    addAndMakeVisible (zoomMenu);
    own (new CyfPresetMenu (param (preset), presetNames), preset, { 58, 17, 130, kMenuH }).onSameAgain = [this] { proc.loadPreset(); };
    viewLamps[0] = &own (new CyfViewLamp ("Line"), "view line", { 798, 17, 46, kMenuH });
    viewLamps[1] = &own (new CyfViewLamp ("Rotary"), "view rotary", { 846, 17, 60, kMenuH });
    viewLamps[0]->onClick = [this] { chooseView (CyfProcessor::kViewLine); };
    viewLamps[1]->onClick = [this] { chooseView (CyfProcessor::kViewRotary); };

    // ---- clock
    menu (step, stepNames, 84, 80, 96);
    menu (restart, restartNames, 84, 108, 96);
    for (int i = 0; i < 8; ++i)
        own (new CyfLamp (param (startPattern), i, 4.0f, false), startPattern + juce::String (":") + juce::String (i),
             juce::Rectangle<int> (18, 18).withCentre ({ juce::roundToInt (36.0f + 19.4f * (float) i), 170 }));
    place = &text ([this]() -> juce::String
    {
        const auto& now = proc.getDisplay();
        if (! now.running.load()) return "runs while Logic plays";
        const int n = now.stepsInBar.load();
        const juce::String bar = "Bar " + juce::String (now.bar.load());
        return n > 1 ? bar + ", step " + juce::String (now.step.load()) + " of " + juce::String (n) : bar;
    }, 104, 214, 164, smallFont(), muted());

    // ---- data
    buildData (0, 204);
    buildData (1, 506);

    // ---- strobe
    menu (strobe, strobeNames, 876, 80, 134);
    strobeLfoParts.push_back (&word ("Length", 858.0f, 124.0f, smallFont(), CyfStyle::text(), kMid));
    strobeLfoParts.push_back (&menu (strobeLength, steps(), 820, 132, 76));
    strobeLfoParts.push_back (&knob (strobeWidth, 930, 142, 14));
    {
        auto* w = &param (strobeWidth);
        strobeLfoParts.push_back (&text ([w] { return "Open " + juce::String (juce::roundToInt (w->convertFrom0to1 (w->getValue()))) + "%"; }, 983, 146, 60, smallFont(), muted()));
    }
    strobeKeyParts.push_back (&word ("Key", 820.0f, 182.0f, labelFont(), CyfStyle::text()));
    strobeKeyParts.push_back (&menu (strobeKey, allNotes(), 876, 168, 134));
    menu (keys, keysNames, 876, 196, 134);

    // ---- register
    clockLamp = &own (new CyfClockLamp (proc), "live clock", juce::Rectangle<int> (24, 24).withCentre ({ (int) kClockX, 300 }));
    for (int i = 0; i < 9; ++i)
        stages.push_back (&indicator ([&d, i] { return d.running.load() && (((i < 8 ? d.stages.load() >> i : d.gates.load() >> 8)) & 1) != 0; }, columnX (i), kStageY, 5.5f,
                                      "stage " + juce::String (i + 1)));
    xorLamp = &own (new CyfXor (proc), "live xor", juce::Rectangle<int> (30, 30).withCentre ({ (int) kXorX, (int) kXorY }));
    strobeLamp = &indicator ([&d] { return d.running.load() && d.strobe.load(); }, kStrobeX, kStageY, 4.5f, "strobe");
    strobeText = &text ([&d]() -> juce::String { return ! d.running.load() ? "stopped" : (d.strobe.load() ? "outputs follow" : "outputs hold"); }, (int) kStrobeX, 352, 90, smallFont(), muted());

    // ---- gates
    for (int i = 0; i < 9; ++i)
    {
        const int x = (int) columnX (i);
        noteKnobs.push_back (&knob (noteId (i), x, 432, 17));
        auto* n = &param (noteId (i));
        auto* sc = &param (scale);
        auto* k = &param (key);
        auto real = [] (juce::RangedAudioParameter* q) { return juce::roundToInt (q->convertFrom0to1 (q->getValue())); };
        noteTexts.push_back (&text ([n, sc, k, real] { return noteName (cyf::quantize (real (n), real (sc), real (k))); }, x, 470, 46, bigFont(), CyfStyle::text()));
        sendLamps.push_back (&own (new CyfLamp (param (onId (i)), -1, 4.0f, true), onId (i), { x - 14, 480, 28, 34 }));
        playing.push_back (&indicator ([&d, i] { return ((d.sounding.load() >> i) & 1) != 0; }, (float) x, 528.0f, 3.0f, "playing " + juce::String (i + 1)));
    }

    // ---- notes
    menu (scale, scaleNames(), 864, 408, 146);
    keyParts.push_back (&word ("Key", 808.0f, 448.0f, labelFont(), CyfStyle::text()));
    keyParts.push_back (&menu (key, keyNames, 864, 434, 60));
    menu (gate, gateNames, 864, 460, 146);
    lengthParts.push_back (&word ("Length", 808.0f, 500.0f, labelFont(), CyfStyle::text()));
    lengthParts.push_back (&menu (gateLength, percents (5, 100), 864, 486, 60));
    number (velocity, 866, 526, 30);
    number (noteChannel, 958, 526, 26);

    // ---- CV outputs
    for (int i = 0; i < 4; ++i)
    {
        own (new CyfLamp (param (cvOnIds[i]), -1, 4.0f, false), cvOnIds[i], juce::Rectangle<int> (20, 20).withCentre ({ cvX (i) + 6, 598 }));
        own (new CyfCvScope (proc, i), "scope cv " + juce::String (i + 1), { cvX (i), 610, 146, 52 });
    }
    number (ccChannel, 752, 713, 22);

    // ---- melody. Everything but its switch is dimmed while it is off; Lowest and Range also with Scale Off.
    own (new CyfLamp (param (melodyOn), -1, 4.0f, false), melodyOn, juce::Rectangle<int> (20, 20).withCentre ({ 814, 594 }));
    // The note the melody is holding: a dash and an unlit lamp while it plays none.
    melodyParts.push_back (&word ("Note", 906.0f, 598.0f, labelFont(), CyfStyle::text()));
    melodyText = &text ([&d]() -> juce::String { const int m = d.melody.load(); return m < 0 ? juce::String ("-") : CyfParams::noteName (m); }, 964, 598, 46, bigFont(), CyfStyle::text());
    melodyParts.push_back (melodyText);
    melodyLamp = &indicator ([&d] { return d.melody.load() >= 0; }, 998.0f, 594.0f, 3.0f, "melody note");
    melodyParts.push_back (melodyLamp);
    melodyParts.push_back (&word ("From", 808.0f, 622.0f, labelFont(), CyfStyle::text()));
    melodyParts.push_back (&menu (melodyFrom, melodyFromNames, 864, 608, 74));
    melodyParts.push_back (&word ("Ch", 950.0f, 622.0f, labelFont(), CyfStyle::text()));
    melodyParts.push_back (&number (melodyChannel, 968, 622, 26));
    melodyParts.push_back (&word ("Plays", 808.0f, 648.0f, labelFont(), CyfStyle::text()));
    melodyParts.push_back (&menu (melodyPlays, melodyPlaysNames, 864, 634, 146));
    melodyScaleParts.push_back (&word ("Lowest", 808.0f, 674.0f, labelFont(), CyfStyle::text()));
    melodyScaleParts.push_back (lowestMenu = &menu (melodyLowest, lowestNotes (0), 864, 660, 74));
    melodyScaleParts.push_back (&word ("Range", 808.0f, 700.0f, labelFont(), CyfStyle::text()));
    melodyScaleParts.push_back (&menu (melodyRange, melodyRangeNames, 864, 686, 146));

    updateDims();
    layoutView (proc.getView());
    startTimerHz (30);
}

CyfPanel::~CyfPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

// Puts the register's lamps, the nine gates' controls, XOR and strobe where the view has them, and has the fixed artwork
// drawn anew. Nothing else moves.
void CyfPanel::layoutView (int view)
{
    shownView = view;
    const bool ring = view == CyfProcessor::kViewRotary;
    auto centre = [] (juce::Component* c, float x, float y) { c->setCentrePosition (juce::roundToInt (x), juce::roundToInt (y)); };
    for (int i = 0; i < 9; ++i)
    {
        const size_t n = (size_t) i;
        const int x = (int) columnX (i), sx = kStation[i][0], sy = kStation[i][1];
        const auto at = i < 8 ? ringAt (i, kRingR) : juce::Point<float> (kRingX, kRingY);
        centre (stages[n], ring ? at.x : (float) x, ring ? at.y : kStageY);
        centre (noteKnobs[n], (float) (ring ? sx : x), (float) (ring ? sy : 432));
        noteTexts[n]->setBounds (ring ? juce::Rectangle<int> (sx + 23, sy - 11, 34, 16) : juce::Rectangle<int> (x - 23, 458, 46, 16));
        sendLamps[n]->setWords (! ring);
        sendLamps[n]->setBounds (ring ? juce::Rectangle<int> (sx - 41, sy - 9, 18, 18) : juce::Rectangle<int> (x - 14, 480, 28, 34));
        centre (playing[n], (float) (ring ? sx + 40 : x), (float) (ring ? sy + 12 : 528));
    }
    centre (xorLamp, ring ? kRingXorX : kXorX, ring ? kRingXorY : kXorY);
    centre (strobeLamp, ring ? kRingStrobeX : kStrobeX, ring ? kRingStrobeY : kStageY);
    strobeText->setCentrePosition ((int) (ring ? kRingStrobeX : kStrobeX), ring ? 336 : 348);
    for (int v = 0; v < 2; ++v) viewLamps[v]->setLit (v == view);
    backdrop.repaint();
    repaint();
}

void CyfPanel::chooseView (int view)
{
    proc.setView (view);
    if (proc.getView() != shownView) layoutView (proc.getView());
}

// A control that does nothing at the moment is dimmed.
void CyfPanel::updateDims()
{
    const auto s = proc.getReader().read();
    auto set = [] (Group& group, bool on)
    {
        for (auto* c : group) c->setEnabled (on);              // a disabled control draws itself dimmed
    };
    set (lfoParts[0], s.data1HasLfo());
    set (lfoParts[1], s.data2 == cyf::data2Lfo);
    set (strobeLfoParts, s.strobe == cyf::strobeLfo);
    set (strobeKeyParts, s.strobeUsesKey());
    set (keyParts, s.scale != 0);
    set (lengthParts, s.gateMode == cyf::gateEveryStep);
    set (melodyParts, s.melodyOn);
    set (melodyScaleParts, s.melodyOn && s.scale != 0);
    dataScopes[0]->setEnabled (s.data1 != cyf::data1Empty);
    dataScopes[1]->setEnabled (s.data2 != cyf::data2Cut);
    if (s.key != shownKey)
    {
        shownKey = s.key;
        lowestMenu->rename (lowestNotes (s.key));
    }
}

int CyfPanel::tick()
{
    if (proc.getView() != shownView) layoutView (proc.getView());        // a saved setting was loaded
    updateDims();
    int n = 0;
    for (auto* l : live) n += l->look() ? 1 : 0;
    return n;
}

juce::Array<juce::Rectangle<int>> CyfPanel::liveAreas() const
{
    juce::Array<juce::Rectangle<int>> a;
    for (auto* l : live) a.add (dynamic_cast<juce::Component*> (l)->getBounds());
    return a;
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void CyfPanel::paintBackdrop (juce::Graphics& g)
{
    const auto& c = backdrop;
    auto label = [&] (const juce::String& s, float x, float y, juce::Justification j = kLeft) { put (c, g, s, labelFont(), x, y, CyfStyle::text(), j); };
    auto small = [&] (const juce::String& s, float x, float y, juce::Colour col, juce::Justification j = kMid) { put (c, g, s, smallFont(), x, y, col, j); };

    g.setColour (panel());
    g.fillRoundedRectangle (backdrop.getLocalBounds().toFloat(), 12.0f);

    // ---- header
    put (c, g, juce::String (JucePlugin_Name).toUpperCase(), titleFont(), 520.0f, titleBaseline, goldText(), kMid);
    g.setColour (gold());
    g.fillRect (250.0f, 26.55f, ornamentLeftEnd - 250.0f, 0.9f);
    g.fillRect (ornamentRightStart, 26.55f, 790.0f - ornamentRightStart, 0.9f);
    label ("Preset", 18.0f, 31.0f);
    label ("Zoom", 912.0f, 31.0f);

    // ---- section frames, each with its title set into the top line
    const bool ring = shownView == CyfProcessor::kViewRotary;
    std::vector<Frame> frames { kClock, kData1, kData2, kStrobe, kNotes, kCv, kMelody };
    if (ring) frames.push_back (kRotary);
    else { frames.push_back (kReg); frames.push_back (kGates); }
    for (const auto& f : frames)
    {
        g.setColour (gold());
        g.drawRoundedRectangle (f.x, f.y, f.w, f.h, 6.0f, 0.9f);
        g.setColour (panel());
        g.fillRect (f.titleX - 6.0f, f.y - 6.0f, widthOf (f.title, sectionFont()) + 12.0f, 12.0f);
        put (c, g, f.title, sectionFont(), f.titleX, f.y + 4.0f, goldText());
    }

    // ---- flow lines. Both data inputs, mixed, into stage 1; each stage into the next; the XOR to Data 2; the clock and
    // strobe; the gates to their notes; the register to the CVs, and each CV to the next. In the Line view outputs 1 and 8
    // also have their lines to the XOR; in the Rotary view it says so in words.
    line (g, { { kClockX, 232 }, { kClockX, 289 } }, true);
    if (! ring)
    {
        line (g, { { 556, 232 }, { 556, 250 }, { 66, 250 }, { 66, kStageY }, { columnX (0) - 18, kStageY } }, true);
        line (g, { { 350, 232 }, { 350, 250 } }, false);
        g.fillEllipse (347.4f, 247.4f, 5.2f, 5.2f);
        line (g, { { columnX (0), kStageY - 15 }, { columnX (0), kXorY }, { kXorX - 13, kXorY } }, true);
        line (g, { { columnX (7), kStageY - 15 }, { columnX (7), kXorY + 10 }, { kXorX - 9, kXorY + 10 } }, false);
        line (g, { { kXorX, kXorY - 13 }, { kXorX, 232 } }, true);
        line (g, { { kStrobeX, 232 }, { kStrobeX, 318 } }, true);
        for (int i = 0; i < 8; ++i) line (g, { { columnX (i) + 18, kStageY }, { columnX (i + 1) - 18, kStageY } }, true, i == 7);
        for (int i = 0; i < 9; ++i) line (g, { { columnX (i), 368 }, { columnX (i), 396 } }, true);
        line (g, { { 72, 368 }, { 72, 380 }, { 8, 380 }, { 8, 636 }, { 16, 636 } }, true);
    }
    else
    {
        line (g, { { 556, 232 }, { 556, 250 }, { 350, 250 }, { 350, ringAt (0, kRingR).y }, { kRingX - 14, ringAt (0, kRingR).y } }, true);
        line (g, { { 350, 232 }, { 350, 250 } }, false);
        g.fillEllipse (347.4f, 247.4f, 5.2f, 5.2f);
        line (g, { { kRingXorX, kRingXorY - 13 }, { kRingXorX, 250 }, { 770, 250 }, { 770, 232 } }, true);
        line (g, { { kRingStrobeX, 232 }, { kRingStrobeX, kRingStrobeY - 12 } }, true);
        // from each stage lamp out to its knob
        line (g, { { 399, 332 }, { 399, 316 } }, false);
        line (g, { { 449, 353 }, { 477, 325 }, { 546, 325 } }, false);
        line (g, { { 470, 403 }, { 624, 403 } }, false);
        line (g, { { 449, 453 }, { 477, 481 }, { 546, 481 } }, false);
        line (g, { { 399, 474 }, { 399, 492 } }, false);
        line (g, { { 349, 453 }, { 321, 481 }, { 267, 481 } }, false);
        line (g, { { 328, 403 }, { 190, 403 } }, false);
        line (g, { { 349, 353 }, { 321, 325 }, { 267, 325 } }, false);
        // round the ring, 1 to 8
        for (int i = 0; i < 7; ++i)
        {
            const float from = juce::degreesToRadians (45.0f * (float) i + 14.0f), to = juce::degreesToRadians (45.0f * (float) i + 31.0f);
            juce::Path arc;
            arc.addCentredArc (kRingX, kRingY, kRingR, kRingR, 0.0f, from, to, true);
            g.setColour (gold());
            g.strokePath (arc, juce::PathStrokeType (1.3f));
            const juce::Point<float> end (kRingX + kRingR * std::sin (to), kRingY - kRingR * std::cos (to));
            const juce::Point<float> along (std::cos (to), std::sin (to)), across (-along.y, along.x);
            juce::Path head;
            head.addTriangle (end + along * 3.0f, end - along * 3.0f + across * 3.0f, end - along * 3.0f - across * 3.0f);
            g.fillPath (head);
        }
        line (g, { { 72, 544 }, { 72, 558 }, { 8, 558 }, { 8, 636 }, { 16, 636 } }, true);
    }
    for (int i = 0; i < 3; ++i) line (g, { { (float) cvX (i) + 148, 636 }, { (float) cvX (i) + 174, 636 } }, true);
    line (g, { { (float) cvX (3) + 73, 686 }, { (float) cvX (3) + 73, 698 }, { (float) cvX (0) + 73, 698 }, { (float) cvX (0) + 73, 686 } }, true);

    // ---- clock
    label ("Step", 28, 94);
    label ("Restart", 28, 122);
    label ("Start pattern", 28, 152);
    for (int i = 0; i < 8; ++i) put (c, g, juce::String (i + 1), tinyFont(), 36.0f + 19.4f * (float) i, 188.0f, muted(), kMid);

    // ---- data, strobe
    label ("Source", 218, 94);
    label ("Source", 520, 94);
    label ("Source", 820, 94);
    label ("Keys", 820, 210);
    small ("DATA: the two inputs are mixed", 214, 244, muted());

    // ---- register and gates
    small ("clock", kClockX, 320, muted());
    if (! ring)
    {
        small ("feedback from 1 and 8", 722, 278, muted(), kLeft);
        for (int i = 0; i < 9; ++i)
        {
            g.setColour (gold());
            g.drawEllipse (columnX (i) - 15.0f, kStageY - 15.0f, 30.0f, 30.0f, 0.9f);
            small (i == 8 ? juce::String ("SERIAL") : juce::String (i + 1), columnX (i), 360, i == 8 ? goldText() : CyfStyle::text());
        }
        label ("Note", 50, 436, kMid);
        label ("Send", 50, 494, kMid);
        label ("Playing", 50, 532, kMid);
    }
    else
    {
        small ("feedback from", kRingXorX, 340, muted());
        small ("stages 1 and 8", kRingXorX, 352, muted());
        for (int i = 0; i < 9; ++i)
        {
            const auto at = i < 8 ? ringAt (i, kRingR) : juce::Point<float> (kRingX, kRingY);
            g.setColour (gold());
            g.drawEllipse (at.x - 13.0f, at.y - 13.0f, 26.0f, 26.0f, 0.9f);
            if (i == 8) continue;
            const auto in = ringAt (i, 33.0f);
            put (c, g, juce::String (i + 1), tinyFont(), in.x, in.y + 3.0f, CyfStyle::text(), kMid);
        }
        put (c, g, "serial", tinyFont(), kRingX, kRingY + 23.0f, goldText(), kMid);
        small ("SERIAL", (float) kStation[8][0], 338, goldText());
        small ("middle lamp", (float) kStation[8][0], 350, muted());
    }

    // ---- notes
    label ("Scale", 808, 422);
    label ("Gate", 808, 474);
    label ("Velocity", 808, 526);
    label ("Channel", 906, 526);

    // ---- melody
    label ("On", 826, 598);

    // ---- CV outputs
    static const juce::Font nameFont = font (11.5f);
    static const char* const from[4] = { "stages 1 and 5", "stages 2 and 6", "stages 3 and 7", "stages 4 and 8" };
    for (int i = 0; i < 4; ++i)
    {
        const float x = (float) cvX (i);
        put (c, g, "CV " + juce::String (i + 1), nameFont, x + 18.0f, 602.0f, CyfStyle::text());
        put (c, g, "CC " + juce::String (cyf::kCoarseCc[i]) + " + " + juce::String (cyf::kFineCc[i]), tinyFont(), x + 146.0f, 602.0f, muted(), kRight);
        small (from[i], x + 73.0f, 678.0f, muted());
    }
    small ("each passes 21% of its own two stages on to the next (4 goes round to 1)", 370, 713, muted());
    label ("CC channel", 748, 713, kRight);
}

// ================================================================================================ editor

CyfEditor::CyfEditor (CyfProcessor& p) : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, panelW, panelH);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void CyfEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = CyfProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) panelW * s), juce::roundToInt ((float) panelH * s));
}

void CyfEditor::paint (juce::Graphics& g) { g.fillAll (window()); }

void CyfEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) panelW));
}
