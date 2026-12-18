#pragma once
// PLEXI: the top half as a clear plexiglass lid over the board. An original drawing of a 303-style board (not a copy of Roland's
// artwork): a green fibreglass board with copper traces, a big 42-pin CPU, smaller chips, the transistor ladder filter in matched pairs,
// the six blue trimmers TM1-TM6 (the same ones SERVICE adjusts), electrolytic capacitors, resistors, a few wires; then the plexi itself:
// a faint smoky tint, diagonal glare streaks and a bright edge. Drawn once into the static layer.
#include <juce_graphics/juce_graphics.h>
#include <cmath>

namespace plexi {
inline void glass(juce::Graphics &g, juce::Rectangle<float> r);
inline void scene(juce::Graphics &g, juce::Rectangle<float> r)
{
	juce::Graphics::ScopedSaveState keep(g);
	g.reduceClipRegion(r.toNearestInt());
	const float x0 = r.getX(), y0 = r.getY(), W = r.getWidth(), H = r.getHeight();
	unsigned seed = 303u;
	auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return float((seed >> 8) & 0xffff) / 65535.0f; };

	// the board: deep green fibreglass, a little lighter in the middle
	juce::ColourGradient board(juce::Colour(0xff0f3a24), x0 + W * 0.5f, y0 + H * 0.45f, juce::Colour(0xff07210f), x0, y0 + H, true);
	g.setGradientFill(board);
	g.fillRect(r);

