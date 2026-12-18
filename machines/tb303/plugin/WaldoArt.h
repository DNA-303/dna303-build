#pragma once

// The WHERE'S WALDO? skin: a page of tiny acid-house smileys (yellow, two oval eyes, a wide grin) in
// a crowd, with the one in the red-and-white stripes and glasses hiding somewhere among them, and a
// comic-book yellow plate (Ben-Day dots, thick black outlines) under the keys.
// Everything is drawn in whatever units the caller's Graphics is set to (mm on the panel).
#include <juce_graphics/juce_graphics.h>
#include <cmath>

namespace waldo {

inline juce::Colour paper() { return juce::Colour(0xff17234f); } // the night sky behind the crowd
inline juce::Colour indigo() { return juce::Colour(0xff1b2550); }   // the plate: a dark night blue
inline juce::Colour electric() { return juce::Colour(0xff3f86ff); } // its frame, keys and buttons
inline juce::Colour ink() { return juce::Colour(0xff1b1a2e); }
inline juce::Colour yellow() { return juce::Colour(0xffffd400); }
inline juce::Colour red() { return juce::Colour(0xffd8232a); }

// An acid-house smiley face: yellow disc, two tall oval eyes, a wide smile. r = radius.
inline void smiley(juce::Graphics &g, float cx, float cy, float r, float lineScale = 1.0f)
{
	g.setColour(yellow());
	g.fillEllipse(cx - r, cy - r, 2 * r, 2 * r);
	g.setColour(ink());
	g.drawEllipse(cx - r, cy - r, 2 * r, 2 * r, 0.14f * lineScale);
	g.fillEllipse(cx - 0.42f * r - 0.12f * r, cy - 0.5f * r, 0.24f * r, 0.5f * r);
	g.fillEllipse(cx + 0.42f * r - 0.12f * r, cy - 0.5f * r, 0.24f * r, 0.5f * r);
	juce::Path smile;
	smile.addCentredArc(cx, cy + 0.02f * r, 0.62f * r, 0.5f * r, 0.0f, juce::MathConstants<float>::pi * 0.72f,
	                    juce::MathConstants<float>::pi * 1.28f, true);
	// addCentredArc measures from "up"; the lower arc is the grin
	juce::Path grin;
	grin.addCentredArc(cx, cy + 0.05f * r, 0.62f * r, 0.5f * r, 0.0f, juce::MathConstants<float>::pi * 0.68f,
	                   juce::MathConstants<float>::pi * 1.32f, true);
	g.strokePath(grin, juce::PathStrokeType(0.16f * r * lineScale));
}

struct Palette { juce::uint32 c; };
inline juce::Colour shirt(int i)
{
	static const juce::uint32 c[] = {0xff2f6fd6, 0xff2aa55a, 0xffe8862a, 0xff8a4fc0, 0xffd8506f, 0xff1f9fb3, 0xff6a4a2c, 0xff3b3b58,
	                                 0xffe0c030, 0xff7aa83a, 0xffc0392b, 0xff4a90c0};
	return juce::Colour(c[i % 12]);
}

// One person: legs, a shirt (some striped), arms, a smiley head, sometimes a party hat or a beanie.
inline void person(juce::Graphics &g, float cx, float footY, float s, int style, bool striped, juce::Colour shirtColour)
{
	const float r = 0.95f * s;                // head radius
	const float bodyH = 2.6f * s, bodyW = 2.0f * s;
	const float top = footY - bodyH - 1.2f * s; // top of the shirt
	// legs
	g.setColour(ink());
	g.fillRect(cx - 0.75f * s, footY - 1.2f * s, 0.55f * s, 1.2f * s);
	g.fillRect(cx + 0.2f * s, footY - 1.2f * s, 0.55f * s, 1.2f * s);
	// arms
	g.setColour(shirtColour.darker(0.15f));
	g.drawLine(cx - bodyW * 0.5f, top + 0.4f * s, cx - bodyW * 0.95f, top + (style % 2 ? -0.6f : 1.6f) * s, 0.5f * s);
	g.drawLine(cx + bodyW * 0.5f, top + 0.4f * s, cx + bodyW * 0.95f, top + (style % 3 ? 1.6f : -0.6f) * s, 0.5f * s);
	// shirt
	const juce::Rectangle<float> sh(cx - bodyW * 0.5f, top, bodyW, bodyH);
	g.setColour(shirtColour);
	g.fillRoundedRectangle(sh, 0.5f * s);
	if (striped) {
		juce::Graphics::ScopedSaveState ss(g);
		juce::Path clip; clip.addRoundedRectangle(sh, 0.5f * s); g.reduceClipRegion(clip);
		g.setColour(juce::Colours::white);
		for (float y = sh.getY() + 0.35f * s; y < sh.getBottom(); y += 0.9f * s)
			g.fillRect(sh.getX(), y, sh.getWidth(), 0.42f * s);
	}
	g.setColour(ink().withAlpha(0.55f));
	g.drawRoundedRectangle(sh, 0.5f * s, 0.1f * s);
	// head
	const float hy = top - r * 0.75f;
	smiley(g, cx, hy, r, 0.9f);
	// hats
	if (style % 5 == 0) { // party hat
		juce::Path h; h.addTriangle(cx - 0.6f * r, hy - 0.8f * r, cx + 0.6f * r, hy - 0.8f * r, cx, hy - 2.4f * r);
		g.setColour(shirt(style + 3)); g.fillPath(h);
		g.setColour(juce::Colours::white); g.fillEllipse(cx - 0.18f * r, hy - 2.55f * r, 0.36f * r, 0.36f * r);
	} else if (style % 7 == 0) { // beanie
		g.setColour(shirt(style + 5));
		juce::Path b; b.addCentredArc(cx, hy - 0.45f * r, r * 0.98f, r * 0.8f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
		b.addCentredArc(cx, hy - 0.45f * r, r * 0.98f, r * 0.8f, 0.0f, juce::MathConstants<float>::halfPi, juce::MathConstants<float>::pi * 1.5f, false);
		g.fillEllipse(cx - 0.98f * r, hy - 1.7f * r, 1.96f * r, 1.3f * r);
	}
}

// Waldo himself: red-and-white stripes, bobble hat and round glasses on an acid-house smiley.
inline void waldoPerson(juce::Graphics &g, float cx, float footY, float s)
{
	person(g, cx, footY, s, 1, true, red());
	const float r = 0.95f * s, top = footY - 2.6f * s - 1.2f * s, hy = top - r * 0.75f;
	// bobble hat in the same stripes
	g.setColour(red());
	g.fillEllipse(cx - 0.98f * r, hy - 1.55f * r, 1.96f * r, 1.25f * r);
	g.setColour(juce::Colours::white);
	g.fillRect(cx - 0.55f * r, hy - 1.5f * r, 0.35f * r, 1.0f * r);
	g.fillRect(cx + 0.2f * r, hy - 1.5f * r, 0.35f * r, 1.0f * r);
	g.fillEllipse(cx - 0.32f * r, hy - 2.05f * r, 0.64f * r, 0.64f * r);
	// round glasses
	g.setColour(ink());
	g.drawEllipse(cx - 0.9f * r, hy - 0.5f * r, 0.75f * r, 0.75f * r, 0.1f * s);
	g.drawEllipse(cx + 0.15f * r, hy - 0.5f * r, 0.75f * r, 0.75f * r, 0.1f * s);
	g.drawLine(cx - 0.15f * r, hy - 0.1f * r, cx + 0.15f * r, hy - 0.1f * r, 0.1f * s);
}

// ---- things that belong at a rave, drawn the way the storybook draws props: flat colour, a thin dark line.
inline void glowStick(juce::Graphics &g, float cx, float cy, float len, float angle, juce::Colour c)
{
	juce::Graphics::ScopedSaveState ss(g);
	g.addTransform(juce::AffineTransform::rotation(angle, cx, cy));
	g.setColour(c.withAlpha(0.22f));
	g.fillRoundedRectangle(cx - 0.55f, cy - len * 0.5f - 0.35f, 1.1f, len + 0.7f, 0.55f);
	g.setColour(c);
	g.fillRoundedRectangle(cx - 0.26f, cy - len * 0.5f, 0.52f, len, 0.26f);
	g.setColour(juce::Colours::white.withAlpha(0.85f));
	g.fillRoundedRectangle(cx - 0.09f, cy - len * 0.45f, 0.18f, len * 0.9f, 0.09f);
}

inline void skateboard(juce::Graphics &g, float cx, float cy, float s, juce::Colour deck)
{
	g.setColour(ink());
	g.fillEllipse(cx - 2.0f * s, cy + 0.25f * s, 0.9f * s, 0.9f * s);
	g.fillEllipse(cx + 1.1f * s, cy + 0.25f * s, 0.9f * s, 0.9f * s);
	g.setColour(deck);
	g.fillRoundedRectangle(cx - 2.8f * s, cy - 0.35f * s, 5.6f * s, 0.7f * s, 0.35f * s);
	g.setColour(ink());
	g.drawRoundedRectangle(cx - 2.8f * s, cy - 0.35f * s, 5.6f * s, 0.7f * s, 0.35f * s, 0.1f);
	g.setColour(yellow());
	g.fillEllipse(cx - 0.45f * s, cy - 0.2f * s, 0.9f * s, 0.4f * s); // a smiley sticker on the deck
}

inline void speaker(juce::Graphics &g, float x, float y, float s)
{
	g.setColour(ink());
	g.fillRoundedRectangle(x, y, 3.0f * s, 4.2f * s, 0.3f * s);
	for (int i = 0; i < 2; ++i) {
		const float cy = y + (1.2f + 1.9f * float(i)) * s, r = (i ? 0.95f : 0.65f) * s;
		g.setColour(juce::Colour(0xff4a4a64)); g.fillEllipse(x + 1.5f * s - r, cy - r, 2 * r, 2 * r);
		g.setColour(juce::Colour(0xff17172a)); g.fillEllipse(x + 1.5f * s - r * 0.55f, cy - r * 0.55f, r * 1.1f, r * 1.1f);
	}
}

inline void record(juce::Graphics &g, float cx, float cy, float r, juce::Colour label)
{
	g.setColour(ink()); g.fillEllipse(cx - r, cy - r, 2 * r, 2 * r);
	g.setColour(juce::Colour(0xff3a3a52)); g.drawEllipse(cx - r * 0.78f, cy - r * 0.78f, r * 1.56f, r * 1.56f, 0.06f);
	g.drawEllipse(cx - r * 0.6f, cy - r * 0.6f, r * 1.2f, r * 1.2f, 0.06f);
	g.setColour(label); g.fillEllipse(cx - r * 0.38f, cy - r * 0.38f, r * 0.76f, r * 0.76f);
	g.setColour(ink()); g.fillEllipse(cx - r * 0.06f, cy - r * 0.06f, r * 0.12f, r * 0.12f);
}

inline void balloon(juce::Graphics &g, float cx, float cy, float r, juce::Colour c)
{
	g.setColour(ink().withAlpha(0.6f));
	juce::Path str; str.startNewSubPath(cx, cy + r); str.quadraticTo(cx + 0.8f * r, cy + 2.2f * r, cx - 0.2f * r, cy + 3.6f * r);
	g.strokePath(str, juce::PathStrokeType(0.07f));
	g.setColour(c); g.fillEllipse(cx - r * 0.85f, cy - r, r * 1.7f, r * 2.0f);
	g.setColour(ink()); g.drawEllipse(cx - r * 0.85f, cy - r, r * 1.7f, r * 2.0f, 0.1f);
	g.setColour(juce::Colours::white.withAlpha(0.7f)); g.fillEllipse(cx - r * 0.5f, cy - r * 0.7f, r * 0.35f, r * 0.55f);
}

inline void bolt(juce::Graphics &g, float cx, float cy, float s, juce::Colour c)
{
	juce::Path b;
	b.startNewSubPath(cx + 0.5f * s, cy - 1.6f * s); b.lineTo(cx - 0.7f * s, cy + 0.15f * s); b.lineTo(cx - 0.05f * s, cy + 0.15f * s);
	b.lineTo(cx - 0.5f * s, cy + 1.6f * s); b.lineTo(cx + 0.8f * s, cy - 0.25f * s); b.lineTo(cx + 0.15f * s, cy - 0.25f * s);
	b.closeSubPath();
	g.setColour(c); g.fillPath(b);
	g.setColour(ink()); g.strokePath(b, juce::PathStrokeType(0.08f));
}

// Things dropped on the ground at the dancers' feet.
inline void groundItem(juce::Graphics &g, float x, float y, int kind, float s, juce::Colour c)
{
	switch (kind % 9) {
	case 0: { // a crushed cup
		juce::Path p; p.addTriangle(x - 0.7f * s, y - 1.2f * s, x + 0.7f * s, y - 1.2f * s, x + 0.4f * s, y); p.addTriangle(x - 0.7f * s, y - 1.2f * s, x - 0.4f * s, y, x + 0.4f * s, y);
		g.setColour(juce::Colours::white); g.fillPath(p); g.setColour(red()); g.fillRect(x - 0.6f * s, y - 0.8f * s, 1.2f * s, 0.35f * s); break; }
	case 1: // a bottle
		g.setColour(juce::Colour(0xff2f8f4e)); g.fillRoundedRectangle(x - 0.35f * s, y - 1.5f * s, 0.7f * s, 1.5f * s, 0.2f * s);
		g.fillRect(x - 0.15f * s, y - 2.1f * s, 0.3f * s, 0.7f * s); break;
	case 2: // a lost sneaker
		g.setColour(juce::Colours::white); g.fillRoundedRectangle(x - 1.1f * s, y - 0.8f * s, 2.2f * s, 0.8f * s, 0.35f * s);
		g.setColour(c); g.fillRect(x - 1.0f * s, y - 0.28f * s, 2.0f * s, 0.28f * s); break;
	case 3: { // a traffic cone
		juce::Path p; p.addTriangle(x - 0.8f * s, y, x + 0.8f * s, y, x, y - 2.0f * s);
		g.setColour(juce::Colour(0xffff7a1a)); g.fillPath(p); g.setColour(juce::Colours::white); g.fillRect(x - 0.4f * s, y - 1.1f * s, 0.8f * s, 0.35f * s); break; }
	case 4: // a pizza box
		g.setColour(juce::Colour(0xffc9a06a)); g.fillRect(x - 1.1f * s, y - 0.5f * s, 2.2f * s, 0.5f * s);
		g.setColour(ink().withAlpha(0.5f)); g.drawRect(x - 1.1f * s, y - 0.5f * s, 2.2f * s, 0.5f * s, 0.06f); break;
	case 5: // a flyer with a smiley on it
		g.setColour(juce::Colours::white); g.fillRect(x - 0.8f * s, y - 0.25f * s, 1.6f * s, 0.25f * s);
		g.setColour(yellow()); g.fillEllipse(x - 0.2f * s, y - 0.23f * s, 0.4f * s, 0.2f * s); break;
	case 6: // a backpack
		g.setColour(c); g.fillRoundedRectangle(x - 0.8f * s, y - 1.5f * s, 1.6f * s, 1.5f * s, 0.4f * s);
		g.setColour(ink().withAlpha(0.6f)); g.drawRoundedRectangle(x - 0.8f * s, y - 1.5f * s, 1.6f * s, 1.5f * s, 0.4f * s, 0.07f); break;
	case 7: // a can
		g.setColour(juce::Colour(0xffb0b6c2)); g.fillRoundedRectangle(x - 0.35f * s, y - 1.0f * s, 0.7f * s, 1.0f * s, 0.12f * s);
		g.setColour(c); g.fillRect(x - 0.35f * s, y - 0.6f * s, 0.7f * s, 0.3f * s); break;
	default: // a dropped glow stick
		glowStick(g, x, y - 0.2f * s, 1.8f * s, 1.45f, c); break;
	}
}

// The page: a sparse crowd of smileys (with a few of them raving), the props, and Waldo.
// (wx, wy) is where Waldo stands. The same every time.
inline void crowd(juce::Graphics &g, juce::Rectangle<float> r, float wx, float wy)
{
	juce::ColourGradient sky(juce::Colour(0xff0f1a42), 0, r.getY(), juce::Colour(0xff2a3f80), 0, r.getBottom(), false);
	g.setGradientFill(sky);
	g.fillRect(r);
	unsigned seed = 3033u;
	auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return float((seed >> 8) & 0xffff) / 65535.0f; };
	juce::Graphics::ScopedSaveState ss(g);
	g.reduceClipRegion(r.toNearestInt());
	static const juce::uint32 neon[] = {0xff39ff14, 0xffff2fd0, 0xff00e5ff, 0xffffa500, 0xffb44bff, 0xfffff200};
	const float s = 1.25f;
	for (int i = 0; i < 90; ++i) { // stars
		g.setColour(juce::Colours::white.withAlpha(0.35f + 0.5f * rnd()));
		const float sz = 0.25f + 0.35f * rnd();
		g.fillEllipse(r.getX() + rnd() * r.getWidth(), r.getY() + rnd() * r.getHeight() * 0.7f, sz, sz);
	}
	g.setColour(juce::Colour(0xfffff3c0)); g.fillEllipse(r.getRight() - 40.0f, r.getY() + 4.0f, 7.0f, 7.0f); // the moon
	g.setColour(juce::Colour(0xff17234f)); g.fillEllipse(r.getRight() - 38.0f, r.getY() + 3.2f, 6.2f, 6.2f);
	int n = 0;
	for (float y = r.getY() + 5.0f; y < r.getBottom() + 7.0f; y += 4.0f) { // a packed rave: a tighter grid, fewer gaps
		for (float x = r.getX() - 3.0f; x < r.getRight() + 3.0f; x += 6.4f) {
			const float px = x + (rnd() - 0.5f) * 4.2f, py = y + (rnd() - 0.5f) * 1.2f;
			const int style = int(rnd() * 97.0f);
			if (rnd() < 0.3f) continue; // some gaps, so the page still breathes
			if (rnd() < 0.7f) groundItem(g, px + (rnd() - 0.5f) * 5.0f, py + 0.3f, int(rnd() * 20.0f), 1.3f, juce::Colour(neon[int(rnd() * 5.9f)]));
			const bool decoy = (n % 29) == 11;
			const float sc = s * (0.9f + 0.25f * rnd());
			person(g, px, py, sc, style, decoy || rnd() < 0.2f, decoy ? red() : shirt(int(rnd() * 11.9f)));
			if (rnd() < 0.55f) { // raving: a glow stick in each hand
				const juce::Colour a(neon[int(rnd() * 5.9f)]), b(neon[int(rnd() * 5.9f)]);
				glowStick(g, px - 2.0f * sc, py - 4.8f * sc, 2.4f * sc, -0.35f, a);
				glowStick(g, px + 2.0f * sc, py - 4.8f * sc, 2.4f * sc, 0.35f, b);
			}
			++n;
		}
	}
	// props, scattered across the page
	for (int i = 0; i < 42; ++i) {
		const float px = r.getX() + 4.0f + rnd() * (r.getWidth() - 8.0f), py = r.getY() + 6.0f + rnd() * (r.getHeight() - 8.0f);
		const juce::Colour c(neon[int(rnd() * 5.9f)]);
		switch (i % 7) {
		case 0: glowStick(g, px, py, 4.6f, (rnd() - 0.5f) * 2.0f, c); break;
		case 1: skateboard(g, px, py, 1.7f, c); break;
		case 2: speaker(g, px, py - 4.0f, 1.5f); break;
		case 3: record(g, px, py, 2.2f, c); break;
		case 4: balloon(g, px, py - 2.0f, 1.9f, c); break;
		case 5: bolt(g, px, py, 1.6f, c); break;
		default: // a skater riding a board
			skateboard(g, px, py + 3.4f, 1.5f, c);
			person(g, px, py + 3.0f, 1.25f, int(rnd() * 90.0f), false, shirt(int(rnd() * 11.9f)));
			break;
		}
	}
	waldoPerson(g, wx, wy, s);
}

// Comic-book dots over a flat colour (Ben-Day). Pitch and radius in the caller's units.
inline void benday(juce::Graphics &g, juce::Rectangle<float> r, juce::Colour dot, float pitch, float rad)
{
	juce::Graphics::ScopedSaveState ss(g);
	g.reduceClipRegion(r.toNearestInt());
	g.setColour(dot);
	int row = 0;
	for (float y = r.getY(); y < r.getBottom() + pitch; y += pitch * 0.5f, ++row)
		for (float x = r.getX() + (row % 2 ? pitch * 0.5f : 0.0f); x < r.getRight() + pitch; x += pitch)
			g.fillEllipse(x - rad, y - rad, 2 * rad, 2 * rad);
}

} // namespace waldo
