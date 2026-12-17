// SE-02 emulation - colour story (sampled from the reference image) & fonts
// Developed by byte.
#pragma once
#include <JuceHeader.h>

namespace theme
{
inline const juce::Colour panel        { 0xffdedacf };
inline const juce::Colour panelShade   { 0xffd0cbbd };
inline const juce::Colour section      { 0xffe2ded3 };
inline const juce::Colour sectionLine  { 0xff8e8a80 };
inline const juce::Colour ink          { 0xff2e2f33 };
inline const juce::Colour inkSoft      { 0xff5a5850 };
inline const juce::Colour orange       { 0xffc8501e };
inline const juce::Colour orangeLit    { 0xffff8a3c };
inline const juce::Colour orangeArc    { 0xffd9581e };
inline const juce::Colour ledOff       { 0xff6b4c3c };
inline const juce::Colour knobBody     { 0xff25262a };
inline const juce::Colour knobTop      { 0xff2e2f34 };
inline const juce::Colour pointer      { 0xfff2efe8 };
inline const juce::Colour button       { 0xff3e4045 };
inline const juce::Colour buttonHi     { 0xff4a4c52 };
inline const juce::Colour display      { 0xff141517 };
inline const juce::Colour displayText  { 0xffff8a3c };
inline const juce::Colour padBlue      { 0xff71919f };
inline const juce::Colour padRose      { 0xff9d7071 };
inline const juce::Colour padOlive     { 0xff9d9671 };
inline const juce::Colour barDark      { 0xff292a2d };

inline juce::String sansName()
{
   #if JUCE_WINDOWS
    return "Arial";
   #elif JUCE_MAC
    return "Helvetica Neue";
   #else
    return juce::Font::getDefaultSansSerifFontName();
   #endif
}
inline juce::String monoName()
{
   #if JUCE_WINDOWS
    return "Consolas";
   #elif JUCE_MAC
    return "Menlo";
   #else
    return juce::Font::getDefaultMonospacedFontName();
   #endif
}
inline juce::Font label (float h, bool bold = true)
{
    return juce::Font (juce::FontOptions (sansName(), h, bold ? juce::Font::bold : juce::Font::plain));
}
inline juce::Font mono (float h, bool bold = true)
{
    return juce::Font (juce::FontOptions (monoName(), h, bold ? juce::Font::bold : juce::Font::plain));
}
} // namespace theme
