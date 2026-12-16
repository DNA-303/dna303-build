#pragma once

// COTTON CANDY's surfaces: iridescent mylar, baby-blue gel, glitter and the silver-outline angels.
// Everything is drawn in whatever units the caller's Graphics is set to (mm on the panel, pixels in
// the drawer): sizes are passed as a "unit" (how big one thin line is in those units).
#include <juce_graphics/juce_graphics.h>
#include <cmath>

namespace gel {

inline juce::Colour babyBlue() { return juce::Colour(0xff9fd2f3); }

// Mylar: a soft pink / lilac / baby blue / aqua sweep with a few light blooms and faint diagonal sheen.
inline void mylar(juce::Graphics &g, juce::Rectangle<float> r)
{
	juce::ColourGradient sweep(juce::Colour(0xfff3b9d9), r.getX(), r.getY(), juce::Colour(0xffa6e6df), r.getRight(), r.getBottom(), false);
	sweep.addColour(0.22, juce::Colour(0xffd3b6f0)); // lilac
	sweep.addColour(0.45, juce::Colour(0xffa9d3f6)); // baby blue
	sweep.addColour(0.62, juce::Colour(0xffbfe9ea)); // aqua
	sweep.addColour(0.80, juce::Colour(0xffe9b8e0)); // orchid pink
	g.setGradientFill(sweep);
	g.fillRect(r);
	auto bloom = [&](float fx, float fy, float rad, juce::uint32 c, float a) {
		const float cx = r.getX() + fx * r.getWidth(), cy = r.getY() + fy * r.getHeight(), rr = rad * r.getWidth();
		juce::ColourGradient b(juce::Colour(c).withAlpha(a), cx, cy, juce::Colour(c).withAlpha(0.0f), cx + rr, cy, true);
		g.setGradientFill(b);
		g.fillRect(r);
	};
	bloom(0.12f, 0.30f, 0.22f, 0xffffffff, 0.30f);
	bloom(0.38f, 0.85f, 0.20f, 0xff8fe0ff, 0.28f);
	bloom(0.66f, 0.20f, 0.24f, 0xffd9a8ff, 0.30f);
	bloom(0.90f, 0.75f, 0.20f, 0xffffc4e8, 0.30f);
	// Fine diagonal sheen streaks
	juce::Graphics::ScopedSaveState s(g);
	g.reduceClipRegion(r.toNearestInt());
	for (int i = -4; i < 24; ++i) {
		const float x = r.getX() + (float(i) + 0.5f) * r.getWidth() / 20.0f;
		g.setColour(juce::Colours::white.withAlpha((i % 3 == 0) ? 0.11f : 0.05f));
		g.drawLine(x, r.getBottom(), x + r.getHeight() * 0.9f, r.getY(), r.getWidth() * 0.006f * ((i % 3 == 0) ? 2.2f : 1.0f));
	}
}

// A glossy "gel" slab: lighter at the top, a clear bright band, a soft shadow at the bottom edge.
inline void gelPlate(juce::Graphics &g, juce::Rectangle<float> r, juce::Colour base)
{
	juce::ColourGradient body(base.brighter(0.18f), r.getX(), r.getY(), base.darker(0.10f), r.getX(), r.getBottom(), false);
	g.setGradientFill(body);
	g.fillRect(r);
	juce::ColourGradient band(juce::Colours::white.withAlpha(0.42f), r.getX(), r.getY(), juce::Colours::white.withAlpha(0.0f), r.getX(), r.getY() + r.getHeight() * 0.38f, false);
	g.setGradientFill(band);
	g.fillRect(r.withHeight(r.getHeight() * 0.38f));
	juce::ColourGradient glint(juce::Colours::white.withAlpha(0.22f), r.getX(), r.getY(), juce::Colours::white.withAlpha(0.0f), r.getX() + r.getWidth() * 0.5f, r.getY() + r.getHeight() * 0.7f, false);
	g.setGradientFill(glint);
	g.fillRect(r);
}

// A gel dome: a rounded blob of baby-blue gel with a bright specular and a deeper rim.
inline void gelDisc(juce::Graphics &g, float cx, float cy, float rad, juce::Colour base, float unit)
{
	juce::ColourGradient dome(base.brighter(0.42f), cx - rad * 0.35f, cy - rad * 0.4f, base.darker(0.22f), cx + rad * 0.75f, cy + rad * 0.85f, true);
	dome.clearColours();
	dome.addColour(0.0, base.brighter(0.50f));
	dome.addColour(0.55, base);
	dome.addColour(1.0, base.darker(0.25f));
	g.setGradientFill(dome);
	g.fillEllipse(cx - rad, cy - rad, 2 * rad, 2 * rad);
	g.setColour(base.darker(0.45f).withAlpha(0.75f));
	g.drawEllipse(cx - rad, cy - rad, 2 * rad, 2 * rad, unit);
	// the wet highlight, and a tiny second glint
	juce::Path hl;
	hl.addEllipse(cx - rad * 0.62f, cy - rad * 0.80f, rad * 0.82f, rad * 0.42f);
	hl.applyTransform(juce::AffineTransform::rotation(-0.5f, cx - rad * 0.2f, cy - rad * 0.6f));
	g.setColour(juce::Colours::white.withAlpha(0.70f));
	g.fillPath(hl);
	g.setColour(juce::Colours::white.withAlpha(0.55f));
	g.fillEllipse(cx + rad * 0.30f, cy + rad * 0.45f, rad * 0.16f, rad * 0.16f);
}

// A baby-blue button with a soft glitter finish. Pseudo-random, but the same every time it is drawn.
inline void glitterCap(juce::Graphics &g, juce::Rectangle<float> r, float corner, float unit, bool down)
{
	// blue caps (a little deeper than the knobs and the gel plate under them) with a soft glitter
	juce::ColourGradient body(juce::Colour(0xff8fc5ee), r.getX(), r.getY(), juce::Colour(0xff5e9ed6), r.getX(), r.getBottom(), false); // a little darker blue than the knobs (0xff9fd2f3)
	g.setGradientFill(body);
	g.fillRoundedRectangle(r, corner);
	juce::Graphics::ScopedSaveState s(g);
	juce::Path clip;
	clip.addRoundedRectangle(r, corner);
	g.reduceClipRegion(clip);
	unsigned seed = unsigned(std::fabs(r.getX() * 131.0f + r.getY() * 71.0f) * 100.0f) + 12345u;
	auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return float((seed >> 8) & 0xffff) / 65535.0f; };
	static const juce::uint32 tints[] = {0xffffffff, 0xfff6c6e6, 0xffd9f0ff, 0xffd8c8ff, 0xffbff2ea, 0xffcfe9ff};
	const int n = juce::jmax(8, int(r.getWidth() * r.getHeight() / (unit * unit * 5.0f)));
	for (int i = 0; i < n; ++i) {
		const float x = r.getX() + rnd() * r.getWidth(), y = r.getY() + rnd() * r.getHeight();
		const float sz = unit * (0.25f + 0.5f * rnd());
		g.setColour(juce::Colour(tints[int(rnd() * 5.99f)]).withAlpha(0.55f + 0.45f * rnd()));
		g.fillRect(x, y, sz, sz);
	}
	if (down) {
		g.setColour(juce::Colour(0x30506a96));
		g.fillRect(r);
	}
}

