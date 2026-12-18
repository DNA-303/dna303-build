#pragma once
// COBALT: deep under water, looking up. Dark navy below, the light of the surface far above: a rippling bright edge, shafts of light
// fanning down through the water, a faint net of caustics under the surface, drifting specks and a few rising bubbles. Drawn once into
// the static layer; the panel's light print stays readable over it.
#include <juce_graphics/juce_graphics.h>
#include <cmath>

namespace cobalt {
// A small cartoon scuba diver, an original silhouette: swimming left to right, tank on the back, fins behind, a glint on the mask and
// a trail of bubbles from the regulator. (cx, cy) is the middle of the body; s scales it (1 = about 10 mm long).
inline void diver(juce::Graphics &g, float cx, float cy, float s)
{
	const juce::Colour body(0xff07101f), rim(0xff9fd8ff);
	auto ell = [&](float x, float y, float w, float h) { juce::Path p; p.addEllipse(cx + (x - w * 0.5f) * s, cy + (y - h * 0.5f) * s, w * s, h * s); return p; };
	juce::Path all;
	all.addPath(ell(0.0f, 0.0f, 6.0f, 2.1f));            // the body
	all.addPath(ell(3.6f, -0.3f, 2.0f, 1.9f));           // the head
	juce::Path tank;
	tank.addRoundedRectangle(cx - 2.2f * s, cy - 2.0f * s, 3.6f * s, 1.1f * s, 0.5f * s); // the tank on the back
	all.addPath(tank);
	juce::Path legs; // two legs and fins trailing behind
	legs.startNewSubPath(cx - 2.6f * s, cy - 0.3f * s); legs.lineTo(cx - 4.6f * s, cy - 0.9f * s);
	legs.startNewSubPath(cx - 2.6f * s, cy + 0.4f * s); legs.lineTo(cx - 4.5f * s, cy + 0.9f * s);
	juce::Path legStroke; juce::PathStrokeType(0.75f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath(legStroke, legs);
	all.addPath(legStroke);
	juce::Path fins;
	fins.addTriangle(cx - 4.4f * s, cy - 1.3f * s, cx - 6.2f * s, cy - 1.8f * s, cx - 5.6f * s, cy - 0.5f * s);
	fins.addTriangle(cx - 4.3f * s, cy + 1.3f * s, cx - 6.1f * s, cy + 1.9f * s, cx - 5.5f * s, cy + 0.6f * s);
	all.addPath(fins);
	juce::Path arm; // an arm reaching forward
	arm.startNewSubPath(cx + 1.6f * s, cy + 0.5f * s); arm.lineTo(cx + 4.2f * s, cy + 1.3f * s);
	juce::Path armStroke; juce::PathStrokeType(0.6f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath(armStroke, arm);
	all.addPath(armStroke);
	g.setColour(rim.withAlpha(0.55f)); // a faint light edge, as if lit from the surface above
	g.strokePath(all, juce::PathStrokeType(0.35f * s));
	g.setColour(body);
	g.fillPath(all);
	g.setColour(rim.withAlpha(0.9f)); // the mask's glint
	g.fillEllipse(cx + 3.9f * s, cy - 0.75f * s, 0.9f * s, 0.6f * s);
	for (int i = 0; i < 4; ++i) { // bubbles rising from the regulator
		const float br = (0.25f + 0.12f * float(i)) * s;
		const float bx = cx + (3.9f + 0.4f * float(i % 2)) * s, by = cy - (1.6f + 1.3f * float(i)) * s;
		g.setColour(juce::Colour(0xffe8f8ff).withAlpha(0.7f));
		g.drawEllipse(bx - br, by - br, 2 * br, 2 * br, 0.12f * s);
	}
}

inline void scene(juce::Graphics &g, juce::Rectangle<float> r)
{
	juce::Graphics::ScopedSaveState keep(g);
	g.reduceClipRegion(r.toNearestInt());
	const float x0 = r.getX(), y0 = r.getY(), W = r.getWidth(), H = r.getHeight();
	unsigned seed = 4242u;
	auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return float((seed >> 8) & 0xffff) / 65535.0f; };

	// the water: brighter toward the surface, near black in the deep
	juce::ColourGradient water(juce::Colour(0xff1d5f8c), x0, y0, juce::Colour(0xff030916), x0, y0 + H, false);
	water.addColour(0.35, juce::Colour(0xff0d3358));
	water.addColour(0.7, juce::Colour(0xff061a33));
	g.setGradientFill(water);
	g.fillRect(r);

	// the surface glow: a wide soft light above the middle (the window of sky seen from below)
	juce::ColourGradient glow(juce::Colour(0x8a9fe4ff), x0 + W * 0.55f, y0 - H * 0.15f, juce::Colour(0x009fe4ff), x0 + W * 0.55f, y0 + H * 0.75f, true);
	g.setGradientFill(glow);
	g.fillRect(r);

	// shafts of light, fanning down from the surface and fading with depth
	const float fx = x0 + W * 0.55f, fy = y0 - H * 1.6f; // where the rays would meet, high above
	for (int i = 0; i < 9; ++i) { // a few shafts only, soft
		const float top = x0 - W * 0.1f + rnd() * W * 1.2f;
		const float wTop = 1.5f + rnd() * 6.0f;
		const float bottomY = y0 + H * (0.55f + 0.45f * rnd());
		const float k = (bottomY - fy) / (y0 - fy);
		const float bx = fx + (top - fx) * k, bw = wTop * k;
		juce::Path ray;
		ray.startNewSubPath(top - wTop * 0.5f, y0);
		ray.lineTo(top + wTop * 0.5f, y0);
		ray.lineTo(bx + bw * 0.5f, bottomY);
		ray.lineTo(bx - bw * 0.5f, bottomY);
		ray.closeSubPath();
		const float a = 0.03f + 0.04f * rnd();
		juce::ColourGradient fade(juce::Colour(0xffbfeeff).withAlpha(a), top, y0, juce::Colour(0xffbfeeff).withAlpha(0.0f), bx, bottomY, false);
		g.setGradientFill(fade);
		g.fillPath(ray);
	}

	// caustics: a loose net of bright wavy lines just under the surface, fading downward
	for (int row = 0; row < 7; ++row) {
		const float yy = y0 + 1.0f + float(row) * 2.3f;
		const float alpha = 0.22f * (1.0f - float(row) / 7.0f);
		juce::Path net;
		float x = x0 - 4.0f;
		net.startNewSubPath(x, yy);
		while (x < x0 + W + 4.0f) {
			const float step = 3.0f + rnd() * 4.0f;
			net.quadraticTo(x + step * 0.5f, yy + (rnd() - 0.5f) * 2.6f, x + step, yy + (rnd() - 0.5f) * 1.2f);
			x += step;
		}
		g.setColour(juce::Colour(0xffd8f6ff).withAlpha(alpha));
		g.strokePath(net, juce::PathStrokeType(0.25f + 0.15f * (1.0f - float(row) / 7.0f)));
	}

	// the surface itself: a bright rippling edge at the very top
	{
		juce::Path surf;
		surf.startNewSubPath(x0, y0);
		for (float x = x0; x <= x0 + W + 2.0f; x += 1.5f)
			surf.lineTo(x, y0 + 0.9f + 0.55f * std::sin(x * 0.37f) + 0.35f * std::sin(x * 0.91f + 1.3f));
		surf.lineTo(x0 + W, y0);
		surf.closeSubPath();
		g.setColour(juce::Colour(0xffcff3ff).withAlpha(0.55f));
		g.fillPath(surf);
	}

	// marine snow: small pale specks, more of them deeper down
	for (int i = 0; i < 420; ++i) {
		const float px = x0 + rnd() * W, py = y0 + std::sqrt(rnd()) * H;
		const float sz = 0.12f + 0.28f * rnd();
		g.setColour(juce::Colour(0xffcfe7ff).withAlpha(0.08f + 0.22f * rnd()));
		g.fillEllipse(px, py, sz, sz);
	}

	// a few bubbles rising toward the light
	for (int i = 0; i < 34; ++i) {
		const float px = x0 + rnd() * W, py = y0 + H * (0.15f + 0.85f * rnd());
		const float rr = 0.25f + 0.7f * rnd() * rnd();
		g.setColour(juce::Colour(0xffe8f8ff).withAlpha(0.35f));
		g.drawEllipse(px - rr, py - rr, 2 * rr, 2 * rr, 0.12f);
		g.setColour(juce::Colour(0xffffffff).withAlpha(0.5f));
		g.fillEllipse(px - rr * 0.45f, py - rr * 0.6f, rr * 0.35f, rr * 0.35f);
	}

	// the deep: a darker floor of water at the bottom so the lower print sits on calm dark blue
	juce::ColourGradient deep(juce::Colour(0x00020611), x0, y0 + H * 0.55f, juce::Colour(0xcc020611), x0, y0 + H, false);
	g.setGradientFill(deep);
	g.fillRect(r);
}
} // namespace cobalt
