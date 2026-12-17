#pragma once

// The LHASA skin: a soft painted sky and meadow with little hand-painted Lhasa Apsos scattered across it
// (a cream-and-grey scruffy dog with a fringe over big shiny eyes), and a warm terracotta plate under
// the keys: blue above, its opposite below. Everything is drawn in the caller's units (mm on the panel).
#include <juce_graphics/juce_graphics.h>
#include <cmath>

namespace ghibli {

inline juce::Colour terracotta() { return juce::Colour(0xffe0946e); }
inline juce::Colour brown() { return juce::Colour(0xff4a3226); }
inline juce::Colour ink() { return juce::Colour(0xff26344a); }

inline void cloud(juce::Graphics &g, float cx, float cy, float s)
{
	g.setColour(juce::Colour(0xffffffff).withAlpha(0.88f));
	g.fillEllipse(cx - 2.6f * s, cy - 0.5f * s, 3.2f * s, 1.7f * s);
	g.fillEllipse(cx - 1.2f * s, cy - 1.5f * s, 3.0f * s, 2.4f * s);
	g.fillEllipse(cx + 0.6f * s, cy - 0.8f * s, 3.0f * s, 1.9f * s);
	g.setColour(juce::Colour(0xffcfe2f0).withAlpha(0.7f)); // a soft shadow under it
	g.fillEllipse(cx - 1.8f * s, cy + 0.5f * s, 4.4f * s, 0.7f * s);
}

// One small Lhasa Apso, hand-painted style. pose 0: sitting and looking out; 1: curled up asleep; 2: just the
// head peeking over the grass. (cx, baseY) is the middle of its feet; s = mm per dog unit (about 5 units tall).
inline void dog(juce::Graphics &g, float cx, float baseY, float s, int pose, bool flip)
{
	juce::Graphics::ScopedSaveState ss(g);
	if (flip) g.addTransform(juce::AffineTransform::scale(-1.0f, 1.0f, cx, baseY));
	const juce::Colour cream(0xfff0d9a8), creamShade(0xffd2ad74), grey(0xffcfcac0), greyDark(0xff948f86), pale(0xfffbf6ec), dark(0xff1c1720);
	auto X = [&](float u) { return cx + u * s; };
	auto Y = [&](float u) { return baseY - u * s; };
	auto shaded = [&](juce::Rectangle<float> r, juce::Colour a, juce::Colour b) {
		juce::ColourGradient gr(a, r.getX(), r.getY(), b, r.getX(), r.getBottom(), false);
		g.setGradientFill(gr); g.fillEllipse(r);
	};
	if (pose == 1) { // asleep: a cream loaf with a grey head on its paws
		shaded({X(-2.6f), Y(2.6f), 5.2f * 1.0f * s, 2.6f * s}, cream, creamShade);
		shaded({X(-3.0f), Y(2.4f), 2.6f * s, 2.2f * s}, pale, grey);
		g.setColour(greyDark); g.drawLine(X(-2.4f), Y(1.5f), X(-1.8f), Y(1.4f), 0.1f * s);   // a closed eye
		g.setColour(dark); g.fillEllipse(X(-3.05f), Y(1.3f), 0.55f * s, 0.4f * s);
		g.setColour(creamShade); g.drawLine(X(1.2f), Y(2.6f), X(1.0f), Y(1.1f), 0.1f * s);
		return;
	}
	if (pose == 0) { // sitting: a cream body under the head
		shaded({X(-2.0f), Y(3.4f), 4.0f * s, 3.4f * s}, cream, creamShade);
		g.setColour(creamShade);
		for (int i = -2; i <= 2; ++i) g.drawLine(X(float(i) * 0.7f), Y(1.9f), X(float(i) * 0.7f + 0.1f), Y(0.1f), 0.09f * s);
	}
	const float hy = pose == 2 ? 0.2f : 2.4f;
	g.setColour(greyDark);                                                          // drooping ears
	g.fillEllipse(X(-2.45f), Y(hy + 3.0f), 1.5f * s, 2.9f * s);
	g.fillEllipse(X(0.95f), Y(hy + 3.0f), 1.5f * s, 2.9f * s);
	shaded({X(-1.9f), Y(hy + 3.6f), 3.8f * s, 3.3f * s}, grey, juce::Colour(0xffe6e1d6)); // the head
	shaded({X(-1.6f), Y(hy + 1.9f), 3.2f * s, 2.4f * s}, pale, juce::Colour(0xffe8e2d4)); // beard and cheeks
	g.setColour(juce::Colour(0xffe9a0a0).withAlpha(0.55f));                         // rosy cheeks
	g.fillEllipse(X(-1.5f), Y(hy + 2.1f), 0.8f * s, 0.5f * s);
	g.fillEllipse(X(0.7f), Y(hy + 2.1f), 0.8f * s, 0.5f * s);
	{   // scruff: stray tufts all round the head, a ragged beard and wispy ear fringe
		unsigned sd = 991u + unsigned(pose) * 7u;
		auto r2 = [&sd] { sd = sd * 1664525u + 1013904223u; return float((sd >> 8) & 0xffff) / 65535.0f; };
		const float hcx = X(0.0f), hcy = Y(hy + 3.6f - 1.65f + 0.0f);
		for (int i = 0; i < 26; ++i) {
			const float a = juce::MathConstants<float>::twoPi * (float(i) + r2() * 0.6f) / 26.0f;
			const float rx = 1.95f * s, ry = 1.7f * s, len = (0.35f + 0.55f * r2()) * s;
			g.setColour((i % 3 ? grey : pale).withAlpha(0.95f));
			g.drawLine(hcx + std::cos(a) * rx * 0.9f, hcy + std::sin(a) * ry * 0.9f,
			           hcx + std::cos(a + 0.12f) * (rx + len), hcy + std::sin(a + 0.12f) * (ry + len), 0.11f * s);
		}
		g.setColour(pale);
		for (int i = 0; i < 9; ++i) { // the beard straggling below
			const float u = -1.5f + 0.38f * float(i);
			g.drawLine(X(u), Y(hy + 1.7f), X(u + (r2() - 0.5f) * 0.4f), Y(hy + 0.5f - 0.5f * r2()), 0.12f * s);
		}
		g.setColour(greyDark.withAlpha(0.7f));
		for (int i = 0; i < 6; ++i) { // loose hairs across the ears
			g.drawLine(X(-2.4f + 0.18f * float(i)), Y(hy + 2.9f), X(-2.6f + 0.2f * float(i)), Y(hy + 0.4f - 0.3f * r2()), 0.07f * s);
			g.drawLine(X(1.0f + 0.2f * float(i)), Y(hy + 2.9f), X(1.2f + 0.2f * float(i)), Y(hy + 0.4f - 0.3f * r2()), 0.07f * s);
		}
	}
	g.setColour(greyDark.withAlpha(0.8f));                                          // fringe and shaggy strands
	for (int i = 0; i < 8; ++i) {
		const float u = -1.4f + 0.4f * float(i);
		g.drawLine(X(u), Y(hy + 3.45f), X(u + (i - 3.5f) * 0.06f), Y(hy + 2.55f), 0.08f * s);
	}
	for (int i = 0; i < 5; ++i) {
		const float u = -1.0f + 0.5f * float(i);
		g.drawLine(X(u), Y(hy + 1.3f), X(u + (i - 2) * 0.08f), Y(hy + 0.3f), 0.07f * s);
	}
	g.setColour(greyDark.withAlpha(0.75f));                                         // wisps of fringe falling over the eyes
	for (int i = 0; i < 10; ++i) {
		const float u = -1.5f + 0.34f * float(i);
		g.drawLine(X(u), Y(hy + 3.4f), X(u + (i % 2 ? 0.15f : -0.12f)), Y(hy + 2.55f), 0.07f * s);
	}
	for (int e = 0; e < 2; ++e) {                                                   // big shiny eyes
		const float ex = e ? 0.45f : -1.05f;
		g.setColour(dark); g.fillEllipse(X(ex), Y(hy + 3.0f), 0.62f * s, 0.7f * s);
		g.setColour(juce::Colours::white); g.fillEllipse(X(ex + 0.12f), Y(hy + 2.95f), 0.2f * s, 0.24f * s);
	}
	g.setColour(dark);                                                              // nose with a highlight, a tiny smile
	g.fillEllipse(X(-0.45f), Y(hy + 2.45f), 0.95f * s, 0.7f * s);
	g.setColour(juce::Colours::white.withAlpha(0.7f)); g.fillEllipse(X(-0.2f), Y(hy + 2.35f), 0.25f * s, 0.15f * s);
	juce::Path smile; smile.startNewSubPath(X(-0.7f), Y(hy + 1.75f)); smile.quadraticTo(X(0.0f), Y(hy + 1.35f), X(0.7f), Y(hy + 1.75f));
	g.setColour(dark.withAlpha(0.8f)); g.strokePath(smile, juce::PathStrokeType(0.08f * s));
}

// An ink-wash Lhasa Apso in profile, facing right: a long coat sweeping to the ground, a plumed tail curled
// over the back, a topknot and a fringe over the eyes. (cx, baseY) is the middle of its feet; s = mm per unit
// (the dog is about 4.5 units long). pose 0 stands, 1 sits, 2 lies down.
inline void inkDog(juce::Graphics &g, float cx, float baseY, float s, int pose, bool flip, juce::Colour ink)
{
	juce::Graphics::ScopedSaveState ss(g);
	if (flip) g.addTransform(juce::AffineTransform::scale(-1.0f, 1.0f, cx, baseY));
	auto P = [&](float x, float y) { return juce::Point<float>(cx + x * s, baseY - y * s); };
	g.setColour(ink);
	juce::Path body;
	if (pose == 0) { // standing
		body.startNewSubPath(P(1.5f, 2.3f));
		body.cubicTo(P(0.8f, 2.75f), P(-0.8f, 2.8f), P(-1.7f, 2.55f));
		body.cubicTo(P(-2.3f, 2.0f), P(-2.4f, 0.9f), P(-2.2f, 0.25f));
		for (int i = 0; i < 6; ++i) { // a ragged hem of coat
			const float x0 = -2.2f + 0.72f * float(i);
			body.quadraticTo(P(x0 + 0.2f, 0.0f + (i % 2) * 0.12f), P(x0 + 0.42f, 0.35f));
			body.lineTo(P(x0 + 0.72f, 0.12f + (i % 2) * 0.1f));
		}
		body.cubicTo(P(1.9f, 0.3f), P(2.0f, 1.2f), P(1.5f, 2.3f));
		body.closeSubPath();
	} else if (pose == 1) { // sitting
		body.startNewSubPath(P(1.2f, 3.0f));
		body.cubicTo(P(0.4f, 3.2f), P(-1.2f, 2.6f), P(-1.8f, 1.4f));
		body.cubicTo(P(-2.1f, 0.8f), P(-2.0f, 0.3f), P(-1.6f, 0.15f));
		for (int i = 0; i < 5; ++i) {
			const float x0 = -1.6f + 0.62f * float(i);
			body.quadraticTo(P(x0 + 0.2f, -0.02f + (i % 2) * 0.1f), P(x0 + 0.38f, 0.35f));
			body.lineTo(P(x0 + 0.62f, 0.12f));
		}
		body.cubicTo(P(1.8f, 0.3f), P(1.7f, 2.2f), P(1.2f, 3.0f));
		body.closeSubPath();
	} else { // lying, head up
		body.startNewSubPath(P(1.3f, 1.3f));
		body.cubicTo(P(0.4f, 1.75f), P(-1.4f, 1.8f), P(-2.2f, 1.2f));
		body.cubicTo(P(-2.6f, 0.7f), P(-2.4f, 0.2f), P(-2.0f, 0.1f));
		for (int i = 0; i < 6; ++i) {
			const float x0 = -2.0f + 0.68f * float(i);
			body.quadraticTo(P(x0 + 0.2f, -0.03f + (i % 2) * 0.08f), P(x0 + 0.4f, 0.25f));
			body.lineTo(P(x0 + 0.68f, 0.08f));
		}
		body.cubicTo(P(1.9f, 0.2f), P(1.8f, 0.8f), P(1.3f, 1.3f));
		body.closeSubPath();
	}
	g.fillPath(body);
	const float hx = pose == 1 ? 1.5f : pose == 2 ? 1.7f : 2.15f;
	const float hy = pose == 1 ? 3.7f : pose == 2 ? 1.75f : 3.0f;
	juce::Path head; // the head with its long fringe and the drooping ear
	head.startNewSubPath(P(hx - 0.6f, hy - 0.2f));
	head.cubicTo(P(hx - 0.75f, hy + 0.55f), P(hx - 0.1f, hy + 0.95f), P(hx + 0.45f, hy + 0.7f));
	head.cubicTo(P(hx + 0.9f, hy + 0.55f), P(hx + 1.15f, hy + 0.15f), P(hx + 1.2f, hy - 0.1f)); // the forehead down the muzzle
	head.lineTo(P(hx + 1.0f, hy - 0.4f));
	head.cubicTo(P(hx + 0.8f, hy - 0.75f), P(hx + 0.3f, hy - 1.1f), P(hx - 0.1f, hy - 1.25f)); // a bearded chin
	head.cubicTo(P(hx - 0.45f, hy - 1.1f), P(hx - 0.7f, hy - 0.7f), P(hx - 0.6f, hy - 0.2f));
	head.closeSubPath();
	g.fillPath(head);
	g.fillEllipse(P(hx - 0.35f, hy + 1.05f).x, P(hx - 0.35f, hy + 1.05f).y, 0.5f * s, 0.55f * s); // the topknot
	juce::Path tail; // the plumed tail, curled up and over the back
	const float tx = pose == 2 ? -2.3f : -1.9f, ty = pose == 0 ? 2.45f : pose == 1 ? 1.7f : 1.2f;
	tail.startNewSubPath(P(tx, ty));
	tail.cubicTo(P(tx - 0.55f, ty + 0.7f), P(tx - 0.25f, ty + 1.5f), P(tx + 0.55f, ty + 1.35f));
	tail.cubicTo(P(tx + 0.1f, ty + 1.05f), P(tx - 0.05f, ty + 0.6f), P(tx + 0.25f, ty + 0.1f));
	tail.closeSubPath();
	g.fillPath(tail);
	g.setColour(juce::Colour(0xff2a2018)); // a dark eye under the fringe and the nose
	g.fillEllipse(P(hx + 0.45f, hy + 0.05f).x, P(hx + 0.45f, hy + 0.05f).y, 0.17f * s, 0.15f * s);
	g.fillEllipse(P(hx + 1.0f, hy - 0.15f).x, P(hx + 1.0f, hy - 0.15f).y, 0.28f * s, 0.22f * s);
}

// A broken-colour brush dab: a short, round-ended stroke.
inline void dab(juce::Graphics &g, float x, float y, float len, float ang, float w, juce::Colour c)
{
	juce::Path p;
	p.startNewSubPath(x - std::cos(ang) * len * 0.5f, y - std::sin(ang) * len * 0.5f);
	p.lineTo(x + std::cos(ang) * len * 0.5f, y + std::sin(ang) * len * 0.5f);
	g.setColour(c);
	g.strokePath(p, juce::PathStrokeType(w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// The page, in the manner of an impressionist plein-air study: no outlines, only short broken strokes of
// colour. A hazy lilac-and-gold sky through the leaves, soft clumps of trees, and a poppy meadow dissolving
// into dabs of green, red and violet, with small cream Lhasa Apsos resting in it. Light enough for the print.
inline void scene(juce::Graphics &g, juce::Rectangle<float> r)
{
	const float W = r.getWidth(), X0 = r.getX(), Y0 = r.getY(), B = r.getBottom();
	juce::ColourGradient base(juce::Colour(0xffc9d6e6), 0, Y0, juce::Colour(0xffe7e6c4), 0, B, false);
	g.setGradientFill(base);
	g.fillRect(r);
	juce::Graphics::ScopedSaveState ss(g);
	g.reduceClipRegion(r.toNearestInt());
	unsigned seed = 1872u; // (Impression, Sunrise)
	auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return float((seed >> 8) & 0xffff) / 65535.0f; };
	auto pick = [&](const juce::uint32 *pal, int n) { return juce::Colour(pal[int(rnd() * (float(n) - 0.01f))]); };
	auto meadowTop = [&](float x) { return B - 27.0f + 6.0f * (x - X0) / W + 2.5f * std::sin(x * 0.045f) ; };

	// sky: horizontal wash strokes in blue, lilac, pale rose and gold
	static const juce::uint32 skyP[] = {0xffbcd0e6, 0xffcfc8e4, 0xffe8d3d6, 0xfff1e3b4, 0xffa9c4de, 0xffdde6ee};
	for (int i = 0; i < 700; ++i) {
		const float x = X0 + rnd() * W, y = Y0 + rnd() * (B - Y0 - 14.0f);
		dab(g, x, y, 3.0f + rnd() * 5.0f, (rnd() - 0.5f) * 0.25f, 1.3f + rnd() * 1.2f, pick(skyP, 6).withAlpha(0.55f));
	}
	// white-gold clouds, scumbled
	for (int c = 0; c < 6; ++c) {
		const float cx = X0 + rnd() * W, cy = Y0 + 6.0f + rnd() * 22.0f;
		for (int k = 0; k < 40; ++k)
			dab(g, cx + (rnd() - 0.5f) * 30.0f, cy + (rnd() - 0.5f) * 5.0f, 3.0f + rnd() * 4.0f, (rnd() - 0.5f) * 0.3f, 1.2f, juce::Colour(rnd() < 0.5f ? 0xfffff4e0 : 0xfffbe6c8).withAlpha(0.6f));
	}
	// trees: clumps of upward-and-sideways dabs, cooler and deeper in the shade, warm where the sun lands
	static const juce::uint32 treeP[] = {0xff5d8a5c, 0xff72a064, 0xff86b070, 0xff4f7a58, 0xff9cbf7e, 0xff6a8fa0};
	static const juce::uint32 sunP[] = {0xffe3dc8a, 0xffcfd884, 0xfff0e6a0};
	const float clumps[][3] = {{0.02f, 26.0f, 16.0f}, {0.07f, 24.0f, 20.0f}, {0.13f, 20.0f, 13.0f}, {0.2f, 30.0f, 15.0f}, {0.27f, 22.0f, 14.0f}, {0.34f, 20.0f, 13.0f}, {0.41f, 28.0f, 14.0f}, {0.47f, 20.0f, 12.0f}, {0.52f, 26.0f, 14.0f}, {0.59f, 22.0f, 13.0f}, {0.66f, 18.0f, 15.0f}, {0.73f, 26.0f, 14.0f}, {0.8f, 28.0f, 22.0f}, {0.87f, 20.0f, 14.0f}, {0.94f, 24.0f, 18.0f}, {0.99f, 28.0f, 14.0f}};
	for (const auto &cl : clumps) {
		const float cx = X0 + cl[0] * W, cy = Y0 + cl[1], rad = cl[2] * 1.3f; // broad crowns that overlap their neighbours
		for (int k = 0; k < 520; ++k) {
			const float a = rnd() * 6.2832f, d = std::sqrt(rnd()) * rad;
			const float x = cx + std::cos(a) * d * 1.25f, y = cy + std::sin(a) * d * 0.8f;
			if (y > meadowTop(x) - 1.0f) continue;
			const bool lit = (y < cy - rad * 0.2f) && rnd() < 0.45f;
			dab(g, x, y, 1.6f + rnd() * 2.2f, -0.9f + rnd() * 1.8f + (rnd() < 0.5f ? 1.57f : 0.0f), 1.0f + rnd() * 0.8f, (lit ? pick(sunP, 3) : pick(treeP, 6)).withAlpha(0.8f));
		}
		// a trunk laid in with a few vertical dabs
		for (int k = 0; k < 8; ++k)
			{ for (int t = -1; t <= 1; ++t) dab(g, cx + t * 0.7f + std::sin(float(k) * 0.9f + cl[0] * 20.0f) * 0.45f + (rnd() - 0.5f) * 0.4f, cy + rad * 0.45f + k * 2.2f, 3.0f, 1.57f + (rnd() - 0.5f) * 0.1f, 1.1f, juce::Colour(t < 0 ? 0xff8a7a62 : t > 0 ? 0xff55473a : 0xff6a5a48).withAlpha(0.85f)); }
		// limbs forking off the trunk into the crown, each with a smaller twig, so no tree is a single straight stem
		for (int b = 0; b < 6; ++b) {
			const float by = cy + rad * 0.5f + rnd() * rad * 0.5f, side = (b % 2) ? 1.0f : -1.0f;
			float px = cx, py = by, ang = -1.57f + side * (0.7f + rnd() * 0.5f);
			const int segs = 4 + int(rnd() * 3.0f);
			for (int sg = 0; sg < segs; ++sg) {
				const float L = 1.6f + rnd() * 0.8f, w = juce::jmax(0.4f, 1.0f - 0.12f * sg);
				dab(g, px + std::cos(ang) * L * 0.5f, py + std::sin(ang) * L * 0.5f, L, ang, w, juce::Colour(rnd() < 0.5f ? 0xff6a5a48 : 0xff4f4236).withAlpha(0.9f));
				px += std::cos(ang) * L; py += std::sin(ang) * L;
				ang += side * (rnd() * 0.25f) - side * 0.12f;
				if (sg == 2) { // a twig splitting off
					float tx2 = px, ty2 = py, ta = ang - side * 0.9f;
					for (int tw = 0; tw < 3; ++tw) { dab(g, tx2 + std::cos(ta), ty2 + std::sin(ta), 1.5f, ta, 0.4f, juce::Colour(0xff55473a).withAlpha(0.85f)); tx2 += std::cos(ta) * 1.5f; ty2 += std::sin(ta) * 1.5f; ta += side * 0.15f; }
				}
			}
			for (int k = 0; k < 4; ++k) // a few leaves over the tips so the limbs sit inside the crown
				dab(g, px + (rnd() - 0.5f) * 3.0f, py + (rnd() - 0.5f) * 2.0f, 1.6f + rnd(), rnd() * 3.14f, 1.0f, pick(treeP, 6).withAlpha(0.85f));
		}
	}
	// the meadow: strokes of every green, then poppies, cornflowers and light
	static const juce::uint32 grassP[] = {0xff8fbc5c, 0xffa9cf72, 0xff74a84a, 0xffc4d98a, 0xff5f9a46, 0xffd8e29a, 0xff86b8a0};
	for (int i = 0; i < 2600; ++i) {
		const float x = X0 + rnd() * W, mt = meadowTop(x);
		const float y = mt + std::pow(rnd(), 0.8f) * (B - mt);
		const float depth = (y - mt) / (B - mt + 0.01f);
		dab(g, x, y, 1.0f + depth * 2.0f + rnd(), -1.2f + rnd() * 0.5f, 0.55f + depth * 0.6f + rnd() * 0.3f, pick(grassP, 7).withAlpha(0.85f));
	}
	static const juce::uint32 flowerP[] = {0xffe5503a, 0xffef7140, 0xffd23a46, 0xfff4a64a, 0xff8f6fc8, 0xff6f8fd8, 0xfffbf2d4, 0xfff0d44a};
	for (int i = 0; i < 520; ++i) {
		const float x = X0 + rnd() * W, mt = meadowTop(x);
		const float y = mt + 1.0f + rnd() * (B - mt - 1.0f);
		const float depth = (y - mt) / (B - mt + 0.01f);
		const int kind = rnd() < 0.55f ? int(rnd() * 3.99f) : 4 + int(rnd() * 3.99f); // mostly the reds and oranges
		dab(g, x, y, 0.7f + depth * 1.1f, rnd() * 3.14f, 0.7f + depth * 0.9f, juce::Colour(flowerP[kind]).withAlpha(0.92f));
	}
	// dappled light on the grass
	for (int i = 0; i < 90; ++i) {
		const float x = X0 + rnd() * W, mt = meadowTop(x), y = mt + rnd() * (B - mt);
		dab(g, x, y, 2.5f + rnd() * 3.0f, -0.4f + rnd() * 0.3f, 1.2f, juce::Colour(0xfffff2b8).withAlpha(0.35f));
	}
	// at the foot of each tree: shadow cast across the grass to the right, and a skirt of bushes and ferns
	for (const auto &cl : clumps) {
		const float cx = X0 + cl[0] * W, my = meadowTop(cx) + 1.5f;
		for (int k = 0; k < 26; ++k) // the shadow: cool, violet-green dabs lying along the ground
			dab(g, cx + 1.0f + rnd() * 9.0f, my + 0.5f + (rnd() - 0.5f) * 2.2f, 2.0f + rnd() * 3.0f, (rnd() - 0.5f) * 0.12f, 1.0f, juce::Colour(rnd() < 0.5f ? 0xff6f8f8a : 0xff7d7fa6).withAlpha(0.42f));
		for (int k = 0; k < 55; ++k) { // foliage round the base
			const float a = (rnd() - 0.5f) * 3.14f, d = rnd() * 4.5f;
			dab(g, cx + std::sin(a) * d * 1.6f, my - std::cos(a) * d * 0.5f - rnd() * 1.2f, 1.2f + rnd() * 1.6f, -1.3f + rnd() * 2.6f, 0.9f + rnd() * 0.5f, pick(treeP, 6).withAlpha(0.88f));
		}
		for (int k = 0; k < 10; ++k) dab(g, cx + (rnd() - 0.5f) * 8.0f, my - 1.2f - rnd() * 1.0f, 1.0f, rnd() * 3.14f, 0.7f, juce::Colour(rnd() < 0.5f ? 0xfff4d85a : 0xffe5503a).withAlpha(0.9f));
	}
	// small Lhasa Apsos at rest, painted as soft cream masses broken up with dabs
	const juce::Colour cream(0xfff2dfb4), shade(0xff8f7348);
	auto dogAt = [&](float x, float yoff, float sc, int pose, bool flip) {
		inkDog(g, x, B - yoff + 0.35f * sc, sc, pose, flip, shade);
		inkDog(g, x, B - yoff, sc, pose, flip, cream);
		for (int k = 0; k < 14; ++k) // break the edges with strokes of coat and grass
			dab(g, x + (rnd() - 0.5f) * 7.0f * sc, B - yoff - rnd() * 3.4f * sc, 0.8f + rnd() * 1.2f, rnd() * 3.14f, 0.6f, (rnd() < 0.6f ? cream : shade).withAlpha(0.7f));
		for (int k = 0; k < 7; ++k)
			dab(g, x + (rnd() - 0.5f) * 6.0f * sc, B - yoff + 0.1f * sc, 1.2f + rnd(), -1.2f + rnd() * 0.5f, 0.55f, pick(grassP, 7).withAlpha(0.95f));
	};
	dogAt(X0 + 70.0f, 5.5f, 1.6f, 0, false);
	dogAt(X0 + 117.0f, 5.0f, 1.35f, 1, true);
	dogAt(X0 + 96.0f, 3.5f, 1.3f, 2, false);
}

} // namespace ghibli