// A silver outline: light and steel in a gradient, as thin line art (no fill).
inline void silverStroke(juce::Graphics &g, const juce::Path &p, juce::Rectangle<float> box, float width)
{
	// a pale glow under the line so it reads on pastel gel, then the silver itself
	g.setColour(juce::Colours::white.withAlpha(0.55f));
	g.strokePath(p, juce::PathStrokeType(width * 2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
	juce::ColourGradient silver(juce::Colour(0xffc9d1de), box.getX(), box.getY(), juce::Colour(0xff56627a), box.getRight(), box.getBottom(), false);
	silver.addColour(0.45, juce::Colour(0xff8f9bb0));
	g.setGradientFill(silver);
	g.strokePath(p, juce::PathStrokeType(width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// A cute angel (halo, round head with a happy face, little gown, scalloped wings) in outline.
// With `note` it holds a music note up in its right hand. Drawn into `box` (any size, any units).
inline void angel(juce::Graphics &g, juce::Rectangle<float> box, bool note)
{
	const float s = juce::jmin(box.getWidth(), box.getHeight()) / 100.0f;
	const float ox = box.getCentreX() - 50.0f * s, oy = box.getCentreY() - 50.0f * s;
	auto P = [&](float x, float y) { return juce::Point<float>(ox + x * s, oy + y * s); };
	auto at = [&](juce::Path &p, const juce::AffineTransform &t) { p.applyTransform(t); };
	juce::Path path;
	const auto xf = juce::AffineTransform::scale(s).translated(ox, oy);

	// halo
	{ juce::Path h; h.addEllipse(38.5f, 8.0f, 23.0f, 7.0f); at(h, xf); path.addPath(h); }
	// head
	{ juce::Path h; h.addEllipse(37.0f, 17.0f, 26.0f, 26.0f); at(h, xf); path.addPath(h); }
	// fringe curl and a tuft
	{ juce::Path h;
	  h.startNewSubPath(39.5f, 26.0f); h.quadraticTo(46.0f, 20.0f, 55.0f, 23.5f); h.quadraticTo(58.0f, 24.5f, 60.5f, 27.0f);
	  h.startNewSubPath(48.0f, 17.8f); h.quadraticTo(46.0f, 13.5f, 51.0f, 13.0f);
	  at(h, xf); path.addPath(h); }
	// happy closed eyes, smile, blush
	{ juce::Path h;
	  h.startNewSubPath(42.5f, 31.5f); h.quadraticTo(45.0f, 34.5f, 47.5f, 31.5f);
	  h.startNewSubPath(52.5f, 31.5f); h.quadraticTo(55.0f, 34.5f, 57.5f, 31.5f);
	  h.startNewSubPath(47.8f, 36.4f); h.quadraticTo(50.0f, 38.8f, 52.2f, 36.4f);
	  h.addEllipse(39.6f, 34.4f, 3.6f, 2.4f); h.addEllipse(56.8f, 34.4f, 3.6f, 2.4f);
	  at(h, xf); path.addPath(h); }
	// gown
	{ juce::Path h;
	  h.startNewSubPath(43.0f, 45.0f); h.lineTo(57.0f, 45.0f);
	  h.cubicTo(60.0f, 58.0f, 69.0f, 72.0f, 72.0f, 88.0f);
	  h.quadraticTo(50.0f, 97.0f, 28.0f, 88.0f);
	  h.cubicTo(31.0f, 72.0f, 40.0f, 58.0f, 43.0f, 45.0f);
	  h.closeSubPath();
	  // a little belt bow
	  h.startNewSubPath(44.5f, 62.0f); h.quadraticTo(50.0f, 65.0f, 55.5f, 62.0f);
	  at(h, xf); path.addPath(h); }
	// wings: three scallops each side
	for (int side = 0; side < 2; ++side) {
		juce::Path w;
		w.startNewSubPath(42.0f, 50.0f);
		w.cubicTo(32.0f, 36.0f, 12.0f, 32.0f, 5.0f, 43.0f);
		w.quadraticTo(2.0f, 55.0f, 12.0f, 55.0f);
		w.quadraticTo(10.0f, 65.0f, 21.0f, 63.0f);
		w.quadraticTo(21.0f, 71.0f, 33.0f, 66.0f);
		w.lineTo(41.0f, 60.0f);
		if (side == 1)
			w.applyTransform(juce::AffineTransform::scale(-1.0f, 1.0f, 50.0f, 0.0f));
		at(w, xf); path.addPath(w);
	}
	// arms (and the note)
	{ juce::Path h;
	  h.startNewSubPath(43.5f, 50.0f); h.quadraticTo(37.0f, 56.0f, 41.0f, 62.0f); // left arm, resting
	  if (!note) {
		  h.startNewSubPath(56.5f, 50.0f); h.quadraticTo(63.0f, 56.0f, 59.0f, 62.0f);
	  } else {
		  h.startNewSubPath(56.5f, 50.0f); h.quadraticTo(67.0f, 50.0f, 71.0f, 41.0f); // right arm up
		  h.addEllipse(69.0f, 37.5f, 5.0f, 5.0f);                                     // the hand
	  }
	  at(h, xf); path.addPath(h); }
	if (note) {
		juce::Path n;
		n.addEllipse(76.0f, 27.0f, 10.5f, 7.6f);          // note head
		n.startNewSubPath(85.6f, 30.2f); n.lineTo(85.6f, 7.0f); // stem
		n.startNewSubPath(85.6f, 7.0f); n.cubicTo(93.0f, 9.0f, 96.0f, 16.0f, 91.0f, 22.0f); // flag
		n.applyTransform(juce::AffineTransform::rotation(0.0f));
		at(n, xf); path.addPath(n);
	}
	// sparkles
	auto sparkle = [&](float x, float y, float r) {
		juce::Path sp;
		sp.startNewSubPath(x, y - r); sp.lineTo(x, y + r);
		sp.startNewSubPath(x - r, y); sp.lineTo(x + r, y);
		sp.applyTransform(xf); path.addPath(sp);
	};
	sparkle(14.0f, 16.0f, 3.6f);
	sparkle(88.0f, 52.0f, 3.0f);
	if (!note) sparkle(86.0f, 16.0f, 3.4f);
	silverStroke(g, path, box, juce::jmax(0.4f, 2.8f * s));
}

} // namespace gel
