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
	// trees, in three depths, none in a row: a hazy, cool canopy far back that closes over the whole top of the page; a middle
	// wood of trees of every size, spacing and lean; and a few big dark crowns close by, lit warm on top. Air between them: the
	// farther, the paler and bluer.
	static const juce::uint32 farP[] = {0xff7fa3b4, 0xff8fb7a0, 0xff6f9ba8, 0xffa3c49a, 0xff9a95c8, 0xff86b0c0}; // blue, violet and green haze
	static const juce::uint32 treeP[] = {0xff4c8f4a, 0xff63a83f, 0xff86bb4f, 0xff3d7a4f, 0xffa6c95a, 0xff4f88a8};
	static const juce::uint32 nearP[] = {0xff3c6447, 0xff4a7352, 0xff2f5640, 0xff5a8456, 0xff456b5e};
	static const juce::uint32 sunP[] = {0xfff0d86a, 0xffd9e070, 0xfff5c862, 0xffe9e28a}; // gold and lemon where the sun lands
	struct Tree { float x, y, rad; };
	std::vector<Tree> standing; // the middle and near trees: they get shadows and undergrowth at their feet
	auto crown = [&](float cx, float cy, float rad, const juce::uint32 *pal, int n, float alpha, float sunny, int dabs, float dabScale) {
		const float lean = (rnd() - 0.5f) * 0.5f, squash = 0.65f + rnd() * 0.35f, wide = 1.05f + rnd() * 0.45f;
		const int lobes = 2 + int(rnd() * 3.0f); // a crown is several clumps, not one ball
		for (int lb = 0; lb < lobes; ++lb) {
			const float lx = cx + (rnd() - 0.5f) * rad * 1.1f + lean * rad * 0.6f, ly = cy + (rnd() - 0.6f) * rad * 0.6f, lr = rad * (0.55f + rnd() * 0.45f);
			for (int k = 0; k < dabs / lobes; ++k) {
				const float a = rnd() * 6.2832f, d = std::sqrt(rnd()) * lr;
				const float x = lx + std::cos(a) * d * wide, y = ly + std::sin(a) * d * squash;
				if (y > meadowTop(x) - 1.0f) continue;
				const bool lit = (y < ly - lr * 0.25f) && rnd() < sunny;
				const bool violet = !lit && y > ly + lr * 0.2f && rnd() < 0.14f; // the shade under a crown is violet, not grey
				dab(g, x, y, (1.6f + rnd() * 2.2f) * dabScale, -0.9f + rnd() * 1.8f + (rnd() < 0.5f ? 1.57f : 0.0f), (1.0f + rnd() * 0.8f) * dabScale,
				    (lit ? pick(sunP, 4) : violet ? juce::Colour(rnd() < 0.5f ? 0xff7d6fb0 : 0xff6a7fb8) : pick(pal, n)).withAlpha(alpha));
			}
		}
	};
	auto trunk = [&](float cx, float cy, float rad, float scale, float lift = 0.0f) {
		const float tilt = (rnd() - 0.5f) * 0.25f, base = meadowTop(cx) + 1.0f - lift;
		for (float yy = cy + rad * 0.3f; yy < base; yy += 2.0f * scale)
			for (int t = -1; t <= 1; ++t)
				dab(g, cx + t * 0.6f * scale + (yy - cy) * tilt + (rnd() - 0.5f) * 0.4f, yy, 2.8f * scale, 1.57f + tilt + (rnd() - 0.5f) * 0.1f, 1.0f * scale, juce::Colour(t < 0 ? 0xff8a7a62 : t > 0 ? 0xff55473a : 0xff6a5a48).withAlpha(0.85f));
		for (int b = 0; b < 4; ++b) { // limbs into the crown
			const float side = (b % 2) ? 1.0f : -1.0f;
			float px = cx + (cy + rad * 0.5f - cy) * tilt, py = cy + rad * (0.35f + rnd() * 0.4f), ang = -1.57f + side * (0.6f + rnd() * 0.6f);
			for (int sg = 0; sg < 4; ++sg) {
				const float L = (1.5f + rnd() * 0.8f) * scale;
				dab(g, px + std::cos(ang) * L * 0.5f, py + std::sin(ang) * L * 0.5f, L, ang, juce::jmax(0.35f, (1.0f - 0.15f * sg) * scale), juce::Colour(rnd() < 0.5f ? 0xff6a5a48 : 0xff4f4236).withAlpha(0.88f));
				px += std::cos(ang) * L; py += std::sin(ang) * L;
				ang += side * (rnd() * 0.3f - 0.12f);
			}
		}
	};
	{ // the underpainting: the whole wood, from the top edge down to the meadow, laid in solid green first, so no gap between the
		// leaves ever opens onto bare page: hazy blue-green up top, deeper green at its foot
		juce::Path wood;
		wood.startNewSubPath(X0 - 1.0f, Y0 - 1.0f);
		wood.lineTo(X0 + W + 1.0f, Y0 - 1.0f);
		for (float x = X0 + W + 1.0f; x >= X0 - 1.0f; x -= 1.0f)
			wood.lineTo(x, meadowTop(x) + 0.5f);
		wood.closeSubPath();
		juce::ColourGradient deep(juce::Colour(0xff86a8b2), 0, Y0, juce::Colour(0xff4a7f52), 0, B - 24.0f, false);
		deep.addColour(0.5, juce::Colour(0xff6c9c6a));
		g.setGradientFill(deep);
		g.fillPath(wood);
	}
	// far: a canopy right across the top, the page's upper edge always under leaves
	for (float x = X0 - 6.0f; x < X0 + W + 6.0f; x += 7.0f + rnd() * 9.0f)
		crown(x, Y0 + 2.0f + rnd() * 9.0f, 11.0f + rnd() * 8.0f, farP, 6, 0.7f, 0.12f, 300, 1.0f);
	static const juce::uint32 deepP[] = {0xff4f8f5a, 0xff66a35a, 0xff3f7a58, 0xff7fb35e, 0xff5a8f8a, 0xff4a7f4c}; // the wood's depths: greener than the far haze
	for (float x = X0 - 6.0f; x < X0 + W + 6.0f; x += 6.0f + rnd() * 7.0f) // a second, lower row of crowns behind the wood
		crown(x, Y0 + 13.0f + rnd() * 10.0f, 9.0f + rnd() * 7.0f, deepP, 6, 0.72f, 0.1f, 260, 1.0f);
	for (int i = 0; i < 4800; ++i) { // and every gap filled with leaves, thinning lower down, so no sky shows behind the trees
		const float x = X0 + rnd() * W, y = Y0 - 1.0f + std::pow(rnd(), 1.3f) * 36.0f;
		if (y > meadowTop(x) - 1.0f) continue;
		dab(g, x, y, 2.0f + rnd() * 2.5f, rnd() * 3.14f, 1.2f + rnd() * 0.8f, (y < Y0 + 14.0f ? pick(farP, 6) : pick(deepP, 6)).withAlpha(0.62f));
	}
	for (int i = 0; i < 1600; ++i) { // undergrowth: a low, dense band of bushes and shade along the foot of the wood
		const float x = X0 + rnd() * W, mt = meadowTop(x), y = mt - 1.0f - std::pow(rnd(), 0.7f) * 9.0f;
		dab(g, x, y, 1.6f + rnd() * 2.0f, rnd() * 3.14f, 1.0f + rnd() * 0.8f, juce::Colour(rnd() < 0.3f ? 0xff4d6f58 : deepP[int(rnd() * 5.99f)]).withAlpha(0.75f));
	}
	// middle: an uneven wood
	{ // groves and clearings, not a row: trees bunch up, then leave a gap; some stand further back, smaller and bluer, their feet
		// higher up the slope
		std::vector<juce::Point<float>> mid;
		for (float x = X0 - 4.0f; x < X0 + W + 4.0f;) {
			mid.push_back({x, rnd()});
			x += rnd() < 0.35f ? 18.0f + rnd() * 22.0f : 3.0f + rnd() * 9.0f;
		}
		for (const auto &m : mid) if (m.y < 0.4f) { // the far ones first
			const float rad = 6.0f + rnd() * 5.0f, cy = Y0 + 12.0f + rnd() * 9.0f, x = m.x + (rnd() - 0.5f) * 4.0f;
			trunk(x, cy, rad, 0.55f, 3.0f + rnd() * 3.0f);
			crown(x, cy, rad, deepP, 6, 0.8f, 0.25f, 300, 0.85f);
		}
		for (const auto &m : mid) if (m.y >= 0.4f) {
			const float rad = 9.0f + rnd() * 12.0f, cy = Y0 + 5.0f + rnd() * 18.0f, x = m.x + (rnd() - 0.5f) * 4.0f;
			trunk(x, cy, rad, 0.7f + rnd() * 0.25f, rnd() * 2.0f);
			crown(x, cy, rad, treeP, 6, 0.82f, 0.35f, 520, 1.0f);
			standing.push_back({x, cy, rad});
		}
	}
	// near: a few big dark crowns, placed at random, lit warm on top
	for (int i = 0; i < 5; ++i) {
		const float x = X0 + (0.05f + 0.9f * rnd()) * W, rad = 17.0f + rnd() * 9.0f, cy = Y0 + 13.0f + rnd() * 9.0f;
		trunk(x, cy, rad, 1.25f);
		crown(x, cy, rad, nearP, 5, 0.9f, 0.4f, 760, 1.3f);
		standing.push_back({x, cy, rad});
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
	for (const auto &tr : standing) {
		const float cx = tr.x, my = meadowTop(cx) + 1.5f;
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

// The foreground, drawn over the scene's wash so it stands forward: two great trees cut off by the page's edges, and tall grass.
// FAUXNET, after Monet's water-lily pond with the Japanese footbridge (1899, public domain): dense olive and blue-violet foliage, a
// weeping willow at the left, the green arched footbridge with its railings across the picture, reeds under it, and the pond below:
// a mauve band of reflection, lily pads and pink and white blossoms. All in short broken strokes.
inline void monet(juce::Graphics &g, juce::Rectangle<float> r)
{
	juce::Graphics::ScopedSaveState ss(g);
	g.reduceClipRegion(r.toNearestInt());
	const float X0 = r.getX(), Y0 = r.getY(), W = r.getWidth(), H = r.getHeight();
	unsigned seed = 1899u;
	auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return float((seed >> 8) & 0xffff) / 65535.0f; };
	auto pick = [&](const juce::uint32 *pal, int n) { return juce::Colour(pal[int(rnd() * (float(n) - 0.01f))]); };
	// the ground colour: deep olive, a little lighter toward the middle
	juce::ColourGradient base(juce::Colour(0xff3d4a2c), X0, Y0, juce::Colour(0xff55603a), X0 + W, Y0 + H * 0.5f, false);
	g.setGradientFill(base);
	g.fillRect(r);
	static const juce::uint32 leaf[] = {0xff4f5b32, 0xff6c7a3c, 0xff8a9447, 0xff3f4d36, 0xff5d6f53, 0xff9aa25a, 0xff6b6f8f, 0xff7e7aa0,
	                                    0xff4f8a7a, 0xff6fb3a8, 0xff8f6f9e, 0xff9e7a5a, 0xff3e5f6f, 0xff7aa05a}; // olive, moss, violet, turquoise, rust, deep blue
	static const juce::uint32 lit[] = {0xffeee08a, 0xfff3c96b, 0xffe9a86b, 0xffd8e08a, 0xfff6efc0, 0xffb7a6d8, 0xffe3a6b8}; // gold, orange, cream, lavender, rose
	const float bridgeY = Y0 + H * 0.7f, pondY = Y0 + H * 0.76f; // the bridge in the open band between the switch row and the keys
	// foliage behind the bridge: thousands of short strokes, darker low and to the right, sun-touched patches higher up
	for (int i = 0; i < 4200; ++i) {
		const float x = X0 + rnd() * W, y = Y0 + rnd() * (pondY - Y0);
		const bool sun = rnd() < (x > X0 + W * 0.45f ? 0.34f : 0.16f) && y < Y0 + H * 0.6f; // more light to the upper right
		const juce::Colour c = sun ? pick(lit, 7) : pick(leaf, 14);
		const float len = 1.6f + rnd() * 3.4f, ang = rnd() * 3.14f, wid = 0.8f + rnd() * 1.1f;
		dab(g, x, y, len, ang, wid, c.withAlpha(0.65f)); // loose, fat strokes in many directions
		if (rnd() < 0.35f) // impasto: a thin bright ridge on the stroke where the light catches the paint
			dab(g, x - 0.25f, y - 0.25f, len * 0.7f, ang, wid * 0.3f, c.brighter(0.6f).withAlpha(0.55f));
	}
	{ // the light: a warm glow falling from the upper right
		juce::ColourGradient sunG(juce::Colour(0x55ffd77a), X0 + W * 0.78f, Y0 - H * 0.1f, juce::Colour(0x00ffd77a), X0 + W * 0.3f, Y0 + H * 0.8f, true);
		g.setGradientFill(sunG);
		g.fillRect(r);
	}
	// the willow at the left: long drooping yellow-green strokes
	for (int i = 0; i < 900; ++i) {
		const float x = X0 + rnd() * W * 0.24f, y = Y0 + rnd() * H * 0.62f;
		dab(g, x, y, 3.0f + rnd() * 5.0f, 1.45f + (rnd() - 0.5f) * 0.25f, 0.35f + rnd() * 0.3f,
		    (rnd() < 0.5f ? pick(lit, 4) : juce::Colour(0xff6e8a3c)).withAlpha(0.75f));
	}
	// the pond: a mauve band of reflection under the bridge, then broken horizontal strokes of water
	static const juce::uint32 water[] = {0xff8f8aa8, 0xff7e8a8f, 0xff9aa0a8, 0xff6f7d6a, 0xffa799b0, 0xff8a9a7a};
	for (int i = 0; i < 2600; ++i) {
		const float x = X0 + rnd() * W, y = pondY + rnd() * (Y0 + H - pondY);
		const bool band = y < pondY + 4.0f;
		dab(g, x, y, 2.0f + rnd() * 4.0f, (rnd() - 0.5f) * 0.12f, 0.4f + rnd() * 0.4f,
		    (band ? juce::Colour(rnd() < 0.6f ? 0xffa0788f : 0xff8f6f86) : pick(water, 6)).withAlpha(0.8f));
	}
	// lily pads and blossoms on the water
	for (int i = 0; i < 260; ++i) {
		const float x = X0 + rnd() * W, y = pondY + 3.5f + rnd() * (Y0 + H - pondY - 3.5f);
		const float s = 0.9f + rnd() * 1.4f;
		g.setColour(juce::Colour(rnd() < 0.5f ? 0xff6f8a48 : 0xff8a9a52).withAlpha(0.85f));
		g.fillEllipse(x - s, y - s * 0.35f, 2 * s, 0.7f * s);
		if (rnd() < 0.3f) {
			g.setColour(juce::Colour(rnd() < 0.6f ? 0xffe8b8c4 : 0xfff2ece0).withAlpha(0.95f));
			g.fillEllipse(x - 0.45f, y - 0.4f, 0.9f, 0.6f);
		}
	}
	// reeds under the bridge
	for (int i = 0; i < 300; ++i) {
		const float x = X0 + W * 0.28f + rnd() * W * 0.6f, y = bridgeY + 2.0f + rnd() * (pondY - bridgeY);
		dab(g, x, y, 1.5f + rnd() * 2.5f, 1.2f + (rnd() - 0.5f) * 0.8f, 0.3f, juce::Colour(rnd() < 0.5f ? 0xff9fa45e : 0xff7d8a4a).withAlpha(0.8f));
	}
	// the footbridge: a shallow arch from the willow to the right edge, a deck, two rails and posts, in greyish green
	// the bridge spans about half the picture, from the willow toward the right, as in the painting
	auto arch = [&](float t, float lift) { const float x = X0 + W * (0.2f + 0.5f * t); return juce::Point<float>(x, bridgeY - lift - 4.0f * std::sin(3.14159f * t)); };
	const juce::Colour deck(0xff7f9a78), rail(0xffcfdcc8), shade(0xff2f3f2c); // lighter, so the bridge reads through the wash
	juce::Path deckP, rail1, rail2;
	for (int k = 0; k <= 60; ++k) {
		const float t = float(k) / 60.0f;
		const auto d = arch(t, 0.0f), a = arch(t, 3.4f), b = arch(t, 6.4f);
		if (k == 0) { deckP.startNewSubPath(d); rail1.startNewSubPath(a); rail2.startNewSubPath(b); }
		else { deckP.lineTo(d); rail1.lineTo(a); rail2.lineTo(b); }
	}
	g.setColour(shade.withAlpha(0.8f));
	g.strokePath(deckP, juce::PathStrokeType(2.6f));
	g.setColour(deck);
	g.strokePath(deckP, juce::PathStrokeType(1.7f));
	g.setColour(rail);
	g.strokePath(rail1, juce::PathStrokeType(0.75f));
	g.strokePath(rail2, juce::PathStrokeType(0.85f));
	for (int k = 0; k <= 10; ++k) {
		const float t = float(k) / 10.0f;
		const auto d = arch(t, 0.0f), b = arch(t, 6.4f);
		g.drawLine(d.x, d.y, b.x, b.y, k % 4 == 0 ? 0.75f : 0.4f);
	}
}

inline void foreground(juce::Graphics &g, juce::Rectangle<float> r)
{
	const float W = r.getWidth(), X0 = r.getX(), Y0 = r.getY(), B = r.getBottom();
	juce::Graphics::ScopedSaveState ss(g);
	g.reduceClipRegion(r.toNearestInt());
	unsigned seed = 1899u;
	auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return float((seed >> 8) & 0xffff) / 65535.0f; };
	static const juce::uint32 nearP[] = {0xff3c6447, 0xff4a7352, 0xff2f5640, 0xff5a8456, 0xff456b5e};
	// the foreground: two great trees right in front, cut off by the page's edges (dark bark lit on one side, boughs overhanging
	// the top corners), and tall grass along the bottom edge, so the eye looks past them into the meadow
	auto bigTree = [&](float tx, float lean, float side) {
		const float tw = 3.6f;
		for (float yy = Y0 - 2.0f; yy < B + 2.0f; yy += 1.1f) {
			const float x = tx + (yy - Y0) * lean;
			for (int t = 0; t < 9; ++t) {
				const float f = float(t) / 8.0f; // across the trunk: lit edge, bark, shadow
				const bool litSide = side > 0 ? f < 0.25f : f > 0.75f;
				const juce::Colour c = litSide ? juce::Colour(rnd() < 0.5f ? 0xff8b7860 : 0xff9c8a6c) : juce::Colour(rnd() < 0.5f ? 0xff3e3229 : rnd() < 0.5f ? 0xff4d3f32 : 0xff2f2620);
				dab(g, x - tw * 0.5f + f * tw + (rnd() - 0.5f) * 0.4f, yy, 1.6f + rnd() * 1.4f, 1.57f + (rnd() - 0.5f) * 0.3f, 1.1f, c.withAlpha(0.95f));
			}
		}
		for (int b = 0; b < 2; ++b) { // boughs reaching inward over the corner, heavy with leaves
			float px = tx, py = Y0 + 4.0f + b * 6.0f, ang = side > 0 ? -0.35f - rnd() * 0.3f : 3.14f + 0.35f + rnd() * 0.3f;
			for (int sg = 0; sg < 4; ++sg) {
				const float L = 2.6f;
				dab(g, px + std::cos(ang) * L * 0.5f, py + std::sin(ang) * L * 0.5f, L, ang, juce::jmax(0.6f, 2.2f - 0.25f * sg), juce::Colour(0xff3a2f26).withAlpha(0.92f));
				px += std::cos(ang) * L; py += std::sin(ang) * L;
				ang += (side > 0 ? 1.0f : -1.0f) * (rnd() * 0.2f - 0.05f);
			}
			for (int k = 0; k < 260; ++k) {
				const float a = rnd() * 6.2832f, d = std::sqrt(rnd()) * 6.0f;
				dab(g, px - std::cos(ang) * 6.0f + std::cos(a) * d * 1.4f, py + std::sin(a) * d * 0.7f, 2.4f + rnd() * 2.6f, rnd() * 3.14f, 1.5f + rnd() * 1.0f,
				    juce::Colour(rnd() < 0.15f ? 0xffd9d47e : nearP[int(rnd() * 4.99f)]).withAlpha(0.93f));
			}
		}
	};
	(void)bigTree; // (the near trees were taken out: only the grass is in front)
	for (int i = 0; i < 420; ++i) { // tall grass, close up, along the bottom
		const float x = X0 + rnd() * W, y = B + 0.5f - rnd() * 2.5f;
		dab(g, x, y - 0.9f, 1.0f + rnd() * 1.3f, -1.57f + (rnd() - 0.5f) * 0.7f, 0.7f + rnd() * 0.5f, juce::Colour(rnd() < 0.5f ? 0xff4f7a3e : rnd() < 0.5f ? 0xff6a9448 : 0xff3c6233).withAlpha(0.6f));
	}
}

} // namespace ghibli