	// copper traces: thin runs with 45-degree turns and round pads at the ends
	const juce::Colour copper(0xff2f7a4a), pad(0xffc9a24a);
	for (int i = 0; i < 140; ++i) {
		float x = x0 + rnd() * W, y = y0 + rnd() * H;
		juce::Path tr;
		tr.startNewSubPath(x, y);
		const int legs = 2 + int(rnd() * 3.0f);
		for (int k = 0; k < legs; ++k) {
			const float len = 3.0f + rnd() * 14.0f;
			const int dir = int(rnd() * 4.0f);
			if (dir == 0) x += len; else if (dir == 1) y += len * 0.5f; else if (dir == 2) { x += len * 0.6f; y += len * 0.6f; } else { x += len * 0.6f; y -= len * 0.6f; }
			tr.lineTo(x, y);
		}
		g.setColour(copper);
		g.strokePath(tr, juce::PathStrokeType(0.32f + 0.25f * rnd(), juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
		g.setColour(pad);
		g.fillEllipse(x - 0.45f, y - 0.45f, 0.9f, 0.9f);
	}

	auto chip = [&](float cx, float cy, float w, float h, int pins, const char *label) {
		g.setColour(juce::Colour(0xffb8b8b0)); // the legs, both long sides
		const float step = w / float(pins + 1);
		for (int p = 1; p <= pins; ++p) {
			g.fillRect(cx - w * 0.5f + step * float(p) - 0.2f, cy - h * 0.5f - 0.7f, 0.4f, 0.7f);
			g.fillRect(cx - w * 0.5f + step * float(p) - 0.2f, cy + h * 0.5f, 0.4f, 0.7f);
		}
		g.setColour(juce::Colour(0xff141416));
		g.fillRoundedRectangle(cx - w * 0.5f, cy - h * 0.5f, w, h, 0.3f);
		g.setColour(juce::Colour(0xff2a2a2e));
		g.fillEllipse(cx - w * 0.5f + 0.5f, cy - 0.6f, 1.2f, 1.2f); // the notch
		g.setColour(juce::Colour(0xffb9b9b2));
		g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultSansSerifFontName(), h * 0.32f, juce::Font::plain)));
		g.drawText(label, juce::Rectangle<float>(cx - w * 0.5f, cy - h * 0.5f, w, h), juce::Justification::centred);
	};
	auto trimmer = [&](float cx, float cy, const char *label) { // a blue cermet trimmer with its cross slot
		g.setColour(juce::Colour(0xff1d5fc7));
		g.fillRect(cx - 1.4f, cy - 1.4f, 2.8f, 2.8f);
		g.setColour(juce::Colour(0xffe8edf2));
		g.fillEllipse(cx - 0.9f, cy - 0.9f, 1.8f, 1.8f);
		g.setColour(juce::Colour(0xff3a3f46));
		g.drawLine(cx - 0.7f, cy, cx + 0.7f, cy, 0.25f);
		g.drawLine(cx, cy - 0.7f, cx, cy + 0.7f, 0.25f);
		g.setColour(juce::Colour(0xffd9e6dc));
		g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultSansSerifFontName(), 1.1f, juce::Font::plain)));
		g.drawText(label, juce::Rectangle<float>(cx - 3.0f, cy + 1.6f, 6.0f, 1.4f), juce::Justification::centred);
	};
	auto cap = [&](float cx, float cy, float rr, juce::Colour c) { // an electrolytic seen from above: a can with its cross vent
		g.setColour(c.darker(0.4f));
		g.fillEllipse(cx - rr, cy - rr, 2 * rr, 2 * rr);
		g.setColour(c);
		g.fillEllipse(cx - rr * 0.86f, cy - rr * 0.86f, 1.72f * rr, 1.72f * rr);
		g.setColour(juce::Colour(0xffd6d8da));
		g.fillEllipse(cx - rr * 0.6f, cy - rr * 0.6f, 1.2f * rr, 1.2f * rr);
		g.setColour(juce::Colour(0xff8c8f93));
		g.drawLine(cx - rr * 0.45f, cy, cx + rr * 0.45f, cy, 0.18f);
		g.drawLine(cx, cy - rr * 0.45f, cx, cy + rr * 0.45f, 0.18f);
	};
	auto resistor = [&](float cx, float cy, bool vertical) { // a beige body with colour bands
		juce::Graphics::ScopedSaveState s(g);
		g.addTransform(juce::AffineTransform::rotation(vertical ? 1.5707963f : 0.0f, cx, cy));
		g.setColour(juce::Colour(0xffa7a9ab));
		g.drawLine(cx - 2.6f, cy, cx + 2.6f, cy, 0.22f);
		g.setColour(juce::Colour(0xffd9c49a));
		g.fillRoundedRectangle(cx - 1.6f, cy - 0.55f, 3.2f, 1.1f, 0.5f);
		static const juce::uint32 bands[] = {0xff7a3b12, 0xff111111, 0xffd2241a, 0xffd9a41a, 0xff1b54c4, 0xff2f8a3a};
		for (int b = 0; b < 3; ++b) {
			g.setColour(juce::Colour(bands[int(rnd() * 5.9f)]));
			g.fillRect(cx - 1.1f + float(b) * 0.65f, cy - 0.55f, 0.3f, 1.1f);
		}
	};
	auto transistor = [&](float cx, float cy) { // a small black TO-92, flat face and three legs
		g.setColour(juce::Colour(0xffa7a9ab));
		for (int k = -1; k <= 1; ++k) g.fillRect(cx + float(k) * 0.6f - 0.12f, cy + 0.6f, 0.24f, 0.8f);
		g.setColour(juce::Colour(0xff151517));
		juce::Path p;
		p.addPieSegment(cx - 1.0f, cy - 1.0f, 2.0f, 2.0f, -1.5707963f, 1.5707963f, 0.0f);
		g.fillPath(p);
		g.fillRect(cx - 1.0f, cy - 0.05f, 2.0f, 0.65f);
	};

	// the parts, laid out like a bass machine's board: the CPU and its memory to the left, the ladder filter in the middle, trimmers
	// along the top, the power section and its big capacitors to the right
	chip(x0 + 68.0f, y0 + 50.0f, 26.0f, 6.0f, 21, "uPD650C");
	chip(x0 + 68.0f, y0 + 60.5f, 13.0f, 4.5f, 8, "MEMORY");
	chip(x0 + 100.0f, y0 + 58.0f, 10.0f, 4.0f, 7, "4049");
	chip(x0 + 196.0f, y0 + 58.0f, 10.0f, 4.0f, 7, "4558");
	chip(x0 + 214.0f, y0 + 50.0f, 10.0f, 4.0f, 7, "4558");
	for (int k = 0; k < 8; ++k) { // the ladder: four matched pairs, with the small capacitors between the rungs
		transistor(x0 + 120.0f + float(k) * 3.2f, y0 + 46.0f);
		transistor(x0 + 120.0f + float(k) * 3.2f, y0 + 51.5f);
	}
	for (int k = 0; k < 4; ++k) {
		g.setColour(juce::Colour(0xffc58a2a)); // the film capacitors
		g.fillRoundedRectangle(x0 + 121.0f + float(k) * 6.4f, y0 + 56.0f, 2.4f, 1.4f, 0.3f);
	}
	static const char *const tm[6] = {"TM1", "TM2", "TM3", "TM4", "TM5", "TM6"};
	for (int k = 0; k < 6; ++k)
		trimmer(x0 + 132.0f + float(k) * 9.0f, y0 + 38.0f, tm[k]);
	cap(x0 + 238.0f, y0 + 56.0f, 3.2f, juce::Colour(0xff1c3a8a));
	cap(x0 + 246.5f, y0 + 61.0f, 2.6f, juce::Colour(0xff1c3a8a));
	cap(x0 + 98.0f, y0 + 45.0f, 1.8f, juce::Colour(0xff2b2b2f));
	cap(x0 + 182.0f, y0 + 62.0f, 1.8f, juce::Colour(0xff2b2b2f));
	cap(x0 + 30.0f, y0 + 62.0f, 2.2f, juce::Colour(0xff7a1d1d));
	for (int k = 0; k < 26; ++k)
		resistor(x0 + 18.0f + rnd() * (W - 36.0f), y0 + 6.0f + rnd() * (H - 12.0f), rnd() < 0.4f);
	for (int k = 0; k < 7; ++k) { // a few insulated jumper wires, slightly sagging
		const float ax = x0 + rnd() * W, ay = y0 + rnd() * H, bx = ax + (rnd() - 0.5f) * 60.0f, by = ay + (rnd() - 0.5f) * 20.0f;
		juce::Path wire;
		wire.startNewSubPath(ax, ay);
		wire.quadraticTo(0.5f * (ax + bx), 0.5f * (ay + by) + 4.0f, bx, by);
		static const juce::uint32 wc[] = {0xffd23a2a, 0xff2a63d2, 0xffe8c92a, 0xfff0f0f0};
		g.setColour(juce::Colour(wc[k % 4]).withAlpha(0.85f));
		g.strokePath(wire, juce::PathStrokeType(0.55f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
	}

	glass(g, r);
}
// The plexi itself, over whatever board is under it: a faint smoky tint, long diagonal glare streaks and a lit top edge.
inline void glass(juce::Graphics &g, juce::Rectangle<float> r)
{
	juce::Graphics::ScopedSaveState keep(g);
	g.reduceClipRegion(r.toNearestInt());
	const float x0 = r.getX(), y0 = r.getY(), W = r.getWidth(), H = r.getHeight();
	unsigned seed = 909u;
	auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return float((seed >> 8) & 0xffff) / 65535.0f; };
	g.setColour(juce::Colour(0xff0a1410).withAlpha(0.28f));
	g.fillRect(r);
	for (int k = 0; k < 5; ++k) {
		const float sx = x0 + W * (0.08f + 0.21f * float(k)) + rnd() * 12.0f, wdt = 4.0f + rnd() * 9.0f;
		juce::Path streak;
		streak.addQuadrilateral(sx, y0, sx + wdt, y0, sx + wdt - H * 0.55f, y0 + H, sx - H * 0.55f, y0 + H);
		juce::ColourGradient gl(juce::Colours::white.withAlpha(0.0f), sx - 6.0f, y0, juce::Colours::white.withAlpha(0.0f), sx + wdt + 6.0f, y0, false);
		gl.addColour(0.5, juce::Colours::white.withAlpha(0.06f + 0.05f * rnd()));
		g.setGradientFill(gl);
		g.fillPath(streak);
	}
	g.setColour(juce::Colours::white.withAlpha(0.35f));
	g.fillRect(x0, y0, W, 0.35f);
	g.setColour(juce::Colours::white.withAlpha(0.12f));
	g.fillRect(x0, y0 + 0.35f, W, 0.6f);
}
} // namespace plexi
