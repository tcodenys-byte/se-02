// SE-02 emulation - panel controls
// Developed by byte.
#pragma once
#include <JuceHeader.h>
#include "Theme.h"

// ---------------------------------------------------------------- look & feel
class PanelLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float a0, float a1, juce::Slider& s) override
    {
        const auto& props = s.getProperties();
        const bool endless = props.getWithDefault ("endless", false);
        const bool bipolar = props.getWithDefault ("bipolar", false);
        const bool detent = props.getWithDefault ("detent", false);
        const auto c = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).getCentre();
        const float R = (float) props.getWithDefault ("radius", 19.0);
        const float ang = endless ? (float) props.getWithDefault ("spin", 0.0) : a0 + pos * (a1 - a0);

        // dot ring
        if (! detent)
        {
            const int dots = 21;
            for (int i = 0; i < dots; ++i)
            {
                const float t = (float) i / (float) (dots - 1);
                const float a = endless ? t * juce::MathConstants<float>::twoPi : a0 + t * (a1 - a0);
                const bool big = (i % 5) == 0;
                const float rr = R + 8.0f;
                const float d = big ? 2.6f : 1.7f;
                g.setColour (theme::ink.withAlpha (big ? 0.95f : 0.75f));
                g.fillEllipse (c.x + rr * std::sin (a) - d * 0.5f, c.y - rr * std::cos (a) - d * 0.5f, d, d);
            }
        }
        // orange value arc
        if (! endless && ! detent)
        {
            juce::Path arc;
            const float ar = R + 3.5f;
            const float from = bipolar ? (a0 + a1) * 0.5f : a0;
            if (std::abs (ang - from) > 0.01f)
            {
                arc.addCentredArc (c.x, c.y, ar, ar, 0.0f, juce::jmin (from, ang), juce::jmax (from, ang), true);
                g.setColour (theme::orangeArc);
                g.strokePath (arc, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            // centre / start marker like the reference knobs
            const float ma = bipolar ? (a0 + a1) * 0.5f : a0;
            g.setColour (theme::orangeArc);
            g.fillEllipse (c.x + (R + 3.5f) * std::sin (ma) - 2.2f, c.y - (R + 3.5f) * std::cos (ma) - 2.2f, 4.4f, 4.4f);
        }
        // shadow
        g.setColour (juce::Colours::black.withAlpha (0.28f));
        g.fillEllipse (c.x - R + 1.2f, c.y - R + 2.2f, R * 2.0f, R * 2.0f);
        // body
        juce::ColourGradient grad (theme::knobTop.brighter (0.25f), c.x - R * 0.5f, c.y - R * 0.7f,
                                   theme::knobBody.darker (0.35f), c.x + R * 0.5f, c.y + R * 0.8f, true);
        g.setGradientFill (grad);
        g.fillEllipse (c.x - R, c.y - R, R * 2.0f, R * 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawEllipse (c.x - R, c.y - R, R * 2.0f, R * 2.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawEllipse (c.x - R * 0.82f, c.y - R * 0.82f, R * 1.64f, R * 1.64f, 1.0f);
        // pointer
        juce::Path pnt;
        const float pw = detent ? 3.0f : 3.2f;
        pnt.addRoundedRectangle (-pw * 0.5f, -R * 0.92f, pw, R * 0.55f, 1.2f);
        g.setColour (theme::pointer);
        g.fillPath (pnt, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
    }

    juce::Font getPopupMenuFont() override { return theme::label (14.0f, false); }
};

// ---------------------------------------------------------------- knob
class PanelKnob : public juce::Slider
{
public:
    PanelKnob()
    {
        setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        setRotaryParameters (juce::degreesToRadians (210.0f), juce::degreesToRadians (510.0f), true);
        setMouseDragSensitivity (220);
        setVelocityBasedMode (false);
        setScrollWheelEnabled (true);
        setPopupDisplayEnabled (false, false, nullptr);
    }
    std::function<void()> onTouched;
    void mouseDown (const juce::MouseEvent& e) override { juce::Slider::mouseDown (e); if (onTouched) onTouched(); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        juce::Slider::mouseWheelMove (e, w);
        if (onTouched) onTouched();
    }
};

// ---------------------------------------------------------------- endless encoder (VALUE)
class ValueEncoder : public juce::Component
{
public:
    ValueEncoder() { knob.getProperties().set ("endless", true); knob.setInterceptsMouseClicks (false, false); addAndMakeVisible (knob); }
    std::function<void (int)> onStep;
    std::function<void()> onPush;   // click without turning = push (WRITE)
    void resized() override { knob.setBounds (getLocalBounds()); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        lastY = e.position.y; acc = 0.0f; moved = false;
        if (e.mods.isPopupMenu() && onPush) { pushFlash(); onPush(); }   // right-click = push
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! moved && e.getDistanceFromDragStart() < 3 && ! e.mods.isPopupMenu() && onPush) { pushFlash(); onPush(); }
    }
    void pushFlash()
    {
        knob.getProperties().set ("radius", 15.5);
        knob.repaint();
        juce::Timer::callAfterDelay (120, [safe = juce::Component::SafePointer<ValueEncoder> (this)] {
            if (safe != nullptr) { safe->knob.getProperties().set ("radius", 17.0); safe->knob.repaint(); }
        });
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) return;
        if (e.getDistanceFromDragStart() >= 3) moved = true;
        acc += (lastY - e.position.y);
        lastY = e.position.y;
        const float stepPx = e.mods.isShiftDown() ? 14.0f : 6.0f;
        while (acc >= stepPx) { acc -= stepPx; spin (1); }
        while (acc <= -stepPx) { acc += stepPx; spin (-1); }
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        wheelAcc += w.deltaY * (w.isReversed ? -1.0f : 1.0f) * 8.0f;
        while (wheelAcc >= 1.0f) { wheelAcc -= 1.0f; spin (1); }
        while (wheelAcc <= -1.0f) { wheelAcc += 1.0f; spin (-1); }
    }
    PanelKnob knob;
private:
    void spin (int d)
    {
        angle += d * 0.26f;
        knob.getProperties().set ("spin", angle);
        knob.repaint();
        if (onStep) onStep (d);
    }
    float lastY = 0, acc = 0, angle = 0, wheelAcc = 0;
    bool moved = false;
};

// ---------------------------------------------------------------- vertical slide switch
class SlideSwitch : public juce::Component
{
public:
    SlideSwitch (juce::RangedAudioParameter& p, int numPositions) : n (numPositions)
    {
        attach = std::make_unique<juce::ParameterAttachment> (p, [this] (float v) { index = (int) std::lround (v); repaint(); }, nullptr);
        attach->sendInitialUpdate();
    }
    explicit SlideSwitch (int numPositions) : n (numPositions) {}
    std::function<void()> onTouched;
    std::function<void (int)> onChange;   // used when not attached to a parameter
    void setIndex (int i) { if (i != index) { index = i; repaint(); } }
    int getIndex() const { return index; }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.fillRoundedRectangle (r.translated (0.8f, 1.5f), 3.0f);
        g.setColour (theme::button);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
        auto slot = r.reduced (r.getWidth() * 0.34f, 4.0f);
        g.setColour (juce::Colours::black.withAlpha (0.65f));
        g.fillRoundedRectangle (slot, 2.0f);
        const float travel = r.getHeight() - 8.0f;
        const float th = juce::jmax (8.0f, travel / (float) n + 2.0f);
        const float t = n > 1 ? (float) index / (float) (n - 1) : 0.0f;
        const float ty = r.getY() + 4.0f + (1.0f - t) * (travel - th);
        auto thumb = juce::Rectangle<float> (r.getX() + 3.0f, ty, r.getWidth() - 6.0f, th);
        juce::ColourGradient grad (theme::buttonHi.brighter (0.3f), thumb.getX(), thumb.getY(), theme::button.darker (0.3f), thumb.getX(), thumb.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (thumb, 2.0f);
        g.setColour (theme::orangeLit);
        g.fillRoundedRectangle (thumb.withSizeKeepingCentre (thumb.getWidth() - 6.0f, 2.2f), 1.0f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const float rel = 1.0f - juce::jlimit (0.0f, 0.999f, e.position.y / (float) getHeight());
        int target = juce::jlimit (0, n - 1, (int) std::floor (rel * n));
        if (target == index) target = (index + 1) % n; // clicking the thumb cycles
        set (target);
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        set (juce::jlimit (0, n - 1, index + (w.deltaY > 0 ? 1 : -1)));
    }

private:
    void set (int v)
    {
        if (attach) attach->setValueAsCompleteGesture ((float) v);
        else { index = v; repaint(); if (onChange) onChange (v); }
        if (onTouched) onTouched();
    }
    int n, index = 0;
    std::unique_ptr<juce::ParameterAttachment> attach;
};

// ---------------------------------------------------------------- dark hardware-style button with LED bar
class LedButton : public juce::Component
{
public:
    juce::String text;
    bool lit = false, textInside = false, held = false;
    int blink = 0;  // 0 steady, 1 slow, 2 fast
    juce::Colour textColour { theme::panel };
    std::function<void (const juce::MouseEvent&)> onDown, onUp;
    // convenience for simple buttons (left click only)
    std::function<void (const juce::ModifierKeys&)> onClick;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.5f);
        g.setColour (juce::Colours::black.withAlpha (0.3f));
        g.fillRoundedRectangle (r.translated (0.0f, 2.0f), 4.0f);
        const bool down = pressed || held;
        juce::ColourGradient grad (down ? theme::button.darker (0.2f) : theme::buttonHi, r.getX(), r.getY(),
                                   theme::button.darker (0.25f), r.getX(), r.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        if (held)
        {
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.drawRoundedRectangle (r.expanded (0.5f), 4.5f, 2.0f);
        }
        auto led = r.removeFromBottom (r.getHeight() * 0.28f).reduced (r.getWidth() * 0.16f, 2.0f);
        const auto t = juce::Time::getMillisecondCounter();
        const bool phase = blink == 0 || (blink == 1 ? ((t / 400) & 1) : ((t / 130) & 1));
        const bool on = lit && phase;
        g.setColour (on ? theme::orangeLit : theme::ledOff);
        g.fillRoundedRectangle (led.withHeight (juce::jmin (3.0f, led.getHeight())).withCentre (led.getCentre()), 1.5f);
        if (on)
        {
            g.setColour (theme::orangeLit.withAlpha (0.25f));
            g.fillRoundedRectangle (led.expanded (2.0f, 1.0f), 3.0f);
        }
        if (textInside && text.isNotEmpty())
        {
            g.setColour (textColour);
            g.setFont (theme::label (juce::jmin (13.0f, r.getHeight() * 0.55f)));
            g.drawFittedText (text, r.toNearestInt(), juce::Justification::centred, 1);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        pressed = ! e.mods.isPopupMenu();
        repaint();
        if (onDown) onDown (e);
        else if (onClick && ! e.mods.isPopupMenu()) onClick (e.mods);
    }
    void mouseUp (const juce::MouseEvent& e) override { pressed = false; repaint(); if (onUp) onUp (e); }
private:
    bool pressed = false;
};

// ---------------------------------------------------------------- pad style step button
class PadButton : public juce::Component
{
public:
    bool lit = false, cursor = false, playing = false, held = false, blink = false, dim = false;
    juce::Colour base { theme::padBlue };
    std::function<void (const juce::MouseEvent&)> onDown;
    std::function<void (const juce::MouseEvent&)> onUp;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.22f));
        g.fillRoundedRectangle (r.translated (0.0f, 2.0f), 5.0f);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawRoundedRectangle (r.expanded (1.5f), 6.0f, 1.0f);
        const bool on = lit && (! blink || ((juce::Time::getMillisecondCounter() / 300) & 1));
        juce::Colour c = on ? theme::orangeLit : (dim ? base.darker (0.35f) : base);
        if (playing) c = on ? theme::orangeLit.brighter (0.35f) : base.brighter (0.4f);
        juce::ColourGradient grad (c.brighter (0.15f), r.getX(), r.getY(), c.darker (0.15f), r.getX(), r.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
        if (cursor)
        {
            g.setColour (theme::ink);
            g.drawRoundedRectangle (r.reduced (2.0f), 4.0f, 2.0f);
        }
        if (held)
        {
            g.setColour (theme::ink);
            g.drawRoundedRectangle (r.expanded (1.0f), 6.0f, 3.0f);
            g.setColour (juce::Colours::white);
            g.drawRoundedRectangle (r.reduced (1.5f), 4.0f, 1.5f);
        }
        if (on)
        {
            g.setColour (theme::orangeLit.withAlpha (0.18f));
            g.fillRoundedRectangle (r.expanded (3.0f), 7.0f);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override { if (onDown) onDown (e); }
    void mouseUp (const juce::MouseEvent& e) override { if (onUp) onUp (e); }
};

// ---------------------------------------------------------------- 3-digit 7-segment display
class SevenSeg : public juce::Component
{
public:
    std::function<void()> onClick;   // clicking the display = EXIT
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
    void setText (const juce::String& t, bool dotIndicator = false)
    {
        if (t == text && dotIndicator == dot) return;
        text = t; dot = dotIndicator; repaint();
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (theme::display);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
        auto inner = r.reduced (10.0f, 9.0f);
        const float cw = inner.getWidth() / 3.0f;
        for (int i = 0; i < 3; ++i)
        {
            const juce::juce_wchar ch = i < text.length() ? text[i] : ' ';
            auto cell = juce::Rectangle<float> (inner.getX() + cw * i, inner.getY(), cw, inner.getHeight()).reduced (cw * 0.12f, 0.0f);
            drawDigit (g, cell, segmentsFor (ch), i == 2 && dot);
        }
    }
private:
    static int segmentsFor (juce::juce_wchar c)
    {
        // bits: a b c d e f g
        switch (juce::CharacterFunctions::toUpperCase (c))
        {
            case '0': case 'O': return 0b1111110; case '1': return 0b0110000; case '2': return 0b1101101;
            case '3': return 0b1111001; case '4': return 0b0110011; case '5': case 'S': return 0b1011011;
            case '6': return 0b1011111; case '7': return 0b1110000; case '8': return 0b1111111;
            case '9': return 0b1111011; case 'A': return 0b1110111; case 'B': return 0b0011111;
            case 'C': return 0b1001110; case 'D': return 0b0111101; case 'E': return 0b1001111;
            case 'F': return 0b1000111; case 'G': return 0b1011110; case 'H': return 0b0110111;
            case 'I': return 0b0000110; case 'J': return 0b0111000; case 'L': return 0b0001110;
            case 'N': return 0b0010101; case 'P': return 0b1100111; case 'Q': return 0b1110011;
            case 'R': return 0b0000101; case 'T': return 0b0001111; case 'U': return 0b0111110;
            case 'V': return 0b0011100; case 'Y': return 0b0111011; case '-': return 0b0000001;
            case '_': return 0b0001000; case '=': return 0b0001001; case '\'': return 0b0100000;
            default: return 0;
        }
    }
    void drawDigit (juce::Graphics& g, juce::Rectangle<float> r, int seg, bool dp)
    {
        const float t = juce::jmax (2.5f, r.getWidth() * 0.16f);
        const float w = r.getWidth() - t, h = r.getHeight() - t;
        const float x = r.getX() + t * 0.5f, y = r.getY() + t * 0.5f;
        const float skew = 0.08f;
        auto segPath = [&] (float x0, float y0, float x1, float y1) {
            juce::Path p; p.startNewSubPath (x0, y0); p.lineTo (x1, y1);
            return p;
        };
        juce::Path segs[7] = {
            segPath (x + t * 0.6f, y, x + w - t * 0.6f, y),                       // a
            segPath (x + w, y + t * 0.6f, x + w, y + h * 0.5f - t * 0.5f),        // b
            segPath (x + w, y + h * 0.5f + t * 0.5f, x + w, y + h - t * 0.6f),    // c
            segPath (x + t * 0.6f, y + h, x + w - t * 0.6f, y + h),               // d
            segPath (x, y + h * 0.5f + t * 0.5f, x, y + h - t * 0.6f),            // e
            segPath (x, y + t * 0.6f, x, y + h * 0.5f - t * 0.5f),                // f
            segPath (x + t * 0.6f, y + h * 0.5f, x + w - t * 0.6f, y + h * 0.5f)  // g
        };
        const auto shear = juce::AffineTransform::shear (-skew, 0.0f).translated (skew * (y + h), 0.0f);
        for (int i = 0; i < 7; ++i)
        {
            const bool on = (seg >> (6 - i)) & 1;
            g.setColour (on ? theme::displayText : theme::displayText.withAlpha (0.07f));
            g.strokePath (segs[i], juce::PathStrokeType (t, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded), shear);
            if (on)
            {
                g.setColour (theme::displayText.withAlpha (0.18f));
                g.strokePath (segs[i], juce::PathStrokeType (t * 2.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded), shear);
            }
        }
        g.setColour (dp ? theme::displayText : theme::displayText.withAlpha (0.07f));
        g.fillEllipse (x + w + t * 0.6f, y + h - t * 0.4f, t, t);
    }
    juce::String text { "---" };
    bool dot = false;
};
