// The look of Lemus's own screens (the machine picker, the bar above a machine, the About box):
// Tokyo Night colours, as Onyx Todo uses them, and JetBrains Mono in Regular and Bold. The
// machines' panels keep the look of the hardware.
#pragma once

#include <juce_graphics/juce_graphics.h>

namespace lemus::style {

namespace colours {
inline juce::Colour ground{0xff1a1b26};    // the page
inline juce::Colour panel{0xff16161e};     // side panes, footers, pop-ups
inline juce::Colour well{0xff292e42};      // cards, fields, buttons
inline juce::Colour selection{0xff33467c}; // the selected row
inline juce::Colour ink{0xffc0caf5};       // titles and text
inline juce::Colour inkSoft{0xffa9b1d6};   // secondary text
inline juce::Colour muted{0xff737aa2};     // labels and details the text already carries
inline juce::Colour rule{0x73565f89};      // 1px lines
inline juce::Colour accent{0xff7aa2f7};    // the one colour: the Load button, links
inline juce::Colour title{0xffa9c1ff};     // the product's name
inline juce::Colour onAccent{0xff16161e};  // text on an accent fill
inline juce::Colour warn{0xffe0af68};      // running without an optional ROM
inline juce::Colour ok{0xff9ece6a};        // ready, found

// The pixel skin: the TB-303 plugin's own screens (the bar, and every pop-up from its MENU) are black
// with white and orange, square-cornered, like the plugin itself. Called once before any pop-up is made.
inline void applyPixelSkin()
{
	ground = juce::Colour(0xff000000);
	panel = juce::Colour(0xff000000);
	well = juce::Colour(0xff1c1c1c);
	selection = juce::Colour(0xff2a2a2a);
	ink = juce::Colour(0xffffffff);
	inkSoft = juce::Colour(0xffe0e0e0);
	muted = juce::Colour(0xff8c8c8c);
	rule = juce::Colour(0xff4a4a4a);
	accent = juce::Colour(0xffff8c1a);
	title = juce::Colour(0xffffffff);
	onAccent = juce::Colour(0xff000000);
	warn = juce::Colour(0xffff8c1a);
	ok = juce::Colour(0xffffffff);
}
} // namespace colours

// JetBrains Mono at a CSS-style size (point height).
juce::Font mono(float size, bool bold = false);

// A label in small bold capitals, tracked out, so it never reads as a heading.
void drawLabel(juce::Graphics &g, const juce::String &text, juce::Rectangle<float> area, juce::Colour colour = colours::muted);

} // namespace lemus::style
