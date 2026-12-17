#pragma once

// The DNA REAL skin: DNA BLACK drawn as if photographed. Everything here is vector (it stays sharp at any window
// size) and drawn in whatever units the caller's Graphics is set to (mm on the panel): slide-switch caps, LEDs,
// matte plastic keys with a soft shadow, and the round push buttons. Light always comes from the top left. The
// knobs are photographic and live in RealKnobs.h.
#include <juce_graphics/juce_graphics.h>
#include <cmath>

namespace realart {

using juce::Colour;
using juce::ColourGradient;

inline Colour grey(float v, float a = 1.0f) { return Colour::fromFloatRGBA(v, v, v * 1.02f, a); }

// A red panel LED: a deep red glassy lens (dark when off; a hot core and a soft halo when lit) with a thin curved
// reflection, and no ring or bezel around it.
inline void led(juce::Graphics &g, float cx, float cy, float r, float level)
{
	level = juce::jlimit(0.0f, 1.0f, level);
	const bool on = level > 0.02f;
	if (on) { // light spilling onto the panel: a wide, soft bloom that fades smoothly (strongest near the lens)
		const float gr = r * 4.2f;
		ColourGradient bloom(Colour::fromFloatRGBA(1.0f, 0.16f, 0.08f, 0.30f * level), cx, cy, Colour(0x00ff1a08), cx + gr, cy, true);
		bloom.addColour(0.30, Colour::fromFloatRGBA(1.0f, 0.14f, 0.07f, 0.15f * level));
		bloom.addColour(0.60, Colour::fromFloatRGBA(1.0f, 0.12f, 0.06f, 0.05f * level));
		g.setGradientFill(bloom);
		g.fillEllipse(cx - gr, cy - gr, 2 * gr, 2 * gr);
	}
	const Colour edge = on ? Colour(0xffb0100c) : Colour(0xff4a0f1c), mid = on ? Colour(0xffe02a1e) : Colour(0xff8a1c2c);
	ColourGradient lens(mid, cx, cy, edge, cx + r, cy + r * 0.2f, true);
	g.setGradientFill(lens);
	g.fillEllipse(cx - r, cy - r, 2 * r, 2 * r);
	if (on) { // the lit die: a hot, almost white centre fading to saturated red at the rim
		ColourGradient core(Colour::fromFloatRGBA(1.0f, 0.62f, 0.5f, 0.7f * level), cx, cy, Colour(0x00ff5a40), cx + r * 0.78f, cy, true);
		core.addColour(0.45, Colour::fromFloatRGBA(1.0f, 0.4f, 0.3f, 0.45f * level));
		g.setGradientFill(core);
		g.fillEllipse(cx - r * 0.8f, cy - r * 0.8f, 1.6f * r, 1.6f * r);
	}
	juce::Path refl;
	refl.addCentredArc(cx, cy, r * 0.72f, r * 0.72f, 0.0f, -2.5f, -1.15f, true);
	g.setColour(Colour::fromFloatRGBA(1, 1, 1, on ? 0.22f : 0.22f));
	g.strokePath(refl, juce::PathStrokeType(r * 0.16f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// The original DNA REAL LED, used for the LEDs that sit on the plate: a red LED in a small dark collar: a crimson lens, and a red glow when lit.
inline void ledClassic(juce::Graphics &g, float cx, float cy, float r, float level)
{
	const bool on = level > 0.02f;
	if (on) {
		const float gr = r * 3.4f;
		g.setGradientFill(ColourGradient(Colour::fromFloatRGBA(1.0f, 0.18f, 0.12f, 0.55f * juce::jlimit(0.0f, 1.0f, level)), cx, cy, Colour(0x00ff2a18), cx + gr, cy, true));
		g.fillEllipse(cx - gr, cy - gr, 2 * gr, 2 * gr);
	}
	g.setGradientFill(ColourGradient(on ? Colour(0xffff8272) : Colour(0xff93364f), cx - r * 0.3f, cy - r * 0.35f,
	                                 on ? Colour(0xffc41818) : Colour(0xff3c0d1d), cx + r * 0.9f, cy + r * 0.9f, true));
	g.fillEllipse(cx - r, cy - r, 2 * r, 2 * r);
	g.setColour(Colour::fromFloatRGBA(1, 1, 1, on ? 0.75f : 0.4f)); // the specular dot
	g.fillEllipse(cx - r * 0.58f, cy - r * 0.62f, r * 0.5f, r * 0.38f);
}

// The ribbed black slide-switch cap, centred on (cx, cy): flat grey, vertical ribs, one thin grey line along the top.
inline void slideCap(juce::Graphics &g, float cx, float cy, float h)
{
	const float w = h * 1.38f;
	const juce::Rectangle<float> r(cx - w * 0.5f, cy - h * 0.5f, w, h);
	g.setColour(Colour(0x55000000));
	g.fillRoundedRectangle(r.translated(h * 0.04f, h * 0.08f), h * 0.12f);
	g.setColour(Colour(0xff8a8b90)); // grey, so the position shows against the black face
	g.fillRoundedRectangle(r, h * 0.12f);
	const int ribs = 6;
	for (int i = 0; i < ribs; ++i) {
		const float x = r.getX() + w * (0.10f + 0.80f * float(i) / float(ribs - 1));
		g.setColour(Colour(0x70000000));
		g.drawLine(x, r.getY() + h * 0.12f, x, r.getBottom() - h * 0.10f, h * 0.075f);
	}
	g.setColour(Colour::fromFloatRGBA(1, 1, 1, 0.45f)); // the single thin top highlight
	g.drawLine(r.getX() + h * 0.1f, r.getY() + h * 0.04f, r.getRight() - h * 0.1f, r.getY() + h * 0.04f, h * 0.035f);
}

// A sequencer key: a flat matte black cap with a small crisp shadow and a single thin grey line along its top edge. It sinks when pressed.
inline void keyCap(juce::Graphics &g, juce::Rectangle<float> cap, bool sharp, bool down, float radius)
{
	g.setColour(Colour::fromFloatRGBA(0, 0, 0, down ? 0.20f : 0.30f));
	g.fillRoundedRectangle(cap.translated(down ? 0.06f : 0.14f, down ? 0.1f : 0.26f), radius);
	g.setColour(sharp ? Colour(0xff0e0e10) : Colour(0xff141416));
	g.fillRoundedRectangle(cap, radius);
	g.setColour(Colour::fromFloatRGBA(1, 1, 1, down ? 0.14f : 0.30f));
	g.drawLine(cap.getX() + radius, cap.getY() + 0.08f, cap.getRight() - radius, cap.getY() + 0.08f, 0.16f);
}

// A round push button (RANDOM, WILD, SAFE): a glossy dome in `colour`, with a shadow and a specular highlight.
inline void dome(juce::Graphics &g, float cx, float cy, float r, Colour colour, bool pressed)
{
	g.setColour(Colour(0x66000000));
	g.fillEllipse(cx - r * 1.12f + r * 0.1f, cy - r * 1.12f + r * (pressed ? 0.1f : 0.22f), 2 * r * 1.12f, 2 * r * 1.12f);
	g.setGradientFill(ColourGradient(Colour(0xff222226), cx - r * 1.1f, cy - r * 1.1f, Colour(0xff060607), cx + r * 1.1f, cy + r * 1.1f, false));
	g.fillEllipse(cx - r * 1.12f, cy - r * 1.12f, 2 * r * 1.12f, 2 * r * 1.12f); // the collar
	g.setGradientFill(ColourGradient(colour.brighter(pressed ? 0.0f : 0.35f), cx - r * 0.4f, cy - r * 0.5f, colour.darker(0.55f), cx + r * 0.8f, cy + r * 0.9f, true));
	g.fillEllipse(cx - r, cy - r, 2 * r, 2 * r);
	g.setColour(Colour::fromFloatRGBA(1, 1, 1, pressed ? 0.35f : 0.85f)); // the specular highlight
	g.fillEllipse(cx - r * 0.62f, cy - r * 0.68f, r * 0.62f, r * 0.42f);
}

} // namespace realart
