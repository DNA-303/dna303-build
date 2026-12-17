#pragma once

// A tiny animal hiding in the bottom-right corner, by the window's resize handle: one for each skin, chosen
// for its colours (a black cat, an orange fox, a blue night owl, a cream Lhasa Apso, a cobalt whale, an acid
// green frog, a pink bunny, a red-and-white koi, a yellow duckling and a painted Lhasa). Drawn in pixels.
#include "GhibliArt.h"
#include <juce_graphics/juce_graphics.h>
#include <cmath>

namespace critter {

inline void ell(juce::Graphics &g, float x, float y, float w, float h, juce::Colour c) { g.setColour(c); g.fillEllipse(x, y, w, h); }
inline void tri(juce::Graphics &g, float x1, float y1, float x2, float y2, float x3, float y3, juce::Colour c)
{
	juce::Path p; p.addTriangle(x1, y1, x2, y2, x3, y3); g.setColour(c); g.fillPath(p);
}

// kind 0..9. (cx, base) = bottom centre of the animal, u = pixels per unit (the animal is about 10 x 8 units).
inline void draw(juce::Graphics &g, int kind, float cx, float base, float u)
{
	auto X = [&](float v) { return cx + v * u; };
	auto Y = [&](float v) { return base - v * u; };
	const juce::Colour eye(0xff101010), white(0xffffffff);
	switch (kind) {
	case 0: { // a black cat with amber eyes, sitting, tail curled round
		const juce::Colour fur(0xff1c1c20), rim(0xff6a6a74);
		g.setColour(rim); g.drawEllipse(X(-3.6f), Y(5.1f), 7.2f * u, 5.2f * u, 0.8f);
		ell(g, X(-3.5f), Y(5.0f), 7.0f * u, 5.0f * u, fur);
		tri(g, X(-2.6f), Y(8.6f), X(-3.2f), Y(11.0f), X(-0.8f), Y(9.2f), fur);  // ears
		tri(g, X(2.6f), Y(8.6f), X(3.2f), Y(11.0f), X(0.8f), Y(9.2f), fur);
		ell(g, X(-2.9f), Y(8.9f), 5.8f * u, 4.4f * u, fur);                      // head
		ell(g, X(-1.9f), Y(6.9f), 1.3f * u, 1.5f * u, juce::Colour(0xffffb020));
		ell(g, X(0.6f), Y(6.9f), 1.3f * u, 1.5f * u, juce::Colour(0xffffb020));
		ell(g, X(-1.6f), Y(6.8f), 0.45f * u, 1.1f * u, eye); ell(g, X(0.9f), Y(6.8f), 0.45f * u, 1.1f * u, eye);
		juce::Path tail; tail.addCentredArc(X(3.6f), Y(2.2f), 2.2f * u, 2.2f * u, 0.0f, 0.2f, 3.0f, true);
		g.setColour(fur); g.strokePath(tail, juce::PathStrokeType(1.1f * u));
		break; }
	case 1: { // an orange fox with a white-tipped brush
		const juce::Colour fur(0xffe8782a);
		ell(g, X(-3.4f), Y(4.6f), 6.8f * u, 4.6f * u, fur);
		juce::Path tail; tail.startNewSubPath(X(3.0f), Y(2.4f)); tail.quadraticTo(X(6.4f), Y(1.0f), X(5.6f), Y(5.6f)); tail.quadraticTo(X(4.4f), Y(3.8f), X(2.6f), Y(3.6f)); tail.closeSubPath();
		g.setColour(fur); g.fillPath(tail);
		ell(g, X(5.0f), Y(5.8f), 1.6f * u, 1.6f * u, white);
		tri(g, X(-2.8f), Y(8.2f), X(-3.2f), Y(10.8f), X(-0.9f), Y(8.9f), fur);
		tri(g, X(2.4f), Y(8.2f), X(2.9f), Y(10.8f), X(0.6f), Y(8.9f), fur);
		ell(g, X(-3.0f), Y(8.6f), 6.0f * u, 4.0f * u, fur);
		tri(g, X(-2.6f), Y(6.6f), X(2.6f), Y(6.6f), X(0.0f), Y(4.2f), white);                 // pale cheeks
		ell(g, X(-0.4f), Y(5.4f), 0.9f * u, 0.7f * u, eye);                                    // nose
		ell(g, X(-1.7f), Y(7.2f), 0.6f * u, 0.6f * u, eye); ell(g, X(1.1f), Y(7.2f), 0.6f * u, 0.6f * u, eye);
		break; }
	case 2: { // a blue night owl, amber eyes
		const juce::Colour fur(0xff4a63a8), belly(0xffb9c6e6);
		ell(g, X(-3.2f), Y(8.2f), 6.4f * u, 8.2f * u, fur);
		ell(g, X(-2.0f), Y(5.6f), 4.0f * u, 5.0f * u, belly);
		tri(g, X(-3.2f), Y(7.6f), X(-3.4f), Y(9.6f), X(-1.4f), Y(8.0f), fur);
		tri(g, X(3.2f), Y(7.6f), X(3.4f), Y(9.6f), X(1.4f), Y(8.0f), fur);
		for (int e = 0; e < 2; ++e) {
			const float ex = e ? 0.2f : -2.4f;
			ell(g, X(ex), Y(7.4f), 2.2f * u, 2.2f * u, juce::Colour(0xfffff0c0));
			ell(g, X(ex + 0.5f), Y(6.9f), 1.2f * u, 1.2f * u, juce::Colour(0xffffa818));
			ell(g, X(ex + 0.8f), Y(6.6f), 0.55f * u, 0.55f * u, eye);
		}
		tri(g, X(-0.5f), Y(5.6f), X(0.5f), Y(5.6f), X(0.0f), Y(4.6f), juce::Colour(0xffe9a030));
		break; }
	case 3: { // a cream Lhasa Apso
		const float s = u * 1.25f;
		const juce::Colour cream(0xffe6c795), creamShade(0xffc9a56e), grey(0xffc4bfb6), greyDark(0xff8a857d), pale(0xffeeebe4), dark(0xff17141a);
		auto XX = [&](float v) { return cx - 4.0f * s + v * s; };
		auto YY = [&](float v) { return base - (6.0f - v) * s; };
		g.setColour(cream); g.fillEllipse(XX(0.0f), YY(2.6f), 4.6f * s, 3.4f * s);
		g.setColour(greyDark); g.fillEllipse(XX(2.0f), YY(0.7f), 1.7f * s, 3.4f * s); g.fillEllipse(XX(6.3f), YY(0.9f), 1.5f * s, 3.2f * s);
		g.setColour(grey); g.fillEllipse(XX(2.7f), YY(0.4f), 4.2f * s, 3.6f * s);
		g.setColour(pale); g.fillEllipse(XX(3.0f), YY(2.4f), 3.6f * s, 3.1f * s);
		g.setColour(greyDark);
		for (int i = 0; i < 9; ++i) g.drawLine(XX(3.2f + 0.42f * float(i)), YY(0.9f), XX(3.2f + 0.42f * float(i)), YY(2.4f), 0.8f);
		g.setColour(dark);
		g.fillEllipse(XX(3.7f), YY(1.9f), 0.55f * s, 0.5f * s); g.fillEllipse(XX(5.55f), YY(1.9f), 0.55f * s, 0.5f * s);
		g.fillEllipse(XX(4.35f), YY(2.55f), 1.35f * s, 1.0f * s);
		break; }
	case 4: { // a cobalt whale with a spout
		const juce::Colour body(0xff3d7fe0), belly(0xffcfe3ff);
		ell(g, X(-4.6f), Y(5.0f), 9.0f * u, 5.0f * u, body);
		ell(g, X(-3.6f), Y(2.6f), 7.0f * u, 2.6f * u, belly);
		tri(g, X(3.6f), Y(2.5f), X(6.2f), Y(5.2f), X(5.2f), Y(1.4f), body);      // tail
		tri(g, X(3.6f), Y(2.5f), X(6.2f), Y(0.4f), X(5.2f), Y(2.6f), body);
		ell(g, X(-3.2f), Y(3.4f), 0.6f * u, 0.6f * u, eye);
		g.setColour(juce::Colour(0xffbfe3ff)); g.drawLine(X(-2.0f), Y(5.0f), X(-2.0f), Y(7.2f), 1.1f);
		g.drawLine(X(-2.0f), Y(7.2f), X(-3.0f), Y(6.2f), 1.0f); g.drawLine(X(-2.0f), Y(7.2f), X(-1.0f), Y(6.2f), 1.0f);
		break; }
	case 5: { // an acid-green frog
		const juce::Colour skin(0xff6fe02a);
		ell(g, X(-4.0f), Y(5.2f), 8.0f * u, 5.2f * u, skin);
		ell(g, X(-3.8f), Y(6.8f), 3.0f * u, 3.0f * u, skin); ell(g, X(0.8f), Y(6.8f), 3.0f * u, 3.0f * u, skin);
		ell(g, X(-3.3f), Y(6.5f), 2.0f * u, 2.0f * u, white); ell(g, X(1.3f), Y(6.5f), 2.0f * u, 2.0f * u, white);
		ell(g, X(-2.7f), Y(6.1f), 0.9f * u, 1.1f * u, eye); ell(g, X(1.9f), Y(6.1f), 0.9f * u, 1.1f * u, eye);
		g.setColour(juce::Colour(0xff1b5a10));
		juce::Path m; m.addCentredArc(cx, base - 2.6f * u, 2.6f * u, 1.1f * u, 0.0f, 1.9f, 4.4f, true); g.strokePath(m, juce::PathStrokeType(0.7f));
		break; }
	case 6: { // a pink bunny
		const juce::Colour fur(0xfff7c6d8), inner(0xffe98fb0);
		ell(g, X(-3.4f), Y(5.0f), 6.8f * u, 5.0f * u, fur);
		ell(g, X(-1.9f), Y(12.2f), 1.7f * u, 5.0f * u, fur); ell(g, X(0.4f), Y(12.2f), 1.7f * u, 5.0f * u, fur);
		ell(g, X(-1.5f), Y(11.4f), 0.8f * u, 3.4f * u, inner); ell(g, X(0.8f), Y(11.4f), 0.8f * u, 3.4f * u, inner);
		ell(g, X(-2.6f), Y(8.4f), 5.2f * u, 4.4f * u, fur);
		ell(g, X(-1.5f), Y(6.9f), 0.6f * u, 0.7f * u, eye); ell(g, X(0.9f), Y(6.9f), 0.6f * u, 0.7f * u, eye);
		ell(g, X(-0.4f), Y(5.9f), 0.9f * u, 0.7f * u, inner);
		ell(g, X(2.8f), Y(3.4f), 2.0f * u, 2.0f * u, white);
		break; }
	case 7: { // a red-and-white koi
		const juce::Colour red(0xffe63b2e);
		tri(g, X(3.4f), Y(2.6f), X(6.4f), Y(5.0f), X(6.0f), Y(2.4f), red);
		tri(g, X(3.4f), Y(2.6f), X(6.4f), Y(0.2f), X(6.0f), Y(2.7f), red);
		ell(g, X(-5.0f), Y(4.8f), 9.4f * u, 4.2f * u, white);
		ell(g, X(-2.6f), Y(4.5f), 4.2f * u, 3.6f * u, red);
		tri(g, X(-1.0f), Y(4.6f), X(1.2f), Y(4.6f), X(0.2f), Y(6.4f), red);
		ell(g, X(-4.2f), Y(3.8f), 0.6f * u, 0.6f * u, eye);
		break; }
	case 8: { // a yellow duckling
		const juce::Colour y(0xffffd21a);
		ell(g, X(-3.4f), Y(4.6f), 6.8f * u, 4.6f * u, y);
		ell(g, X(-3.8f), Y(8.0f), 4.4f * u, 4.4f * u, y);
		tri(g, X(-3.8f), Y(6.9f), X(-3.8f), Y(5.9f), X(-5.6f), Y(6.4f), juce::Colour(0xffff8c1a));
		ell(g, X(-2.6f), Y(7.7f), 0.6f * u, 0.6f * u, eye);
		g.setColour(juce::Colour(0xffe0aa00)); g.drawEllipse(X(-0.4f), Y(3.8f), 2.8f * u, 1.8f * u, 0.8f);
		break; }
	default: ghibli::dog(g, cx, base, u * 1.45f, 0, false); break;
	}
}

} // namespace critter
