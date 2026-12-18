#pragma once
// 808: the look of an early-eighties rhythm machine, drawn flat in vector (no shine). Flat orange caps on matte
// two-tone black bodies with a dot for the position; a big grey-ringed dial (white dot scale, matte centre, orange bar)
// for the big knobs; matte black selectors with an orange bar; step keys in four colour runs. Colours sampled from photographs of the unit.
#include <juce_graphics/juce_graphics.h>
#include <cmath>

namespace tr808 {
inline juce::Colour orange() { return juce::Colour(0xffef5a24); }
inline juce::Colour red() { return juce::Colour(0xffe2492f); }
inline juce::Colour keyColour(int run) // 0 red, 1 orange, 2 yellow, 3 white
{
	static const uint32_t c[4] = {0xffe5502f, 0xfff2903f, 0xfff4d064, 0xfff3f1ea};
	return juce::Colour(c[run & 3]);
}
// The knob body, flat: a black skirt and a slightly lighter top face inside a thin dark ring, as the reference knobs
// read once their shine is taken away.
inline void skirt(juce::Graphics &g, float cx, float cy, float r)
{
	g.setColour(juce::Colour(0xff141414));
	g.fillEllipse(cx - r, cy - r, 2 * r, 2 * r);
	const float rt = r * 0.8f;
	g.setColour(juce::Colour(0xff272727));
	g.fillEllipse(cx - rt, cy - rt, 2 * rt, 2 * rt);
	g.setColour(juce::Colour(0xff080808));
	g.drawEllipse(cx - rt, cy - rt, 2 * rt, 2 * rt, juce::jmax(0.15f, r * 0.045f));
	g.drawEllipse(cx - r, cy - r, 2 * r, 2 * r, juce::jmax(0.15f, r * 0.04f));
}
// The orange pointer bar of the reference knobs: a short rounded bar set in from the rim, pointing out.
inline void bar(juce::Graphics &g, float cx, float cy, float r0, float r1, float w, float angle)
{
	g.setColour(juce::Colour(0xfff07a1e));
	juce::Path p;
	p.addRoundedRectangle(-w * 0.5f, -r1, w, r1 - r0, w * 0.3f);
	g.fillPath(p, juce::AffineTransform::rotation(angle).translated(cx, cy));
}
// The level knob: a flat orange cap on the matte body, a dot set in from the cap's edge for its position.
inline void knob(juce::Graphics &g, float cx, float cy, float r, float angle, juce::Colour dot = juce::Colour(0xff111111))
{
	skirt(g, cx, cy, r);
	const float rc = r * 0.62f;
	g.setColour(orange());
	g.fillEllipse(cx - rc, cy - rc, 2 * rc, 2 * rc);
	g.setColour(juce::Colour(0xffc7441a));
	g.drawEllipse(cx - rc, cy - rc, 2 * rc, 2 * rc, juce::jmax(0.1f, rc * 0.05f));
	const float dr = juce::jmax(0.35f, rc * 0.2f), dd = rc * 0.6f;
	g.setColour(dot);
	g.fillEllipse(cx + dd * std::sin(angle) - dr, cy - dd * std::cos(angle) - dr, 2 * dr, 2 * dr);
}
// The big dial (the reference VOLUME): a flat grey ring, a dark band with a ring of white dots, the matte black knob
// and an orange pointer bar near its edge.
inline void bigDial(juce::Graphics &g, float cx, float cy, float r, float angle)
{
	g.setColour(juce::Colour(0xffa4a5a2));
	g.fillEllipse(cx - r, cy - r, 2 * r, 2 * r);
	const float rDark = r * 0.84f;
	g.setColour(juce::Colour(0xff222222));
	g.fillEllipse(cx - rDark, cy - rDark, 2 * rDark, 2 * rDark);
	g.setColour(juce::Colour(0xffe9e9e4));
	const int dots = 44;
	for (int i = 0; i < dots; ++i) {
		const float a = juce::MathConstants<float>::twoPi * float(i) / float(dots), rd = r * 0.76f, s = juce::jmax(0.18f, r * 0.026f);
		g.fillEllipse(cx + rd * std::sin(a) - s, cy - rd * std::cos(a) - s, 2 * s, 2 * s);
	}
	skirt(g, cx, cy, r * 0.66f);
	bar(g, cx, cy, r * 0.28f, r * 0.5f, juce::jmax(0.5f, r * 0.1f), angle);
}
// A selector (the reference SHUFFLE): the matte black knob with a short orange bar at its edge.
inline void selector(juce::Graphics &g, float cx, float cy, float r, float angle)
{
	skirt(g, cx, cy, r);
	bar(g, cx, cy, r * 0.4f, r * 0.74f, juce::jmax(0.45f, r * 0.15f), angle);
}
// A step key: a flat cap in its colour, a lighter top lip and a darker foot, a fine dark edge.
inline void key(juce::Graphics &g, juce::Rectangle<float> cap, juce::Colour c, bool down)
{
	if (down) c = c.darker(0.18f);
	g.setColour(c);
	g.fillRoundedRectangle(cap, 0.35f);
	g.setColour(c.brighter(0.25f).withAlpha(0.9f));
	g.fillRect(cap.getX() + 0.2f, cap.getY() + 0.2f, cap.getWidth() - 0.4f, cap.getHeight() * 0.12f);
	g.setColour(c.darker(0.28f));
	g.fillRect(cap.getX() + 0.2f, cap.getBottom() - cap.getHeight() * 0.1f - 0.2f, cap.getWidth() - 0.4f, cap.getHeight() * 0.1f);
	g.setColour(juce::Colour(0xff2a2a2a).withAlpha(0.8f));
	g.drawRoundedRectangle(cap.reduced(0.1f), 0.35f, 0.22f);
}
} // namespace tr808
