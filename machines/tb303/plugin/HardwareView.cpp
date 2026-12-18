#include "HardwareView.h"
#include "Fonts.h"
#include "PanelData.h"
#include "Skin.h"
#include "Japanese.h"
#include "BrandArt.h"
#include "../core/lfo_divisions.h"
#include "../core/randompattern.h"
#include "host/PixelUi.h"
#include "DnaMark.h"
#include "DnaArt.h"
#include "DrawerWave.h"
#include "Dna303Mark.h"
#include "GelArt.h"
#include "WaldoArt.h"
#include "GhibliArt.h"
#include "CritterArt.h"
#include "RealArt.h"
#include "RealKnobs.h"
#include "DnaLogo.h"
#include "Mono79Knobs.h"
#include "PhotoParts.h"
#include "JunoKnobs.h"
#include "Tr808Art.h"
#include "TB303Fonts.h" // the embedded art (FAUXNET's painting) rides with the fonts
#include "CobaltArt.h"
#include "PlexiArt.h"

#include <cmath>
#include <functional>
#include <map>
#include <tuple>
#include <string_view>
#include <utility>

using tb303::Machine;
using namespace panel;

namespace {
constexpr float kPi = juce::MathConstants<float>::pi;
const lemus::panel::Mono kMono = [](float size, int weight) { return fonts::mono(size, fonts::Weight(weight)); };
constexpr float kTipScale = 1.32f; // hover hints are drawn a third bigger

juce::Colour col(uint32_t argb) { return juce::Colour(argb); }

const Element &el(int i) { return elements[i]; }

int findElement(const char *id)
{
	for (int i = 0; i < kElementCount; ++i)
		if (std::strcmp(elements[i].id, id) == 0)
			return i;
	jassertfalse;
	return 0;
}

juce::Rectangle<float> boxOf(const Element &e) { return {e.x0, e.y0, e.x1 - e.x0, e.y1 - e.y0}; }
juce::Point<float> centreOf(const Element &e) { return {0.5f * (e.x0 + e.x1), 0.5f * (e.y0 + e.y1)}; }

// Panel legends. Helvetica's cap height is about 0.717 of the font height.
juce::Font legendFont(PFont f, float capH)
{
	switch (f) {
	case PFont::HelvBold:
		return juce::Font(juce::FontOptions("Helvetica Neue", capH / 0.717f, juce::Font::bold));
	case PFont::HelvRegular:
		return juce::Font(juce::FontOptions("Helvetica Neue", capH / 0.717f, juce::Font::plain));
	case PFont::TimesBold:
		return juce::Font(juce::FontOptions("Times New Roman", capH / 0.662f, juce::Font::bold));
	case PFont::TimesBoldItalic:
	case PFont::Segno:
		return juce::Font(juce::FontOptions("Times New Roman", capH / 0.662f, juce::Font::bold | juce::Font::italic));
	case PFont::HelvMedium:
	default:
		return juce::Font(juce::FontOptions("Helvetica Neue", capH / 0.717f, juce::Font::plain).withStyle("Medium"));
	}
}

// Draws text as glyph paths with its cap height centred in box, scaled horizontally to the
// measured width (within reason). '#' is drawn as the panel's raised, smaller sharp sign.
// A very faint glossy edge on a dark knob: one thin light arc just inside the rim, like the small
// highlight on the keys. It sits upper-right at rest and slides round, and brightens a little, as the
// knob is turned.
// SUB FINE with shift held moves in whole semitones. The knob spans +-1 semitone normally (so OFF it has the
// three stops -1, 0, +1) and +-18 semitones (36 steps) while SUB SYNC is on.
static float subFineSemitone(float v, bool synced)
{
	const float span = synced ? 36.0f : 2.0f;
	return juce::jlimit(0.0f, 1.0f, std::round((v - 0.5f) * span) / span + 0.5f);
}

static void drawKnobGloss(juce::Graphics &g, float cx, float cy, float r, float angle, float v, float width)
{
	if (lemus::pixel::flipped())
		return; // INVERT ALL SKINS: no highlights on the knobs
	const float centre = juce::degreesToRadians(52.0f) + angle * 0.45f;
	const float span = juce::degreesToRadians(34.0f);
	juce::Path arc;
	arc.addCentredArc(cx, cy, r * 0.86f, r * 0.86f, 0.0f, centre - span, centre + span, true);
	g.setColour(juce::Colour(skin::invertArt ? 0xff000000u : 0xffe6e6e6u).withAlpha((skin::invertArt ? 0.07f : 0.24f) + (skin::invertArt ? 0.10f : 0.26f) * juce::jlimit(0.0f, 1.0f, v)));
	g.strokePath(arc, juce::PathStrokeType(width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}


// The same picture with its colours inverted (alpha kept), for the inverted skin: white-on-clear
// artwork becomes black, the orange alien badge blue. Cached per source picture; UI thread only.
const juce::Image &skinned(const juce::Image &src, bool badge = false)
{
	if (!src.isValid() || (!skin::inverted && !badge)) // the badge is recoloured in the other skins
		return src;
	if (badge && (lemus::pixel::skinIndex() == 0 || lemus::pixel::skinIndex() == 10)) // DNA BLACK and DNA REAL keep the badge's own orange
		return src;
	// Light skin: colours inverted (alpha kept). Dark skins: only the orange (the alien badge) is
	// re-coloured to the skin's accent, keeping its lightness: the complement of the accent (opposite on the colour wheel), so the badge
	// and the knob dots pair up.
	// The key holds everything the result depends on (the accent, light or dark artwork, the MC-202 hue rule): with the accent alone, going
	// from an inverted skin back to one with the same accent handed back the stale, inverted copy (the logo stayed the wrong colour).
	static std::map<std::tuple<const void *, uint32_t, int>, juce::Image> cache;
	const auto key = std::make_tuple(static_cast<const void *>(src.getPixelData().get()), uint32_t(skin::kOrange), (skin::invertArt ? 1 : 0) | (skin::mc202 ? 2 : 0) | (badge ? 4 : 0) | (skin::inverted ? 8 : 0) | (lemus::pixel::skinIndex() == 13 ? 16 : 0) | (lemus::pixel::skinIndex() == 14 ? 32 : 0) | (lemus::pixel::skinIndex() == 15 ? 64 : 0) | (lemus::pixel::skinIndex() == 9 ? 128 : 0));
	auto it = cache.find(key);
	if (it != cache.end() && it->second.getWidth() == src.getWidth() && it->second.getHeight() == src.getHeight())
		return it->second;
	juce::Image out = src.convertedToFormat(juce::Image::ARGB).createCopy();
	const juce::Colour accent(skin::kOrange);
	float ah, as, ab;
	accent.getHSB(ah, as, ab);
	if (!skin::mc202) // MC-202: a cool accent, so the badge takes the accent's own hue
		ah = std::fmod(ah + 0.5f, 1.0f);
	const bool cotton = lemus::pixel::skinIndex() == 6; // COTTON CANDY: the alien's background is a dark blue
	if (cotton)
		ah = 0.63f;
	const bool juno = lemus::pixel::skinIndex() == 13; // POLY 82: the alien's background is the Juno's red
	if (juno) { ah = 0.012f; as = 0.82f; ab = 0.9f; }
	const bool fauxnet = lemus::pixel::skinIndex() == 9; // FAUXNET: a dark green badge, the painting's trees
	const bool slate = lemus::pixel::skinIndex() == 14 || lemus::pixel::skinIndex() == 15; // SILVERBOX: dark grey; PLEXI: black (a black and white sticker)
	const bool inkBlack = lemus::pixel::skinIndex() == 15;
	juce::Image::BitmapData bd(out, juce::Image::BitmapData::readWrite);
	for (int y = 0; y < bd.height; ++y)
		for (int x = 0; x < bd.width; ++x) {
			const auto c = bd.getPixelColour(x, y); // un-premultiplied
			const bool orangeArt = c.getSaturation() > 0.45f && c.getHue() > 0.03f && c.getHue() < 0.13f;
			if (orangeArt && inkBlack && y > bd.height * 0.7f) { // PLEXI: the "DNA-303" lettering under the square goes white, so it reads on its black strip
				bd.setPixelColour(x, y, juce::Colour::fromHSV(0.0f, 0.0f, juce::jmin(1.0f, c.getBrightness() * 1.05f), c.getFloatAlpha()));
			} else if (orangeArt && slate) {
				bd.setPixelColour(x, y, juce::Colour::fromHSV(0.6f, inkBlack ? 0.0f : 0.06f, c.getBrightness() * (inkBlack ? 0.06f : 0.3f), c.getFloatAlpha()));
			} else if (orangeArt) { // the badge: always the colour-wheel complement of the knob dots
				if (fauxnet)
					bd.setPixelColour(x, y, juce::Colour::fromHSV(0.37f, 0.62f, c.getBrightness() * 0.36f, c.getFloatAlpha()));
				else
					bd.setPixelColour(x, y, juce::Colour::fromHSV(ah, juce::jmax(as, 0.6f), c.getBrightness() * juce::jmax(ab, 0.9f) * (cotton ? 0.55f : 1.0f), c.getFloatAlpha()));
			} else if (skin::invertArt) {
				bd.setPixelColour(x, y, juce::Colour(juce::uint8(255 - c.getRed()), juce::uint8(255 - c.getGreen()),
				                                     juce::uint8(255 - c.getBlue()), c.getAlpha()));
			}
		}
	return cache[key] = out;
}

// COTTON CANDY: a copy of a white-on-clear picture painted pink (alpha kept, the picture's own lightness kept). Cached per source picture.
const juce::Image &pinkTinted(const juce::Image &src)
{
	if (!src.isValid())
		return src;
	static std::map<const void *, juce::Image> cache;
	const void *key = src.getPixelData().get();
	auto it = cache.find(key);
	if (it != cache.end() && it->second.getWidth() == src.getWidth() && it->second.getHeight() == src.getHeight())
		return it->second;
	juce::Image out = src.convertedToFormat(juce::Image::ARGB).createCopy();
	juce::Image::BitmapData bd(out, juce::Image::BitmapData::readWrite);
	for (int y = 0; y < bd.height; ++y)
		for (int x = 0; x < bd.width; ++x) {
			const auto c = bd.getPixelColour(x, y);
			const float l = c.getPerceivedBrightness();
			bd.setPixelColour(x, y, juce::Colour::fromFloatRGBA(juce::jlimit(0.0f, 1.0f, 0.55f + 0.45f * l), 0.30f + 0.55f * l * l, 0.55f + 0.30f * l, c.getFloatAlpha()));
		}
	return cache[key] = out;
}

// A drawer label in the skin's language.
inline juce::String tr(const juce::String &s) { return skin::japanese ? jp::translate(s) : s; }
// The drawer's own font: Helvetica, or the Japanese font in the NIHON skin.
inline juce::String uiFamily() { return skin::japanese ? jp::fontName() : juce::String("Helvetica Neue"); }

void drawLegendPath(juce::Graphics &g, const juce::String &textIn, juce::Rectangle<float> box, juce::Font font, juce::Colour c,
                    bool fitWidth = true)
{
	juce::String text = textIn;
	if (skin::japanese) { // NIHON: the Japanese word, in the Japanese font, kept inside the box it had
		text = jp::translate(textIn);
		font = jp::font(font.getHeight() * 0.80f, true);
		if (!fitWidth && text != textIn)
			fitWidth = true;
	}
	const int sharp = text.indexOfChar('#');
	const juce::String main = sharp >= 0 ? text.substring(0, sharp) + text.substring(sharp + 1) : text;
	const juce::String before = sharp >= 0 ? text.substring(0, sharp) : text;
	juce::GlyphArrangement ga;
	ga.addLineOfText(font, before, 0, 0);
	juce::Path p;
	ga.createPath(p);
	float w = before.isEmpty() ? 0.0f : ga.getBoundingBox(0, -1, true).getRight();
	if (sharp >= 0) {
		const juce::Font sf = font.withHeight(font.getHeight() * 0.64f);
		juce::GlyphArrangement gs;
		const float capH = font.getHeight() * 0.717f;
		gs.addLineOfText(sf, "#", w + font.getHeight() * 0.04f, -capH + sf.getHeight() * 0.717f);
		juce::Path ps;
		gs.createPath(ps);
		p.addPath(ps);
		w = gs.getBoundingBox(0, -1, true).getRight();
		if (sharp + 1 < text.length()) {
			juce::GlyphArrangement ga2;
			ga2.addLineOfText(font, text.substring(sharp + 1), w, 0);
			juce::Path p2;
			ga2.createPath(p2);
			p.addPath(p2);
			w = ga2.getBoundingBox(0, -1, true).getRight();
		}
	}
	(void)main;
	const auto bb = p.getBounds();
	if (bb.isEmpty())
		return;
	float sx = 1.0f, sy = 1.0f;
	if (fitWidth) {
		const float want = box.getWidth() / bb.getWidth();
		if (skin::japanese) { // shrink the whole character (not only its width) so strokes keep their shape
			sy = juce::jlimit(0.62f, 1.0f, want);
			sx = juce::jlimit(sy * 0.8f, 1.15f, want);
		} else {
			sx = juce::jlimit(0.78f, 1.25f, want);
		}
	}
	const float capH = font.getHeight() * 0.717f;
	// Baseline so the cap height is centred in the box.
	p.applyTransform(juce::AffineTransform::translation(-bb.getCentreX(), capH * 0.5f)
	                     .scaled(sx, sy)
	                     .translated(box.getCentreX(), box.getCentreY()));
	if (lemus::pixel::skinIndex() == 15 && box.getBottom() < 70.0f) { // PLEXI: a dark outline round the letters, readable over the board
		g.setColour(juce::Colour(0xe6000000));
		g.strokePath(p, juce::PathStrokeType(juce::jmax(0.22f, capH * 0.32f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
	}
	if (lemus::pixel::skinIndex() == 9 && box.getBottom() < 70.0f && c.getBrightness() < 0.5f) { // FAUXNET: a soft cream outline, so the dark print reads over the painting
		g.setColour(juce::Colour(0xd8f4efe0));
		g.strokePath(p, juce::PathStrokeType(juce::jmax(0.16f, capH * 0.2f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
	}
	g.setColour(c);
	g.fillPath(p);
	if (skin::japanese) // fatter strokes for the Japanese lettering
		g.strokePath(p, juce::PathStrokeType(font.getHeight() * 0.022f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}


// Small note glyph: head centre (x, y), stem up of height h, n flags.
void noteGlyph(juce::Path &p, float x, float y, float h, int flags, bool filled = true)
{
	const float hw = h * 0.22f, hh = h * 0.15f;
	juce::Path head;
	head.addEllipse(-hw, -hh, 2 * hw, 2 * hh);
	head.applyTransform(juce::AffineTransform::rotation(-0.35f).translated(x, y));
	if (filled)
		p.addPath(head);
	const float sx = x + hw * 0.92f;
	p.addRectangle(sx - h * 0.035f, y - h, h * 0.07f, h);
	for (int i = 0; i < flags; ++i) {
		juce::Path f;
		const float fy = y - h + i * h * 0.22f;
		f.startNewSubPath(sx, fy);
		f.cubicTo(sx + h * 0.08f, fy + h * 0.15f, sx + h * 0.33f, fy + h * 0.22f, sx + h * 0.22f, fy + h * 0.45f);
		f.cubicTo(sx + h * 0.27f, fy + h * 0.25f, sx + h * 0.06f, fy + h * 0.2f, sx, fy + h * 0.14f);
		f.closeSubPath();
		p.addPath(f);
	}
}

// ------------------------------------------------------------------ slide selectors
// Every face selector gets the same flat white handle and the same evenly spread detents inside
// its 15 mm slot, so the row reads as one instrument rather than eleven different switches.
constexpr float kSlideHandleW = 2.4f;
constexpr float kSlideInset = 0.35f;
constexpr float kSlideDetentCap = 1.5f;
constexpr float kSlideNameCap = 1.6f;

float slideDetentCentre(const juce::Rectangle<float> &slot, int index, int count)
{
	const float travel = slot.getWidth() - kSlideHandleW - 2.0f * kSlideInset;
	const float t = count <= 1 ? 0.5f : float(juce::jlimit(0, count - 1, index)) / float(count - 1);
	return slot.getX() + kSlideInset + 0.5f * kSlideHandleW + travel * t;
}

// The logo as it is, seen through a fine grid of small square dots, as on a Roland SH-101's name plate: each cell of the grid is lit
// (a small rounded square) where the artwork covers it, in proportion to how much, and dark where it does not.
void drawDotGridLogo(juce::Graphics &g, const juce::Image &img, const juce::Rectangle<float> &box, float cell, float fromX)
{
	if (!img.isValid())
		return;
	const juce::Image::BitmapData bd(img, juce::Image::BitmapData::readOnly);
	const float pxPerMm = float(img.getWidth()) / box.getWidth();
	const int nx = juce::jmax(1, int(box.getWidth() / cell)), ny = juce::jmax(1, int(box.getHeight() / cell));
	const float dot = cell * 0.84f, pad = 0.5f * (cell - dot);
	for (int j = 0; j < ny; ++j)
		for (int i = 0; i < nx; ++i) {
			if (box.getX() + float(i) * cell < fromX)
				continue; // the part to the left stays as drawn
			const int xa = juce::jlimit(0, bd.width - 1, int(float(i) * cell * pxPerMm)), xb = juce::jlimit(xa + 1, bd.width, int(float(i + 1) * cell * pxPerMm));
			const int ya = juce::jlimit(0, bd.height - 1, int(float(j) * cell * pxPerMm)), yb = juce::jlimit(ya + 1, bd.height, int(float(j + 1) * cell * pxPerMm));
			float sum = 0.0f;
			for (int y = ya; y < yb; ++y)
				for (int x = xa; x < xb; ++x)
					sum += bd.getPixelColour(x, y).getFloatAlpha();
			const float cov = sum / float((xb - xa) * (yb - ya));
			if (cov < 0.2f)
				continue; // a crisp grid: a cell is either lit or dark
			g.setColour(juce::Colour(skin::kText));
			g.fillRect(box.getX() + float(i) * cell + pad, box.getY() + float(j) * cell + pad, dot, dot);
		}
}

// The row of slide switches under the big knobs: every one the same length, evenly spaced. Each switch keeps its order; its draw and
// hit rectangles are mapped here by their centre, so they can never drift apart.
static juce::Rectangle<float> rowSlot(juce::Rectangle<float> r)
{
	static constexpr float kOld[16] = {16.450f, 35.950f, 54.150f, 72.350f, 91.800f, 108.750f, 126.950f, 145.150f, 163.350f, 181.550f, 199.750f, 217.950f, 236.150f, 254.350f, 272.550f, 290.750f};
	int best = 0;
	for (int i = 1; i < 16; ++i)
		if (std::abs(kOld[i] - r.getCentreX()) < std::abs(kOld[best] - r.getCentreX())) best = i;
	constexpr float kW = 13.5f, kX0 = 9.7f, kPitch = (296.2f - kW - kX0) / 15.0f;
	return {kX0 + kPitch * float(best), r.getY(), kW, r.getHeight()};
}

void drawSlideSlot(juce::Graphics &g, const juce::Rectangle<float> &slot)
{
	if (skin::monoKnobs) { photoparts::slot(g, slot); return; } // SILVERBOX and MONO 79: the photo switch
	g.setColour(skin::mc202 ? juce::Colour(0xff3d3f43) : skin::ghibli ? juce::Colour(0xff7f9470) : col(skin::kCase)); // MC-202: the housing is filled dark grey; LHASA: sage green
	g.fillRoundedRectangle(slot, 0.5f);
	g.setColour(skin::mc202 ? juce::Colour(0xff4a4c4f) : col(skin::kText)); // MC-202: the housing's outline is a darker grey
	if (skin::mc202)
		g.drawRoundedRectangle(slot.reduced(0.5f), 0.4f, 0.7f); // MC-202: a heavier outline
	else
		g.drawRoundedRectangle(slot.reduced(0.35f), 0.4f, 0.25f);
	if (skin::real) { // the slot is cut into the panel: a shadow under its top edge, a lit lip along the bottom
		g.setGradientFill(juce::ColourGradient(juce::Colour(0xaa000000), slot.getX(), slot.getY(), juce::Colour(0x00000000), slot.getX(), slot.getY() + slot.getHeight() * 0.55f, false));
		g.fillRoundedRectangle(slot.reduced(0.4f), 0.4f);
		g.setColour(juce::Colour(0x40ffffff));
		g.drawLine(slot.getX() + 0.6f, slot.getBottom() + 0.12f, slot.getRight() - 0.6f, slot.getBottom() + 0.12f, 0.18f);
	}
}

void drawSlideHandle(juce::Graphics &g, const juce::Rectangle<float> &slot, int position, int count)
{
	const float x = slideDetentCentre(slot, position, count);
	const juce::Rectangle<float> handle(x - 0.5f * kSlideHandleW, slot.getY() + 0.25f,
	                                    kSlideHandleW, slot.getHeight() - 0.5f);
	if (skin::real) {
		realart::slideCap(g, x, handle.getCentreY(), handle.getHeight() * 0.98f);
		return;
	}
	if (skin::monoKnobs) { // the photo handle, kept inside the well at the ends
		const float hw = 0.5f * photoparts::handleWidth(slot.getHeight());
		photoparts::handle(g, juce::jlimit(slot.getX() + hw, slot.getRight() - hw, x), slot);
		return;
	}
	if (skin::mc202) { // MC-202: dark grey slider caps with a fine lighter centre line and edge
		const auto cap = handle.expanded(0.45f, 0.12f); // chunkier: wider and a little taller
		g.setColour(juce::Colour(0xff0e0e10)); // near-black body, as on the real slider caps
		g.fillRoundedRectangle(cap, 0.45f);
		g.setColour(juce::Colour(0xff5b5e63));
		g.drawRoundedRectangle(cap.reduced(0.1f), 0.4f, 0.2f);
		g.setColour(juce::Colour(0xff2e3033)); // fine grip ridges across the cap
		for (int i = -2; i <= 2; ++i)
			if (i != 0)
				g.fillRect(cap.getCentreX() + float(i) * 0.38f - 0.05f, cap.getY() + 0.3f, 0.1f, cap.getHeight() - 0.6f);
		// the indent line is green on the oscillator switches (and SUB SYNC / SUB OCT), orange on the rest, as on the MC-202's slider caps
		const bool oscSwitch = (slot.getY() < 18.0f && slot.getX() < 82.0f) || (slot.getY() > 25.0f && slot.getX() > 44.0f && slot.getX() < 82.0f);
		g.setColour(oscSwitch ? juce::Colour(0xff4fd08c) : juce::Colour(0xffe8941c));
		g.fillRect(cap.getCentreX() - 0.18f, cap.getY() + 0.3f, 0.36f, cap.getHeight() - 0.6f);
		return;
	}
	g.setColour(col(skin::kText));
	g.fillRoundedRectangle(handle, 0.35f);
}

void drawSlideDetents(juce::Graphics &g, const juce::Rectangle<float> &slot,
                      std::initializer_list<const char *> labels, float capH, juce::Colour colour,
                      int selected = -1, juce::Colour selectedColour = juce::Colour(skin::kOrange))
{
	const int count = int(labels.size());
	const float travel = slot.getWidth() - kSlideHandleW - 2.0f * kSlideInset;
	const float pitch = count > 1 ? travel / float(count - 1) : slot.getWidth();
	const float boxW = juce::jmax(3.0f, pitch * 0.94f);
	int i = 0;
	for (const char *label : labels) {
		const float cx = slideDetentCentre(slot, i, count);
		// Natural width (no horizontal stretch) keeps a visible gap between neighbouring
		// detent labels on the busiest selectors.
		drawLegendPath(g, label, {cx - 0.5f * boxW, slot.getY() - 5.3f, boxW, 2.0f},
		               legendFont(PFont::HelvMedium, capH), i == selected ? selectedColour : colour, false);
		++i;
	}
}

void drawSlideName(juce::Graphics &g, const juce::Rectangle<float> &slot, const juce::String &name,
                   juce::Colour colour = col(skin::kText))
{
	drawLegendPath(g, name, {slot.getX() - 0.5f, 30.65f, slot.getWidth() + 1.0f, 2.6f},
	               legendFont(PFont::HelvMedium, kSlideNameCap), colour, true);
}

} // namespace


// ====================================================================== DNA mod drawer
// A compact second surface for the TB-303's existing extended parameters. It only edits APVTS
// parameters already used by the voice; it does not add or replace DSP.
// The centred knobs (MAIN PITCH, SUB PITCH, AUX FILTER, AUX VCA) snap to exactly zero when dragged close to it. One pixel of drag moves a
// knob by 0.004, so landing on exactly the middle by hand is nearly impossible, and a small leftover (say +0.008 of the pitch envelope)
// would still bend every note by some 20 cents while the readout shows +0.0.
static float snapCentred(const char *id, float v, bool fine)
{
	if (std::strcmp(id, "pitchenv") != 0 && std::strcmp(id, "subpitchenv") != 0 && std::strcmp(id, "auxfilter") != 0 && std::strcmp(id, "auxvca") != 0)
		return v;
	return std::abs(v - 0.5f) < (fine ? 0.004f : 0.01f) ? 0.5f : v;
}

// The DNA mark, drawn as vectors (it was a small picture): a ring, and inside it a double helix of one full turn, the strand
// behind dimmer where they cross, base pairs between them.
static void drawHelix(juce::Graphics &g, juce::Rectangle<float> r, juce::Colour ink)
{
	const float R = 0.5f * juce::jmin(r.getWidth(), r.getHeight()), cx = r.getCentreX(), cy = r.getCentreY();
	g.setColour(ink);
	g.drawEllipse(cx - R + 0.6f, cy - R + 0.6f, 2 * R - 1.2f, 2 * R - 1.2f, 1.1f);
	const float top = cy - 0.64f * R, bot = cy + 0.64f * R, A = 0.27f * R, sw = juce::jmax(1.4f, 0.075f * R);
	auto xAt = [&](int s, float t) { return cx + (s ? -A : A) * std::cos(juce::MathConstants<float>::twoPi * t); };
	auto front = [&](int s, float t) { return (std::sin(juce::MathConstants<float>::twoPi * t) > 0.0f) == (s == 0); };
	constexpr int kSteps = 72;
	for (int pass = 0; pass < 2; ++pass) { // behind first, then the rungs, then in front
		if (pass == 1) {
			for (int i = 0; i <= 8; ++i) {
				const float t = (float(i) + 0.0f) / 8.0f, c = std::cos(juce::MathConstants<float>::twoPi * t);
				if (std::abs(c) < 0.3f)
					continue; // too close to a crossing
				const float y = top + (bot - top) * t, xa = xAt(0, t), xb = xAt(1, t), mid = 0.5f * (xa + xb), gap = 0.06f * R;
				g.setColour(ink.withAlpha(0.8f));
				g.drawLine(juce::jmin(xa, xb) + sw * 0.5f, y, mid - gap, y, juce::jmax(1.0f, 0.045f * R));
				g.drawLine(mid + gap, y, juce::jmax(xa, xb) - sw * 0.5f, y, juce::jmax(1.0f, 0.045f * R));
			}
		}
		for (int s = 0; s < 2; ++s) {
			juce::Path p;
			bool open = false;
			for (int k = 0; k <= kSteps; ++k) {
				const float t = float(k) / kSteps;
				const bool want = front(s, t) == (pass == 1);
				const juce::Point<float> pt(xAt(s, t), top + (bot - top) * t);
				if (want && !open) { p.startNewSubPath(pt); open = true; }
				else if (want) p.lineTo(pt);
				else if (open) { p.lineTo(pt); open = false; }
			}
			g.setColour(pass == 1 ? ink : ink.withAlpha(0.45f));
			g.strokePath(p, juce::PathStrokeType(sw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
		}
	}
}

// Under a photo knob: DNA REAL's dark ring for the black face; on SILVERBOX's aluminium only a soft contact shadow, as in a photo.
static void knobShadow(juce::Graphics &g, float cx, float cy, float r)
{
	if (!skin::silver) {
		realknobs::shadow(g, cx, cy, r);
		return;
	}
	juce::ColourGradient s(juce::Colour::fromFloatRGBA(0, 0, 0, 0.32f), cx + r * 0.08f, cy + r * 0.14f, juce::Colour::fromFloatRGBA(0, 0, 0, 0.0f), cx + r * 1.22f, cy + r * 0.14f, true);
	g.setGradientFill(s);
	g.fillEllipse(cx - r * 1.14f + r * 0.08f, cy - r * 1.14f + r * 0.14f, 2.28f * r, 2.28f * r);
}

// SILVERBOX: a photo knob given height and one light. A soft shadow down and to the right, a dark ledge round its base, and,
// over the photo, light from the upper left and shade at the lower right, fixed, so the knob's own lighting no longer turns with it.
static void silverUnder(juce::Graphics &g, float cx, float cy, float r)
{
	// the ring round the cap: a fine grey bezel, a shade lighter at the top left and darker at the bottom right, inside its own edge
	juce::ColourGradient bevel(juce::Colour(0xffa4a6a9), cx - r * 0.7f, cy - r * 0.7f, juce::Colour(0xff6e7074), cx + r * 0.7f, cy + r * 0.7f, false);
	g.setGradientFill(bevel);
	g.fillEllipse(cx - r * 1.035f, cy - r * 1.035f, 2.07f * r, 2.07f * r);
	return;
	// SILVERBOX: flat, at the level of the buttons: no drop shadow, only a thin dark bezel round the cap, like the keys'
	g.setColour(juce::Colour(0xff8e9093)); // a mid grey, just a fine edge
	g.fillEllipse(cx - r * 1.02f, cy - r * 1.02f, 2.04f * r, 2.04f * r);
}
static void silverOver(juce::Graphics &g, float cx, float cy, float r)
{
	// No light or shadow gradients: an even pale veil lifts the photo's deep shadows, so the chrome stays but the lighting flattens
	(void)g; (void)cx; (void)cy; (void)r; // the flattened photo carries it now
}

// The print on a box filled with the knob colour: black where that colour is light (MONO 79's silver), else as before.
static juce::Colour boxInk()
{
	const juce::Colour f(skin::kKnobFace);
	if (f.getPerceivedBrightness() > 0.55f) return juce::Colour(0xff141414);
	return juce::Colour(skin::invertArt ? skin::kText : 0xffffffffu);
}

// The arrows and the small grey hints on those boxes: dark where the box is light.
static juce::Colour boxArrow() { return juce::Colour(skin::kKnobFace).getPerceivedBrightness() > 0.55f ? juce::Colour(0xff141414) : juce::Colour(skin::kText); }
static juce::Colour boxHint() { return juce::Colour(skin::kKnobFace).getPerceivedBrightness() > 0.55f ? juce::Colour(0xff55585c) : juce::Colour(0xff9a9a9a); }

static int knobRole(const char *p); // (below) what a knob belongs to, for the skins that colour by role

// NOTES: the project's notes, in the lit-clock letters of the WHO'S CONTROLLING THIS? line and at its size.
namespace notes {
constexpr float kSx = (56.6f * 4.0f) / float((24 * 6 - 1) * 2); // that line's letter width (its rule over its prompt)
constexpr float kSy = kSx * 1.55f;                                 // and height
inline const juce::Colour kRed{0xffe8362a}, kGreen{0xff39e66b};
inline int advance() { return juce::roundToInt(12.0f * kSx); }
// The letters with a soft glow round them, like a lit display: the glow is the same letters, faint and spread a pixel each way.
inline void led(juce::Graphics &g, const juce::String &s, float x, float y, juce::Colour c, float size = 1.0f, float glow = 0.22f)
{
	auto at = [&](float dx, float dy, juce::Colour k) {
		juce::Graphics::ScopedSaveState keep(g);
		g.addTransform(juce::AffineTransform::scale(kSx * size, kSy * size).translated(x + dx, y + dy));
		lemus::pixel::drawText(g, s, 0, 0, 2, false, k);
	};
	for (const auto d : {juce::Point<float>(-1.5f, 0), {1.5f, 0}, {0, -1.5f}, {0, 1.5f}})
		at(d.x * size, d.y * size, c.withAlpha(glow));
	at(0, 0, c);
}
inline float width(const juce::String &s, float size = 1.0f) { return float(lemus::pixel::textWidth(s, 2, false)) * kSx * size; }
constexpr float kLabel = 1.08f; // the drawer's NOTES label (20% under its first size, now it sits by the helix)
// What the pixel letters can show: upper case and the font's signs.
inline juce::String clean(const juce::String &s)
{
	juce::String out;
	for (auto c : s.toUpperCase())
		if (c == '\n' || (c >= 32 && c < 127))
			out += juce::String::charToString(c);
	return out;
}
// Words wrapped to `cols` letters a line.
inline juce::StringArray wrap(const juce::String &text, int cols)
{
	juce::StringArray lines;
	for (const auto &para : juce::StringArray::fromLines(text)) {
		juce::String line;
		for (auto word : juce::StringArray::fromTokens(para, " ", "")) {
			while (word.length() > cols) { // a word longer than a line is broken
				if (line.isNotEmpty()) { lines.add(line); line.clear(); }
				lines.add(word.substring(0, cols));
				word = word.substring(cols);
			}
			if (line.isEmpty()) line = word;
			else if (line.length() + 1 + word.length() <= cols) line << " " << word;
			else { lines.add(line); line = word; }
		}
		lines.add(line);
	}
	return lines;
}
// The atom, in the pixel style of the preset bar's icons: three orbits round a green nucleus.
inline void drawAtom(juce::Graphics &g, juce::Rectangle<int> box, bool hot)
{
	namespace px = lemus::pixel;
	px::drawBox(g, box, 2, hot ? px::hover : px::black, px::white);
	constexpr int n = 18, cell = 1; // one pixel a dot, strokes two wide: the weight of the bar's other icons
	static const char *const bmp[n] = {"..................", "....###....###....", "....#.##..##.#....", "...##..####..##...", "....#...##...#....", "....#..####..#....", "..##############..", ".######NNNN######.", "##...##NNNN##...##", "##...##NNNN##...##", ".######NNNN######.", "..##############..", "....#..####..#....", "....#...##...#....", "...##..####..##...", "....#.##..##.#....", "....###....###....", ".................."};
	const int ox = box.getCentreX() - n * cell / 2, oy = box.getCentreY() - n * cell / 2;
	juce::RectangleList<int> orbit, core;
	for (int r = 0; r < n; ++r)
		for (int c = 0; c < n; ++c)
			if (bmp[r][c] != '.')
				(bmp[r][c] == 'N' ? core : orbit).addWithoutMerging({ox + c * cell, oy + r * cell, cell, cell});
	g.setColour(px::white);
	g.fillRectList(orbit);
	g.setColour(kGreen);
	g.fillRectList(core);
}

// The pop-out: a black box over the drawer with the prompt in red and the notes in green. Typing while `editing`; otherwise
// it only shows them (the mouse over NOTES*).
class Pop final : public juce::Component, private juce::Timer {
public:
	std::function<void(const juce::String &)> onDone; // the text when ENTER saves it
	std::function<void()> onClose;
	static constexpr int kCols = 46, kRows = 8;
	static int heightFor() { return 44 + kRows * 24 + 30; }
	static int widthFor() { return kCols * advance() + 40; }
	void show(const juce::String &text, bool edit)
	{
		m_text = clean(text);
		m_edit = edit;
		setWantsKeyboardFocus(edit);
		setInterceptsMouseClicks(edit, false);
		setVisible(true);
		toFront(edit);
		if (edit) {
			grabKeyboardFocus();
			startTimer(500);
		} else {
			stopTimer();
		}
		repaint();
	}
	bool editing() const { return isVisible() && m_edit; }
	void hide()
	{
		stopTimer();
		m_edit = false;
		setVisible(false);
		if (!juce::JUCEApplicationBase::isStandaloneApp())
			giveAwayKeyboardFocus();
	}
	void paint(juce::Graphics &g) override
	{
		namespace px = lemus::pixel;
		px::drawBox(g, getLocalBounds(), 2, px::black, px::white);
		led(g, m_edit ? "WHAT ARE YOU MAKING? NOTES:" : "NOTES FOR THIS PROJECT:", 20.0f, 12.0f, kRed);
		px::drawDots(g, 20, 40, getWidth() - 40, 2, px::grey);
		auto lines = wrap(m_text, kCols);
		if (m_edit) {
			if (m_blink) lines.set(lines.size() - 1, lines[lines.size() - 1] + "_");
			else lines.set(lines.size() - 1, lines[lines.size() - 1] + " ");
		}
		const int first = juce::jmax(0, lines.size() - kRows); // the newest lines stay in view
		for (int i = first; i < lines.size(); ++i)
			led(g, lines[i], 20.0f, 52.0f + float(i - first) * 24.0f, kGreen);
		const juce::String hint = m_edit ? "ENTER SAVES   ESC CANCELS   " + juce::String(TB303Processor::kNotesMax - m_text.length()) + " LEFT"
		                                 : "CLICK NOTES* TO EDIT. SAVED WITH YOUR PROJECT";
		px::drawText(g, hint, 20, getHeight() - 20, 1, true, px::grey);
	}
	bool keyPressed(const juce::KeyPress &k) override
	{
		if (!m_edit)
			return false;
		if (k == juce::KeyPress::returnKey && !k.getModifiers().isShiftDown()) {
			const auto t = m_text.trim();
			hide();
			if (onDone) onDone(t);
		} else if (k == juce::KeyPress::returnKey) {
			add("\n");
		} else if (k == juce::KeyPress::escapeKey) {
			hide();
			if (onClose) onClose();
		} else if (k == juce::KeyPress::backspaceKey) {
			m_text = m_text.dropLastCharacters(1);
		} else {
			const auto ch = k.getTextCharacter();
			if (ch >= 32 && ch < 127 && !k.getModifiers().isCommandDown() && !k.getModifiers().isCtrlDown())
				add(clean(juce::String::charToString(ch)));
		}
		m_blink = true;
		repaint();
		return true; // every key is text while the notes are open, so none reaches the DAW
	}
	void focusLost(FocusChangeType) override // the keys went elsewhere: what was typed is kept
	{
		if (m_edit) {
			const auto t = m_text.trim();
			hide();
			if (onDone) onDone(t);
		}
	}
	void mouseDown(const juce::MouseEvent &) override { grabKeyboardFocus(); }

private:
	void add(const juce::String &s)
	{
		if (m_text.length() + s.length() <= TB303Processor::kNotesMax && wrap(m_text + s, kCols).size() <= 3 * kRows)
			m_text += s;
	}
	void timerCallback() override { m_blink = !m_blink; repaint(); }
	juce::String m_text;
	bool m_edit = false, m_blink = true;
};
} // namespace notes

class TB303ModsPanel final : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer {
public:
    using CloseCallback = std::function<void()>;

    TB303ModsPanel(TB303Processor &processor, CloseCallback close)
        : m_proc(processor), m_close(std::move(close))
    {
        setWantsKeyboardFocus(false);
        setMouseCursor(juce::MouseCursor::NormalCursor);
        setOpaque(true);
        // The helix mark: decoded once, kept at twice the size it is drawn at.
        juce::MemoryInputStream in(dna_mark::kPng, size_t(dna_mark::kPngSize), false);
        const auto mark = juce::PNGImageFormat().decodeImage(in);
        if (mark.isValid())
            m_mark = mark.rescaled(100, 100, juce::Graphics::highResamplingQuality);
        juce::MemoryInputStream bustIn(dna_art::kBustPng, size_t(dna_art::kBustPngSize), false);
        const auto bust = juce::PNGImageFormat().decodeImage(bustIn);
        if (bust.isValid())
            m_bust = bust.rescaled(172, 194, juce::Graphics::highResamplingQuality);
        addChildComponent(m_notes);
        m_notes.onDone = [this](const juce::String &t) { m_proc.setProjectNotes(t); repaint(); };
        m_notes.onClose = [this] { repaint(); };
        juce::MemoryInputStream waveIn(drawer_wave::kPng, size_t(drawer_wave::kPngSize), false);
        const auto wave = juce::PNGImageFormat().decodeImage(waveIn);
        if (wave.isValid())
            m_wave = wave.convertedToFormat(juce::Image::ARGB);
    }

    // USER WAVETABLE: a .wav dropped on the box above the scope (or chosen by clicking it) becomes the main oscillator's wave.
    bool isInterestedInFileDrag(const juce::StringArray &files) override
    {
        if (m_page != 0)
            return false;
        for (const auto &f : files) {
            const auto x = juce::File(f).getFileExtension().toLowerCase();
            if (x == ".wav")
                return true;
        }
        return false;
    }
    void fileDragEnter(const juce::StringArray &, int, int) override { m_dropOver = true; repaint(tableBounds().toNearestInt()); }
    void fileDragExit(const juce::StringArray &) override { m_dropOver = false; repaint(tableBounds().toNearestInt()); }
    void filesDropped(const juce::StringArray &files, int, int) override
    {
        m_dropOver = false;
        for (const auto &f : files) {
            const juce::File file(f);
            const auto x = file.getFileExtension().toLowerCase();
            if (x == ".wav") {
                loadTable(file);
                break;
            }
        }
        repaint();
    }
    void loadTable(const juce::File &file)
    {
        const auto error = m_proc.loadWavetable(file);
        m_tableMsg = error;
        if (error.isEmpty()) // loading a table is asking for it: the USER WAVE switch goes on
            if (auto *p = m_proc.params().getParameter("userwave"))
                p->setValueNotifyingHost(1.0f);
        repaint();
    }

    // The scope only runs while the drawer is on screen: no timer, no drawing, no reading otherwise.
    void visibilityChanged() override
    {
        if (isVisible()) startTimerHz(30);
        else stopTimer();
    }

    void setPage(int page) { m_page = juce::jlimit(0, kTabCount - 1, page); m_hoverDial = -1; repaint(); }

    void paint(juce::Graphics &g) override
    {
        // SILVERBOX: the drawer is a dark grey, with light print, while it paints (the skin's colours come back afterwards)
        struct DarkDrawer {
            bool on = skin::silver || ((skin::gel || skin::ghibli) && !lemus::pixel::flipped());
            bool cotton = skin::gel;
            bool trees = skin::ghibli; // FAUXNET: the dark green of the painting's trees, cream print
            uint32_t cs = skin::kCase, tx = skin::kText, ln = skin::kLine, sd = skin::kSeamDark, kf = skin::kKnobFace;
            bool ia = skin::invertArt;
            juce::Colour pb = lemus::pixel::black, pw = lemus::pixel::white;
            DarkDrawer() { if (on && trees) { lemus::pixel::black = juce::Colour(0xff1a2415); lemus::pixel::white = juce::Colour(0xffeee8d6); skin::kCase = 0xff26341fu; skin::kText = skin::kLine = 0xffeee8d6u; skin::kSeamDark = 0xff1a2415u; skin::kKnobFace = 0xff18220fu; skin::invertArt = false; return; }
                if (on) { lemus::pixel::black = juce::Colour(cotton ? 0xff0d0b10 : 0xff1c1d1f); lemus::pixel::white = juce::Colour(cotton ? 0xffffffff : 0xffe9e8e4); skin::kCase = cotton ? 0xff0d0b10u : 0xff2c2e31u; skin::kText = skin::kLine = cotton ? 0xffff9ccfu : 0xffe9e8e4u; skin::kSeamDark = 0xff1a1b1d; if (!cotton) skin::kKnobFace = 0xff1c1d1f; skin::invertArt = false; } }
            ~DarkDrawer() { if (on) { skin::kCase = cs; skin::kText = tx; skin::kLine = ln; skin::kSeamDark = sd; skin::kKnobFace = kf; skin::invertArt = ia; lemus::pixel::black = pb; lemus::pixel::white = pw; } }
        } dark;
        const auto bounds = getLocalBounds().toFloat();
        // Same surface as the front panel: black with white print, a dark seam at the top and
        // flat black controls with a white keyline. No blue-grey pop-up chrome.
        g.setColour(juce::Colour(skin::kCase));
        g.fillRect(bounds);
        if (skin::gel && !dark.on) // (COTTON CANDY now has a black drawer)
            gel::gelPlate(g, bounds, gel::babyBlue());
        g.setColour(juce::Colour(skin::kSeamDark));
        g.fillRect(0.0f, 0.0f, bounds.getWidth(), 2.0f);

        const float W = bounds.getWidth();
        // A very faint waveform texture from the grey rule under the alien's shoulders (y 150) down
        // to the bottom of the drawer, behind everything else.
        if (m_wave.isValid()) {
            g.setOpacity(skin::invertArt ? 0.02f : 0.04f);
            g.drawImage(skinned(m_wave), 0, 151, int(W), int(bounds.getHeight()) - 151, 0, 0, m_wave.getWidth(), m_wave.getHeight());
            g.setOpacity(1.0f);
        }
        // The helix mark in the top-left corner, then DNA in the same pixel letters as the preset
        // menu and the bottom bar (host/PixelUi.h).
        constexpr int kMark = 50, kMarkX = 14, kMarkY = 3, kTextX = kMarkX + kMark + 14;
        if (m_bust.isValid()) // the alien bust, at the right of the first row
            g.drawImage(lemus::pixel::skinIndex() == 6 ? pinkTinted(m_bust) : skinned(m_bust), 1098, 108, 78, 88, 0, 0, m_bust.getWidth(), m_bust.getHeight());
        drawHelix(g, juce::Rectangle<float>(float(kMarkX), float(kMarkY), float(kMark), float(kMark)), juce::Colour(skin::kText));
        lemus::pixel::drawText(g, "DNA", kTextX, 8, 3, true, juce::Colour(skin::kText));
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 11.0f, juce::Font::plain)));
        g.setColour(juce::Colour(0xff9a9a9a));
        g.drawText(tr("EXTENDED VOICE CONTROLS"), kTextX + 1, 39, 420, 15, juce::Justification::centredLeft);

        { // NOTES: the atom, then the line. Empty: a white prompt with a blinking dash. Written: a solid green NOTES*.
            notes::drawAtom(g, atomBounds(), m_hoverNotes);
            const auto t = m_proc.projectNotes();
            const float y = float(kNotesY + kAtom / 2) - 7.0f * notes::kSy * notes::kLabel; // centred on the atom
            if (m_notes.editing())
                notes::led(g, "NOTES:", notesTextX(), y, notes::kGreen, notes::kLabel, 0.35f);
            else if (t.isEmpty())
                notes::led(g, juce::String("NOTES?") + ((juce::Time::getMillisecondCounter() / 500) % 2 == 0 ? "_" : " "), notesTextX(), y, juce::Colours::white, notes::kLabel, 0.35f);
            else
                notes::led(g, "NOTES*", notesTextX(), y, notes::kGreen, notes::kLabel, 0.35f);
        }
        drawButton(g, closeBounds(), "CLOSE", false, false);
        static const char *const kPatchLabel[3] = {"SAFE", "REGULAR", "WILD"}; // the three RANDOM PATCH strengths, same green pills as the bar
        for (int i = 0; i < 3; ++i) {
            const auto r = patchBounds(i);
            const bool hot = i == m_hoverPatch, press = i == m_pressPatch;
            const juce::Colour green(0xff3ddc6a);
            g.setColour(press ? green.brighter(0.15f) : hot ? green : juce::Colour(skin::kCase));
            g.fillRoundedRectangle(r, 3.0f);
            g.setColour(green);
            g.drawRoundedRectangle(r, 3.0f, 1.0f);
            g.setColour(hot || press ? juce::Colour(skin::kCase) : green);
            g.setFont(juce::Font(juce::FontOptions(uiFamily(), 12.0f, juce::Font::bold)));
            g.drawText(tr(kPatchLabel[i]), r, juce::Justification::centred);
        }

        { // EXPORT MIDI: the same size and look as the pills beside it, white
            const auto r = reverbBounds();
            const bool hot = m_hoverPatch == 3;
            g.setColour(hot ? juce::Colours::white : juce::Colour(skin::kCase));
            g.fillRoundedRectangle(r, 3.0f);
            g.setColour(juce::Colours::white);
            g.drawRoundedRectangle(r, 3.0f, 1.0f);
            g.setColour(hot ? juce::Colour(skin::kCase) : juce::Colours::white);
            g.setFont(juce::Font(juce::FontOptions(uiFamily(), 12.0f, juce::Font::bold)));
            g.drawText(tr("EXPORT MIDI"), r, juce::Justification::centred);
        }

        // Fine rules: one under the header, one under the option row, and vertical rules
        // between the control and modulation groups instead of relying on empty space.
        g.setColour(juce::Colour(skin::invertArt ? 0xffc4c4c4 : 0xff3f3f3f));
        g.fillRect(28.0f, 56.0f, W - 56.0f, 1.0f);
        g.fillRect(28.0f, 196.0f, W - 56.0f, 1.0f);

        for (int i = 0; i < kTabCount; ++i) {
            const auto r = tabBounds(i);
            const bool on = i == m_page;
            g.setColour(on ? juce::Colour(skin::kOrange) : juce::Colour(skin::kKnobFace));
            g.fillRoundedRectangle(r, 3.0f);
            g.setColour(on ? juce::Colour(skin::kOrange) : juce::Colour(skin::kText));
            g.drawRoundedRectangle(r, 3.0f, 1.0f);
            g.setColour(on ? juce::Colour(skin::kCase) : boxInk());
            g.setFont(juce::Font(juce::FontOptions(uiFamily(), 12.5f, juce::Font::bold)));
            const int edited = i <= 3 ? editedOn(i) : 0;
            g.drawText(edited > 0 ? tr(tabName(i)) + "  " + juce::String(edited) : tr(tabName(i)), r, juce::Justification::centred); // how many knobs the patch has moved there
        }
        {   // a one-line summary of the open page, where the options would be on the pages that have none
            static const char *about[kTabCount] = {
                "Oscillator and filter: the sound's raw colour. SID PULSE sets the pulse width when the SID switch is on.",
                "Both LFOs, the two pitch envelopes (MAIN and SUB), unison and the delay. FREE runs at the rate shown, SYNC follows the host tempo.",
                "Auxiliary envelope, amplifier and attack controls: how each note opens, sounds and fades.",
                "The board's six hardware trimmers and the full cut-off limit. Leave them unless you want to detune the machine.",
                "Everything for playing several notes at once. Turn the POLY switch on the panel (COUNT sets 2 to 4 voices), then add a second note to each step of the ARP or of the internal sequencer."};
            g.setColour(juce::Colour(0xff9a9a9a));
            g.setFont(juce::Font(juce::FontOptions(uiFamily(), 11.0f, juce::Font::plain)));
            if (m_page == 3 || m_page == 4)
                g.drawFittedText(tr(about[m_page]), juce::Rectangle<int>(28, m_page == 4 ? 170 : 118, 900, 36), juce::Justification::topLeft, 2);
            else if (m_page == 2) // the ENV LOOP and ENV 2 DEST boxes take the left of this row
                g.drawFittedText(tr(about[m_page]), juce::Rectangle<int>(370, 118, 560, 36), juce::Justification::topLeft, 2);

            
        }

        if (m_page == 2) {
            drawChoice(g, 10, choiceBounds(10), "ENV LOOP", {"OFF", "1/4", "1/8", "1/8 TRIPLET", "1/16", "1/16 TRIPLET", "1/32", "LFO 1", "LFO 2"});
            drawChoice(g, 16, choiceBounds(16), "ENV 2 DEST", {"VCA", "VCF", "LFO 1 RATE", "LFO 2 RATE", "FM", "VCO"});
        }
        if (m_page == 1) {
            drawChoice(g, 0, choiceBounds(0), "LFO MODE", {"FREE", "SYNC"});
            drawChoice(g, 1, choiceBounds(1), "LFO DEST", {"VCF", "VCO", "VCA", "SUB"});
            drawChoice(g, 4, choiceBounds(4), "LFO 2 MODE", {"FREE", "SYNC"});
            drawChoice(g, 3, choiceBounds(3), "LFO 2 DEST", {"VCF", "VCO", "VCA", "SUB"});
            drawChoice(g, 13, choiceBounds(13), "LFO 3 WAVE", {"SINE", "TRIANGLE", "SAW", "SQUARE", "RANDOM", "NOISE"});
            drawChoice(g, 14, choiceBounds(14), "LFO 3 MODE", {"FREE", "SYNC"});
            drawChoice(g, 15, choiceBounds(15), "LFO 3 DEST", {"PITCH", "FM", "ENV LOOP", "VCA", "VCO", "SUB", "LFO 1 RATE", "LFO 2 RATE"});
            drawChoice(g, 7, choiceBounds(7), "DLY TIME MODE", {"FREE", "SYNC"});
            drawChoice(g, 12, choiceBounds(12), "DLY TIME MOD", {"OFF", "LFO 1", "LFO 2"});
        } else if (m_page == 0) {
            drawChoice(g, 2, choiceBounds(2), "SUB OCTAVE", {"-2", "-1", "0", "+1", "+2"});
            drawSyncChoice(g, toggleBounds());
            drawChoice(g, 5, choiceBounds(5), "DIST CURVE", {"TUBE", "TRANSISTOR", "ASYM", "FOLD", "OD", "FUZZ", "AMP"});
            drawChoice(g, 6, choiceBounds(6), "FILTER ENVELOPE", {"NORMAL", "INVERTED"});
            drawChoice(g, 8, choiceBounds(8), "ARP", {"OFF", "UP", "DOWN", "UP-DOWN", "RANDOM", "AS PLAYED", "UP 2 OCT", "UP 3 OCT", "RANDOM +1", "RANDOM +2", "PENDULUM"});
            for (int k = 0; k < 2; ++k) { // LATCH: the notes go on after the keys are let go. 2 NOTE: two notes per step (POLY)
                const auto pb = arpPillBounds(k);
                auto *pp = m_proc.params().getParameter(k == 0 ? "arplatch" : "arptwo");
                const bool on = pp != nullptr && pp->getValue() > 0.5f;
                g.setColour(on ? juce::Colour(skin::kOrange) : juce::Colour(skin::kKnobFace));
                g.fillRoundedRectangle(pb, 3.0f);
                g.setColour(juce::Colour(skin::kText));
                g.drawRoundedRectangle(pb, 3.0f, 1.0f);
                g.setColour(on ? juce::Colour(skin::kCase) : boxInk());
                g.setFont(juce::Font(juce::FontOptions(uiFamily(), 9.5f, juce::Font::bold)));
                g.drawText(k == 0 ? "LATCH" : "2 NOTE", pb, juce::Justification::centred);
            }
            { juce::StringArray tn; for (const auto &t : tb303::tunings()) tn.add(juce::String(t.name).upToFirstOccurrenceOf(" (", false, false)); tn.add(m_proc.tuningFileLoaded() ? m_proc.tuningFileName() : juce::String("FILE")); drawChoice(g, 9, choiceBounds(9), "MICRO TUNING", tn, 22.0f, 15.0f, 3.0f); }
            drawChoice(g, 11, choiceBounds(11), "WAVE MOD", {"OFF", "LFO 1", "LFO 2"}, 22.0f, 15.0f, 3.0f);
        }

        if (m_page == 4) {
            static const char *const kPolyName[2] = {"ARP: 2 NOTES PER STEP", "SEQUENCER: 2 NOTES PER STEP"};
            static const char *const kPolyId[2] = {"arptwo", "seqtwo"};
            for (int k = 0; k < 2; ++k) {
                auto *pp = m_proc.params().getParameter(kPolyId[k]);
                const bool on = pp != nullptr && pp->getValue() > 0.5f;
                const auto r = polyBtnBounds(k);
                g.setColour(on ? juce::Colour(skin::kOrange) : juce::Colour(skin::kKnobFace));
                g.fillRoundedRectangle(r, 3.0f);
                g.setColour(m_hoverScale == 3 + k ? juce::Colour(skin::kOrange) : juce::Colour(skin::kText));
                g.drawRoundedRectangle(r, 3.0f, 1.0f);
                g.setColour(on ? juce::Colour(skin::kCase) : boxInk());
                g.setFont(juce::Font(juce::FontOptions(uiFamily(), 12.0f, juce::Font::bold)));
                g.drawText(juce::String(kPolyName[k]) + (on ? ": ON" : ": OFF"), r, juce::Justification::centred);
            }
            const char *tip = m_hoverScale == 3 ? "ARP 2 NOTES: the last step of each run through the arpeggio sounds the next note with it (a fifth above when one key is held), so every cycle ends on a chord. Needs POLY on"
                            : m_hoverScale == 4 ? "SEQUENCER 2 NOTES: every note of the internal sequencer gets a second voice a step or two up the PATTERN SCALE, a ready-made harmony. Needs POLY on. Keys you play are not changed"
                                                : nullptr;
            if (tip != nullptr)
                lemus::panel::drawTooltip(g, tr(tip), {polyBtnBounds(m_hoverScale - 3).getCentreX(), polyBtnBounds(0).getBottom() + 8.0f}, getLocalBounds().toFloat(), kMono, kTipScale);
        }
        drawSections(g);
        drawScope(g, scopeBounds());
        if (m_page == 0)
            drawTable(g, tableBounds());
        if (m_page == 0)
            drawWaveSel(g);

        drawScaleSel(g);

        for (size_t i = 0; i < kDials.size(); ++i)
            if (kDials[i].page == m_page)
                drawDial(g, int(i));
        if (m_hoverChoice >= 0) {
            static const char *const kChoiceTip[17] = {
                "", "", "", "", "",
                "DIST CURVE: what kind of distortion the DIST knob drives. TUBE smooth, TRANSISTOR harder, ASYM lopsided, FOLD metallic, OD a soft pedal that keeps the bass clean, FUZZ splatty and scooped, AMP a cranked valve amp through a speaker. Click for the next one, right-click for the one before",
                "FILTER ENVELOPE: NORMAL lets the envelope open the cut-off on each note. INVERTED turns it the other way, so each note pulls the cut-off down from where the knobs set it. ENV MOD sets how far",
                "DELAY TIME MODE: FREE runs at the time shown, SYNC locks the echoes to the host tempo (note values 1/16 to 1/2)",
                "ARP: plays the keys you hold one after another, with no host sequencer needed. Speed is the sequencer's own: the TEMPO knob (or the host tempo with SYNC on) and the DIV switch above PITCH MODE. Click for the next pattern, right-click for the one before. LATCH keeps the notes going after you let go (a new chord replaces them; switch LATCH off to stop). 2 NOTE plays two notes at each step (needs POLY on). OFF plays keys as normal. While the sequencer runs, keys transpose it instead",
                "MICRO TUNING: retunes every note. Built-in sets (just, Pythagorean, Arabic quarter-tones like RAST and BAYATI, meantone, Werckmeister), or FILE: your own Scala .scl or AnaMark .tun (click FILE to choose one; the MENU can load one too). A tuning sent by your DAW (MIDI Tuning Standard) takes over while it is in force, MPE notes included",
                "ENV LOOP: while a note is held, the envelopes start over at this rate (a note value of the tempo, with the DIV switch above PITCH MODE sets the rate division), so one note sweeps again and again. LFO 1 / LFO 2 start them once per cycle of that LFO instead, so its RATE (FREE or SYNC) sets the loop speed; LFO 2 needs its DEPTH above zero. OFF is the normal single sweep per note. Needs the gate held: a key, the sequencer, or DRONE",
                "WAVE MOD: LFO 1 or LFO 2 moves the user wavetable position (WAVE POS knob) back and forth, so the loaded wave morphs. The amount is that LFO's own DEPTH knob, the speed its RATE. Needs a user wave loaded and USER LEVEL up. The LFO still goes to its DESTINATION too, so set that where you want it",
                "DELAY TIME MOD: LFO 1 or LFO 2 sweeps the echo time up and down (up to an octave each way), so the repeats wobble, chorus or swoop. The amount is that LFO's own DEPTH knob, the speed its RATE. Only heard when DELAY MIX is up. The LFO still goes to its DESTINATION too",
                "LFO 3 WAVE: the shape of the aux LFO: SINE, TRIANGLE, SAW, SQUARE, RANDOM (stepped) or NOISE",
                "LFO 3 MODE: FREE runs at the RATE knob's speed; SYNC locks it to the tempo (note values)",
                "LFO 3 DEST: PITCH bends the main oscillator, FM sweeps the FM amount, ENV LOOP restarts the envelopes every cycle, VCA moves the volume, VCO sweeps the wave shape (SID pulse width, user-wave position), SUB bends the sub oscillator, LFO 1 / LFO 2 RATE speed those LFOs up and down",
                "ENV 2 DEST: where ENV 2 goes. VCA swells or ducks the volume, VCF sweeps the cut-off (three octaves), LFO 1 / LFO 2 RATE speeds that LFO up or slows it per note, FM sweeps the FM amount, VCO moves the wave shape (SID pulse width, user wave position). DEPTH sets how far and which way; at 0 it is off"};
            if (kChoiceTip[m_hoverChoice][0] != 0)
                lemus::panel::drawTooltip(g, tr(juce::String(kChoiceTip[m_hoverChoice]) + (m_hoverChoice == 8 ? divNowText() : juce::String())), {choiceBounds(m_hoverChoice).getX(), choiceBounds(m_hoverChoice).getBottom() + 8.0f}, getLocalBounds().toFloat(), kMono, kTipScale);
        }
        if (m_hoverPatch >= 0) {
            static const char *const kPatchTip[4] = {"SAFE: a new sound that stays tame. Smaller ranges, gentle drive and resonance",
                                                     "REGULAR: a new sound, the same as RANDOM PATCH in the bar",
                                                     "WILD: a new sound with extreme settings. Can be loud and harsh",
                                                     "EXPORT MIDI: saves the selected pattern as a .mid file (accent = loud, slide = legato, tie = long note). Drag it into your DAW to play other synths"};
            lemus::panel::drawTooltip(g, tr(kPatchTip[m_hoverPatch]), {(m_hoverPatch == 3 ? reverbBounds() : patchBounds(m_hoverPatch)).getX(), (m_hoverPatch == 3 ? reverbBounds() : patchBounds(m_hoverPatch)).getBottom() + 6.0f}, getLocalBounds().toFloat(), kMono, kTipScale);
        }
        if (m_hoverDial >= 0) {
            auto tip = dialTip(kDials[size_t(m_hoverDial)].id);
            {   // the LFO speed knobs also say what is selected right now: the note value when synced, else the speed in Hz
                const char *hid = kDials[size_t(m_hoverDial)].id;
                const bool one = std::strcmp(hid, "lforate") == 0, two = std::strcmp(hid, "lfo2rate") == 0;
                if (one || two) {
                    auto *rp = m_proc.params().getParameter(hid);
                    auto *mp = m_proc.params().getParameter(one ? "lfomode" : "lfo2mode");
                    const float rv = rp ? rp->getValue() : 0.0f;
                    const juce::String now = (mp && mp->getValue() >= 0.5f)
                        ? juce::String("SYNCED TO TEMPO: ") + tb303::lfo::divisions[size_t(juce::jlimit(0, 15, juce::roundToInt(rv * 15.0f)))].label
                        : juce::String("FREE RUNNING: ") + juce::String(0.07 * std::pow(20000.0 / 0.07, double(rv)), 2) + " Hz";
                    tip = "NOW " + now + ".  " + tip;
                }
            }
            if (tip.isNotEmpty())
                lemus::panel::drawTooltip(g, tip, {dialX(m_hoverDial), dialY(m_hoverDial) + 46.0f}, getLocalBounds().toFloat(), kMono, kTipScale);
        }
    }

    void mouseMove(const juce::MouseEvent &e) override
    {
        { // NOTES: over the atom or the line, the notes show (only when there are some, and not while they are being written)
            const bool on = notesBounds().contains(e.position);
            if (on != m_hoverNotes) {
                m_hoverNotes = on;
                if (!m_notes.editing()) {
                    if (on && m_proc.projectNotes().isNotEmpty())
                        m_notes.show(m_proc.projectNotes(), false);
                    else if (!on)
                        m_notes.hide();
                }
                repaint(notesBounds().toNearestInt().expanded(4));
            }
        }
        int hp = -1;
        for (int i = 0; i < 3; ++i)
            if (patchBounds(i).contains(e.position)) hp = i;
        if (reverbBounds().contains(e.position)) hp = 3;
        if (hp != m_hoverPatch) {
            m_hoverPatch = hp;
            repaint();
        }
        {
            int hs = -1;
            if (m_page == 0)
                for (int sd = 0; sd < 2; ++sd)
                    if (waveSelArrow(sd).contains(e.position)) hs = sd;
            if (hs != m_hoverSel) {
                m_hoverSel = hs;
                repaint();
            }
            int hc = -1;
            for (int sd = 0; sd < 2; ++sd)
                if (scaleSelArrow(sd).contains(e.position)) hc = sd;
            if (scaleLockBounds().contains(e.position)) hc = 2;
            if (m_page == 4)
                for (int k = 0; k < 2; ++k)
                    if (polyBtnBounds(k).contains(e.position)) hc = 3 + k;
            if (hc != m_hoverScale) {
                m_hoverScale = hc;
                repaint();
            }
        }
        int hc = -1;
        for (int i = 0; i < 17; ++i)
            if (choicePage(i) == m_page && choiceBounds(i).contains(e.position)) hc = i;
        if (hc != m_hoverChoice) {
            m_hoverChoice = hc;
            repaint();
        }
        const int d = dialAt(e.position);
        if (d != m_hoverDial) {
            m_hoverDial = d;
            repaint();
        }
    }
    void mouseExit(const juce::MouseEvent &) override
    {
        if (m_hoverNotes) {
            m_hoverNotes = false;
            if (!m_notes.editing())
                m_notes.hide();
            repaint();
        }
        if (m_hoverPatch != -1 || m_hoverChoice != -1 || m_hoverSel != -1 || m_hoverScale != -1) {
            m_hoverSel = -1;
            m_hoverScale = -1;
            m_hoverPatch = -1;
            m_hoverChoice = -1;
            repaint();
        }
        if (m_hoverDial != -1) {
            m_hoverDial = -1;
            repaint();
        }
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        const auto p = e.position;
        if (notesBounds().contains(p)) { // open the notes for writing (it can cover the drawer until ENTER)
            m_notes.show(m_proc.projectNotes(), true);
            repaint();
            return;
        }
        if (m_notes.editing()) { // a click anywhere else keeps what was typed and closes the box
            m_notes.focusLost(juce::Component::focusChangedByMouseClick);
        }
        if (closeBounds().contains(p)) {
            if (m_close) m_close();
            return;
        }
        if (reverbBounds().contains(p)) { // EXPORT MIDI
            if (onExportMidi) onExportMidi();
            return;
        }
        for (int i = 0; i < 3; ++i)
            if (patchBounds(i).contains(p)) {
                m_pressPatch = i;
                m_proc.pressPatch(i == 0 ? 2 : i == 2 ? 1 : 0); // SAFE = 2, REGULAR = 0, WILD = 1
                repaint();
                return;
            }
        for (int i = 0; i < kTabCount; ++i)
            if (tabBounds(i).contains(p)) {
                m_page = i;
                m_hoverDial = -1;
                repaint();
                return;
            }
        if (m_page == 0)
            for (int k = 0; k < 2; ++k)
                if (arpPillBounds(k).contains(p)) {
                    toggle(k == 0 ? "arplatch" : "arptwo");
                    repaint();
                    return;
                }
        if (m_page == 4)
            for (int k = 0; k < 2; ++k)
                if (polyBtnBounds(k).contains(p)) {
                    toggle(k == 0 ? "arptwo" : "seqtwo");
                    repaint();
                    return;
                }
        if (scaleLockBounds().contains(p)) {
            toggle("scalelock");
            repaint();
            return;
        }
        for (int sd = 0; sd < 2; ++sd)
            if (scaleSelArrow(sd).contains(p)) {
                stepScale(sd == 0 ? -1 : 1);
                return;
            }
        if (m_page == 0)
            for (int sd = 0; sd < 2; ++sd)
                if (waveSelArrow(sd).contains(p)) {
                    stepWave(sd == 0 ? -1 : 1);
                    return;
                }
        if (m_page == 0 && toggleBounds().contains(p)) {
            setSyncPos((syncPos() + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 2 : 1)) % 3);
            repaint();
            return;
        }
        for (int i = 0; i < 17; ++i) {
            if (choicePage(i) == m_page && choiceBounds(i).contains(p)) {
                cycleChoice(i, e.mods.isRightButtonDown() || e.mods.isShiftDown() ? -1 : 1);
                if (i == 9) { // landing on FILE with none loaded: choose one now
                    auto *tp = m_proc.params().getParameter("microtune");
                    if (tp && juce::roundToInt(tp->getValue() * float(tb303::tuningCount())) == tb303::tuningCount() && !m_proc.tuningFileLoaded())
                        chooseTuningFile();
                }
                repaint();
                return;
            }
        }
        if (m_page == 0 && tableBounds().contains(p)) { // CLEAR, or anywhere else on the box: choose a file
            if (m_proc.wavetable() != nullptr && tableClearBounds().expanded(4.0f).contains(p)) {
                m_proc.clearWavetable();
                if (auto *up = m_proc.params().getParameter("userwave"))
                    up->setValueNotifyingHost(0.0f);
                m_tableMsg = {};
            } else {
                m_chooser = std::make_unique<juce::FileChooser>("Choose a wavetable (.wav)", juce::File(), "*.wav");
                m_chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                       [this](const juce::FileChooser &c) {
                                           if (c.getResult().existsAsFile())
                                               loadTable(c.getResult());
                                       });
            }
            repaint();
            return;
        }
        const int dial = dialAt(p);
        if (dial >= 0) {
            m_dragDial = dial;
            m_dragStart = p;
            if (auto *parameter = m_proc.params().getParameter(kDials[size_t(dial)].id)) {
                m_dragStartValue = parameter->getValue();
                parameter->beginChangeGesture();
            }
        }
    }

    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (m_dragDial < 0) return;
        const float delta = (m_dragStart.y - e.position.y) * 0.004f
                          + (e.position.x - m_dragStart.x) * 0.0012f;
        float value = m_dragStartValue + delta;
        if (e.mods.isShiftDown() && std::strcmp(kDials[size_t(m_dragDial)].id, "subfinetune") == 0) {
            auto *sync = m_proc.params().getParameter("subsync");
            value = subFineSemitone(juce::jlimit(0.0f, 1.0f, value), sync && sync->getValue() > 0.5f);
        }
        setValue(kDials[size_t(m_dragDial)].id, snapCentred(kDials[size_t(m_dragDial)].id, value, e.mods.isShiftDown()));
        repaint();
    }

    void mouseUp(const juce::MouseEvent &) override
    {
        if (m_pressPatch != -1) {
            m_pressPatch = -1;
            repaint();
        }
        if (m_dragDial >= 0) {
            if (auto *parameter = m_proc.params().getParameter(kDials[size_t(m_dragDial)].id))
                parameter->endChangeGesture();
        }
        m_dragDial = -1;
    }

    void mouseDoubleClick(const juce::MouseEvent &e) override
    {
        const int dial = dialAt(e.position);
        if (dial >= 0) {
            if (auto *parameter = m_proc.params().getParameter(kDials[size_t(dial)].id))
                parameter->setValueNotifyingHost(parameter->getDefaultValue());
            repaint();
        }
    }

    void mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &wheel) override
    {
        const int dial = dialAt(e.position);
        if (dial < 0) return;
        const char *id = kDials[size_t(dial)].id;
        if (auto *parameter = m_proc.params().getParameter(id)) {
            parameter->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f,
                parameter->getValue() + wheel.deltaY * (e.mods.isShiftDown() ? 0.02f : 0.08f)));
            repaint();
        }
    }

private:
    juce::Image m_mark; // the DNA helix, drawn top-left
    juce::Image m_wave; // the faint waveform texture behind the controls
    juce::Image m_bust; // the alien bust, drawn at the right of the first row
    struct Dial { const char *id; const char *label; int page, row, col; };
    // The drawer is split into four pages (tabs) so each one is small enough to take in at a glance:
    // 0 SOUND (oscillator and filter), 1 MODULATION (both LFOs and pitch envelope), 2 ENVELOPES (aux
    // envelope, amplifier, attacks), 3 TRIM (the board's hardware trimmers). Each page has its own grid.
    static constexpr std::array<Dial, 47> kDials {{
        {"env2attack", "ENV 2 ATTACK", 2, 0, 4}, {"env2decay", "ENV 2 DECAY", 2, 0, 5}, {"env2depth", "ENV 2 DEPTH", 2, 0, 6},
        {"reverbmix", "REVERB MIX", 1, 1, 4},
        {"lfo3rate", "LFO 3 RATE", 1, 1, 5}, {"lfo3depth", "LFO 3 DEPTH", 1, 1, 6},
        {"subwavemorph", "SUB WAVE", 0, 0, 0}, {"sublevel", "SUB LEVEL", 0, 0, 1}, {"subfinetune", "SUB FINE", 0, 0, 2},
        {"fmwavemorph", "FM WAVE", 0, 0, 3}, {"keytrack", "KEY TRACK", 0, 0, 4}, {"sidpw", "SID PULSE", 0, 0, 5}, {"userlevel", "USER LEVEL", 0, 0, 6}, {"wavepos", "TABLE POS", 0, 1, 5}, {"drivetight", "DIST TIGHT", 0, 1, 6}, {"unisonvoices", "UNISON VOICES", 1, 1, 0}, {"delaytime", "DELAY TIME", 1, 1, 1}, {"delayfeedback", "DELAY FDBK", 1, 1, 2}, {"delaymix", "DELAY MIX", 1, 1, 3},
        {"filterfm", "FILTER FM", 0, 1, 0}, {"feedback", "FEEDBACK", 0, 1, 1}, {"overdrive", "DISTORTION", 0, 1, 2},
        {"delayintensity", "DLY INTENSITY", 0, 1, 3}, {"accentdecay", "ACCENT DECAY", 0, 1, 4},
        {"lforate", "LFO RATE", 1, 0, 0}, {"lfodepth", "LFO DEPTH", 1, 0, 1},
        {"lfo2rate", "LFO2 RATE", 1, 0, 2}, {"lfo2depth", "LFO2 DEPTH", 1, 0, 3},
        {"pitchenv", "MAIN PITCH", 1, 0, 4}, {"subpitchenv", "SUB PITCH", 1, 0, 5},
        {"auxattack", "AUX ATTACK", 2, 0, 0}, {"auxdecay", "AUX DECAY", 2, 0, 1}, {"auxfilter", "AUX FILTER", 2, 0, 2}, {"auxvca", "AUX VCA", 2, 0, 3},
        {"softattack", "SOFT ATTACK", 2, 1, 2}, {"vcarelease", "VCA RELEASE", 2, 1, 3}, {"velocitydepth", "VELOCITY", 2, 1, 4}, {"slidetime", "SLIDE TIME", 2, 1, 5},
        {"vcaattack", "VCA ATTACK", 2, 1, 0}, {"vcfattack", "VCF ATTACK", 2, 1, 1},
        {"tm1", "TM1 TEMPO", 3, 0, 0}, {"tm2", "TM2 INT", 3, 0, 1}, {"tm3", "TM3 FREQ", 3, 0, 2}, {"tm4", "TM4 TUNE", 3, 0, 3},
        {"tm5", "TM5 WIDTH", 3, 0, 4}, {"tm6", "TM6 CV OUT", 3, 0, 5}, {"fullcutoff", "VR3 CUT OFF", 3, 0, 6}
    }};
    static constexpr float kGridX = 28.0f, kPitchX = 114.0f, kRowY = 266.0f, kPitchY = 132.0f;
    static constexpr float kDialScale = 1.33f; // the drawer's knobs are a third bigger than the panel's, to tweak by hand

    TB303Processor &m_proc;
    CloseCallback m_close;
public:
    std::function<void()> onExportMidi; // set by the panel: EXPORT MIDI now lives in the drawer
private:
    int m_dragDial = -1;
    int m_hoverDial = -1; // the knob under the mouse: its hover text is drawn
    int m_pressPatch = -1; // the pill held down
    int m_hoverChoice = -1; // the dropdown under the mouse: its hover text is drawn
    int m_hoverScale = -1;
    int m_hoverSel = -1; // the factory-wave arrow under the mouse
    int m_hoverPatch = -1; // the SAFE / REGULAR / WILD pill under the mouse
    juce::Point<float> m_dragStart;
    float m_dragStartValue = 0.0f;
    bool m_dropOver = false;
    juce::String m_tableMsg;
    std::unique_ptr<juce::FileChooser> m_chooser;

    juce::Rectangle<float> reverbBounds() const { return {getWidth() - 542.0f, 14.0f, 92.0f, 30.0f}; } // left of SAFE
    // NOTES: on the REVERB pill's row (y 14 to 44), the atom as tall as the pill, the pair centred in the room between the DNA title
    // and REVERB.
    static constexpr int kNotesGap = 10;
    static constexpr int kAtom = 24; // the atom's box (20% under its first size)
    int notesW() const { return kAtom + kNotesGap + juce::roundToInt(notes::width("NOTES?_", notes::kLabel)); }
    int notesX() const // a couple of millimetres after EXTENDED VOICE CONTROLS, on its line
    {
        const juce::Font f(juce::FontOptions(uiFamily(), 11.0f, juce::Font::plain));
        return 79 + juce::roundToInt(juce::GlyphArrangement::getStringWidth(f, tr("EXTENDED VOICE CONTROLS"))) + 12;
    }
    static constexpr int kNotesY = 28; // the atom and NOTES sit on the EXTENDED VOICE CONTROLS baseline // the atom's top: its middle on the EXTENDED VOICE CONTROLS line
    juce::Rectangle<int> atomBounds() const { return {notesX(), kNotesY, kAtom, kAtom}; }
    juce::Rectangle<float> notesBounds() const { return juce::Rectangle<int>(notesX(), kNotesY, notesW(), kAtom).toFloat(); }
    float notesTextX() const { return float(notesX() + kAtom + kNotesGap); }
    void resized() override // the box opens under NOTES, centred on it, kept inside the drawer
    {
        const int w = notes::Pop::widthFor();
        const int x = juce::jlimit(8, juce::jmax(8, getWidth() - w - 8), juce::roundToInt(notesBounds().getCentreX()) - w / 2);
        m_notes.setBounds(x, 52, w, notes::Pop::heightFor());
    }
    notes::Pop m_notes;
    bool m_hoverNotes = false;
    juce::Rectangle<float> closeBounds() const { return {getWidth() - 120.0f, 14.0f, 92.0f, 30.0f}; }
    juce::Rectangle<float> patchBounds(int i) const { return {getWidth() - 442.0f + float(i) * 100.0f, 14.0f, 92.0f, 30.0f}; } // three pills left of CLOSE
    void timerCallback() override
    {
        repaint(scopeBounds().expanded(2).toNearestInt());
        if (m_page == 0) { // the user wave moves with its LFOs: redraw the table only when the frame has moved
            const float live = m_proc.shownWavePos();
            if (live >= 0.0f && std::abs(live * m_tableFrames - m_tableShownPos) > 0.01f)
                repaint(tableBounds().expanded(2).toNearestInt());
        }
        if (m_proc.projectNotes().isEmpty() && ++m_notesTick % 15 == 0) // the empty prompt's dash blinks
            repaint(notesBounds().toNearestInt().expanded(4));
    }
    int m_notesTick = 0;

    // The scope fills whatever room the open tab leaves free.
    // The USER WAVETABLE box, just above the scope.
    float m_tableShownPos = 0.0f, m_tableFrames = 1.0f; // last frame position drawn (in frames) and the table's frames-1
    juce::Rectangle<float> tableBounds() const { return {832.0f, 210.0f, 340.0f, 100.0f}; }
    // The factory-wave selector: a back / forward pair either side of the table's name, in the strip above the box.
    // The scale the RANDOM / WILD / SAFE pattern buttons draw from: a back-and-forth selector on the tab row, on every page.
    juce::Rectangle<float> scaleSelBounds() const { return {712.0f, 68.0f, 216.0f, 32.0f}; }
    juce::Rectangle<float> scaleSelArrow(int side) const { auto r = scaleSelBounds(); return side == 0 ? r.removeFromLeft(32.0f) : r.removeFromRight(32.0f); }
    juce::Rectangle<float> arpPillBounds(int k) const { return k == 0 ? juce::Rectangle<float>(704.0f, 113.0f, 50.0f, 17.0f) : juce::Rectangle<float>(758.0f, 113.0f, 58.0f, 17.0f); }
    juce::Rectangle<float> polyBtnBounds(int k) const { return {28.0f + 300.0f * float(k), 112.0f, 280.0f, 44.0f}; }
    juce::Rectangle<float> scaleLockBounds() const { return {940.0f, 68.0f, 112.0f, 32.0f}; }
    bool scaleLockOn() const { auto *q = m_proc.params().getParameter("scalelock"); return q != nullptr && q->getValue() > 0.5f; }
    int scaleIndex() const { return juce::jlimit(0, tb303::scaleCount() - 1, juce::roundToInt((m_proc.params().getParameter("patscale") != nullptr ? m_proc.params().getParameter("patscale")->getValue() : 0.0f) * float(tb303::scaleCount() - 1))); }
    void drawScaleSel(juce::Graphics &g)
    {
        const auto r = scaleSelBounds();
        g.setColour(juce::Colour(skin::kKnobFace));
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(juce::Colour(skin::kText));
        g.drawRoundedRectangle(r, 3.0f, 1.0f);
        for (int side = 0; side < 2; ++side) {
            const auto a = scaleSelArrow(side);
            g.setColour(m_hoverScale == side ? juce::Colour(skin::kOrange) : boxArrow());
            g.drawLine(side == 0 ? a.getRight() : a.getX(), r.getY() + 5.0f, side == 0 ? a.getRight() : a.getX(), r.getBottom() - 5.0f, 0.6f);
            const float cx = a.getCentreX(), cy = a.getCentreY(), d = 6.0f, sg = side == 0 ? -1.0f : 1.0f;
            juce::Path tri;
            tri.addTriangle(cx + sg * d * 0.6f, cy, cx - sg * d * 0.4f, cy - d, cx - sg * d * 0.4f, cy + d);
            g.fillPath(tri);
        }
        const auto mid = r.reduced(34.0f, 0.0f);
        g.setColour(boxInk());
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 10.5f, juce::Font::bold)));
        g.drawText(tb303::scaleAt(scaleIndex()).name, mid.withTrimmedBottom(12.0f), juce::Justification::centred);
        g.setColour(boxHint());
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 9.0f, juce::Font::plain)));
        g.drawText("PATTERN SCALE  " + juce::String(scaleIndex() + 1) + " / " + juce::String(tb303::scaleCount()), mid.withTrimmedTop(18.0f), juce::Justification::centred);
        { // SEQ LOCK: the internal sequencer's notes follow the scale too
            const auto lr = scaleLockBounds();
            const bool on = scaleLockOn(), hot = m_hoverScale == 2;
            g.setColour(on ? juce::Colour(skin::kOrange) : juce::Colour(skin::kKnobFace));
            g.fillRoundedRectangle(lr, 3.0f);
            g.setColour(hot ? juce::Colour(skin::kOrange) : boxArrow());
            g.drawRoundedRectangle(lr, 3.0f, 1.0f);
            g.setColour(on ? juce::Colour(skin::kCase) : boxInk());
            g.setFont(juce::Font(juce::FontOptions(uiFamily(), 10.5f, juce::Font::bold)));
            g.drawText(on ? "SEQ LOCK: ON" : "SEQ LOCK: OFF", lr.withTrimmedBottom(10.0f), juce::Justification::centred);
            g.setFont(juce::Font(juce::FontOptions(uiFamily(), 8.5f, juce::Font::plain)));
            g.drawText("SEQUENCER IN SCALE", lr.withTrimmedTop(18.0f), juce::Justification::centred);
        }
        if (m_hoverScale == 2)
            lemus::panel::drawTooltip(g, tr("SEQ LOCK: ON makes the internal sequencer play only the notes of the PATTERN SCALE: any note outside it moves to the nearest scale note. The scale starts on the pattern's own root (C), so a MIDI transpose moves the whole scale with it. OFF plays the pattern exactly as written. Keys you play are never changed"), {lr0().getX() - 120.0f, lr0().getBottom() + 8.0f}, getLocalBounds().toFloat(), kMono, kTipScale);
    }
    juce::Rectangle<float> lr0() const { return scaleLockBounds(); }
    void stepScale(int dir)
    {
        const int n = tb303::scaleCount();
        if (auto *q = m_proc.params().getParameter("patscale"))
            q->setValueNotifyingHost(float((scaleIndex() + dir + n) % n) / float(n - 1));
        repaint();
    }
    juce::Rectangle<float> waveSelBounds() const { return {832.0f, 156.0f, 176.0f, 32.0f}; }
    juce::Rectangle<float> waveSelArrow(int side) const { auto r = waveSelBounds(); return side == 0 ? r.removeFromLeft(32.0f) : r.removeFromRight(32.0f); }
    void drawWaveSel(juce::Graphics &g)
    {
        const auto r = waveSelBounds();
        const int cur = m_proc.factoryIndex();
        g.setColour(juce::Colour(skin::kKnobFace));
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(juce::Colour(skin::kText));
        g.drawRoundedRectangle(r, 3.0f, 1.0f);
        for (int side = 0; side < 2; ++side) {
            const auto a = waveSelArrow(side);
            const bool hot = m_hoverSel == side;
            g.setColour(hot ? juce::Colour(skin::kOrange) : boxArrow());
            g.drawLine(side == 0 ? a.getRight() : a.getX(), r.getY() + 5.0f, side == 0 ? a.getRight() : a.getX(), r.getBottom() - 5.0f, 0.6f);
            const float cx = a.getCentreX(), cy = a.getCentreY(), d = 6.0f, s = side == 0 ? -1.0f : 1.0f;
            juce::Path tri;
            tri.addTriangle(cx + s * d * 0.6f, cy, cx - s * d * 0.4f, cy - d, cx - s * d * 0.4f, cy + d);
            g.fillPath(tri);
        }
        const auto mid = r.reduced(34.0f, 0.0f);
        g.setColour(boxInk());
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 10.5f, juce::Font::bold)));
        g.drawText(cur >= 0 ? m_proc.factoryName(cur) : juce::String("FACTORY WAVES"), mid.withTrimmedBottom(12.0f), juce::Justification::centred);
        g.setColour(boxHint());
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 9.0f, juce::Font::plain)));
        g.drawText(cur >= 0 ? juce::String(cur + 1) + " / " + juce::String(m_proc.factoryCount()) : juce::String("CLICK AN ARROW"), mid.withTrimmedTop(18.0f), juce::Justification::centred);
    }
    void stepWave(int dir)
    {
        const int n = m_proc.factoryCount(), cur = m_proc.factoryIndex();
        m_proc.loadFactoryTable(cur < 0 ? (dir > 0 ? 0 : n - 1) : (cur + dir + n) % n);
        if (auto *p = m_proc.params().getParameter("userwave")) // choosing a table is asking for it: the USER WAVE switch goes on
            p->setValueNotifyingHost(1.0f);
        m_tableMsg = {};
        repaint();
    }
    juce::Rectangle<float> tableClearBounds() const { return {1152.0f - 62.0f, 214.0f, 56.0f, 16.0f}; }
    void drawTable(juce::Graphics &g, juce::Rectangle<float> boxF)
    {
        namespace px = lemus::pixel;
        const auto box = boxF.toNearestInt();
        const auto table = m_proc.wavetable();
        const bool light = skin::invertArt;
        px::drawBox(g, box, 2, px::black, m_dropOver ? juce::Colour(skin::kOrange) : px::white);
        const auto in = box.reduced(6);
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 10.0f, juce::Font::bold)));
        g.setColour(juce::Colour(skin::kOrange));
        g.drawText("USER WAVETABLE", in.getX() + 2, in.getY(), 140, 14, juce::Justification::centredLeft);
        const auto area = juce::Rectangle<int>(in.getX() + 2, in.getY() + 17, in.getWidth() - 4, in.getHeight() - 19);
        const juce::Colour ink = juce::Colour(light ? 0xff202020 : 0xffffffff);
        if (table == nullptr || !table->valid()) {
            g.setColour(juce::Colour(0xff9a9a9a));
            g.drawText("EMPTY", in.getRight() - 62, in.getY(), 60, 14, juce::Justification::centredRight);
            // a dashed frame
            g.setColour(juce::Colour(0xff6a6a6a));
            for (int x = area.getX(); x < area.getRight(); x += 8) {
                g.fillRect(x, area.getY(), juce::jmin(4, area.getRight() - x), 1);
                g.fillRect(x, area.getBottom() - 1, juce::jmin(4, area.getRight() - x), 1);
            }
            for (int y = area.getY(); y < area.getBottom(); y += 8) {
                g.fillRect(area.getX(), y, 1, juce::jmin(4, area.getBottom() - y));
                g.fillRect(area.getRight() - 1, y, 1, juce::jmin(4, area.getBottom() - y));
            }
            g.setColour(ink);
            g.setFont(juce::Font(juce::FontOptions(uiFamily(), 11.0f, juce::Font::bold)));
            g.drawText(m_tableMsg.isNotEmpty() ? m_tableMsg : juce::String("DROP A .WAV FILE HERE"), area.withTrimmedBottom(20), juce::Justification::centred);
            g.setColour(juce::Colour(0xff9a9a9a));
            g.setFont(juce::Font(juce::FontOptions(uiFamily(), 9.5f, juce::Font::plain)));
            g.drawText("or click to choose one. Serum-style tables work, up to 64 frames", area.withTrimmedTop(area.getHeight() - 28), juce::Justification::centred);
            return;
        }
        g.setColour(juce::Colour(0xff9a9a9a));
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 9.5f, juce::Font::plain)));
        g.drawText(juce::String(table->name()).toUpperCase().substring(0, 22) + "  " + juce::String(table->frames()) + (table->frames() == 1 ? " FRAME" : " FRAMES"),
                   in.getX() + 120, in.getY(), in.getWidth() - 190, 14, juce::Justification::centredRight);
        g.setColour(ink.withAlpha(0.8f));
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 9.5f, juce::Font::bold)));
        g.drawText("CLEAR", tableClearBounds().toNearestInt(), juce::Justification::centredRight);
        // centre line, then the frames: the others faint, the one WAVE POS points at bright (between two frames it blends them)
        g.setColour(juce::Colour(light ? 0xffb8b8b8 : 0xff2e2e2e));
        g.fillRect(area.getX(), area.getCentreY(), area.getWidth(), 1);
        const int n = table->frames();
        m_tableFrames = float(juce::jmax(1, n - 1));
        auto frameLine = [&](auto sampleAt, juce::Colour c, float thick) {
            juce::Path path;
            const float half = float(area.getHeight()) * 0.5f - 2.0f;
            for (int k = 0; k <= area.getWidth(); ++k) {
                const float x = float(area.getX() + k);
                const float y = float(area.getCentreY()) - half * sampleAt(float(k) / float(area.getWidth()));
                if (k == 0) path.startNewSubPath(x, y);
                else path.lineTo(x, y);
            }
            g.setColour(c);
            g.strokePath(path, juce::PathStrokeType(thick));
        };
        const int step = juce::jmax(1, n / 12);
        for (int f = 0; f < n; f += step)
            frameLine([&](float u) { return table->shape(f, juce::jmin(2047, int(u * 2048.0f))); }, ink.withAlpha(0.14f), 1.0f);
        // Where the frame really is: the knob plus any LFO moving it, as the voice reports it (the knob alone while silent)
        const float live = m_proc.shownWavePos();
        const float knobPos = m_proc.params().getParameter("wavepos")->getValue();
        const float fp = float(juce::jlimit(0.0f, 1.0f, (live >= 0.0f && m_proc.params().getParameter("userwave")->getValue() > 0.5f) ? live : knobPos)) * float(n - 1);
        m_tableShownPos = fp;
        const int f0 = int(fp), f1 = juce::jmin(n - 1, f0 + 1);
        const float ft = fp - float(f0);
        frameLine([&](float u) {
            const int i = juce::jmin(2047, int(u * 2048.0f));
            return table->shape(f0, i) + ft * (table->shape(f1, i) - table->shape(f0, i));
        }, ink, 1.6f);
    }
    juce::Rectangle<float> scopeBounds() const
    {
        return {832.0f, 318.0f, 340.0f, 130.0f}; // the bottom-right corner, the same on every tab
    }

    // A larger, more lifelike version of the bar's tracker scope: the same black box, white outline and thin
    // white trace, now with a graticule, a soft phosphor glow under the line and a trigger marker.
    void drawScope(juce::Graphics &g, juce::Rectangle<float> boxF)
    {
        namespace px = lemus::pixel;
        const auto box = boxF.toNearestInt();
        px::drawBox(g, box, 2, px::black, px::white);
        const auto in = box.reduced(5);
        const bool light = skin::invertArt;
        const juce::Colour grid = juce::Colour(light ? 0xffb8b8b8 : 0xff2e2e2e), gridHi = juce::Colour(light ? 0xff8a8a8a : 0xff4a4a4a);
        const int cols = 10, rows = 6;
        for (int i = 1; i < cols; ++i) {
            g.setColour(i == cols / 2 ? gridHi : grid);
            g.fillRect(in.getX() + in.getWidth() * i / cols, in.getY(), 1, in.getHeight());
        }
        for (int j = 1; j < rows; ++j) {
            g.setColour(j == rows / 2 ? gridHi : grid);
            g.fillRect(in.getX(), in.getY() + in.getHeight() * j / rows, in.getWidth(), 1);
        }
        g.setColour(gridHi); // fine ticks along the centre lines, as on a real graticule
        const int cy = in.getCentreY(), cx = in.getCentreX();
        for (int i = 0; i <= cols * 5; ++i)
            g.fillRect(in.getX() + in.getWidth() * i / (cols * 5), cy - 2, 1, 5);
        for (int j = 0; j <= rows * 5; ++j)
            g.fillRect(cx - 2, in.getY() + in.getHeight() * j / (rows * 5), 5, 1);
        g.setColour(juce::Colour(skin::kText).withAlpha(0.8f));
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 10.0f, juce::Font::bold)));
        g.drawText("SCOPE", in.getX() + 4, in.getY() + 2, 60, 12, juce::Justification::centredLeft);

        float s[2048];
        const int n = m_proc.scopeSnapshot(s, 2048);
        double mean = 0;
        for (int i = 0; i < n; ++i) mean += s[i];
        mean /= juce::jmax(1, n);
        float peak = 0.0f;
        for (int i = 0; i < n; ++i) peak = juce::jmax(peak, std::abs(s[i] - float(mean)));
        const juce::Colour trace = juce::Colour(light ? 0xff202020 : 0xffffffff);
        if (peak < 1.0e-4f) {
            g.setColour(trace.withAlpha(0.35f));
            g.fillRect(in.getX(), cy, in.getWidth(), 1);
            return;
        }
        int i0 = 0; // a rising crossing, so a steady note holds still
        for (int i = 1; i < n / 2; ++i)
            if (s[i - 1] < mean && s[i] >= mean) { i0 = i; break; }
        const float gain = (float(in.getHeight()) * 0.5f - 3.0f) / juce::jmax(peak, 0.05f);
        const int span = juce::jmin(n - i0, 1024);
        juce::Path line;
        for (int k = 0; k < in.getWidth(); ++k) {
            const float pos = float(i0) + float(k) * float(span - 1) / float(juce::jmax(1, in.getWidth() - 1));
            const int a = int(pos);
            const float f = pos - float(a), v = s[a] + (s[juce::jmin(n - 1, a + 1)] - s[a]) * f - float(mean);
            const float y = juce::jlimit(float(in.getY() + 1), float(in.getBottom() - 2), float(cy) - v * gain);
            if (k == 0) line.startNewSubPath(float(in.getX()), y);
            else line.lineTo(float(in.getX() + k), y);
        }
        g.setColour(trace.withAlpha(0.14f));   // the soft glow
        g.strokePath(line, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(trace.withAlpha(0.30f));
        g.strokePath(line, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(trace);
        g.strokePath(line, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(juce::Colour(skin::kOrange)); // the trigger marker
        juce::Path t; t.addTriangle(float(in.getX()), float(cy) - 4.0f, float(in.getX()), float(cy) + 4.0f, float(in.getX()) + 6.0f, float(cy));
        g.fillPath(t);
    }

    int m_page = 0;
    static constexpr int kTabCount = 5;
    static const char *tabName(int i) { static const char *n[kTabCount] = {"SOUND", "MODULATION", "ENVELOPES", "TRIM", "POLY"}; return n[i]; }
    juce::Rectangle<float> tabBounds(int i) const { return {28.0f + 134.0f * float(i), 68.0f, 128.0f, 32.0f}; }
    // Which page each option belongs to: SUB OCTAVE and SUB SYNC on SOUND, the LFO options on MODULATION.
    static int choicePage(int i) { return i == 2 || i == 5 || i == 6 || i == 8 || i == 9 || i == 11 ? 0 : i == 10 || i == 16 ? 2 : 1; }
    // LFO MODE, LFO DEST, SUB OCTAVE, LFO 2 DEST, LFO 2 MODE
    juce::Rectangle<float> choiceBounds(int i) const {
        if (choicePage(i) == 1) { // MODULATION: nine menus in a row, LFO 1, LFO 2, LFO 3, then the delay's
            static const int order[16] = {0, 1, -1, 3, 2, -1, -1, 7, -1, -1, -1, -1, 8, 4, 5, 6};
            return {28.0f + 118.0f * float(order[i]), 112.0f, 112.0f, 72.0f};
        }
        static const float xs[13] = {28.0f, 196.0f, 28.0f, 532.0f, 364.0f, 330.0f, 498.0f, 700.0f, 666.0f, 834.0f, 28.0f, 1016.0f, 866.0f};
        if (i == 16) return {196.0f, 112.0f, 150.0f, 72.0f}; // ENV 2 DEST, beside ENV LOOP
        if (i == 11) return {xs[i], 112.0f, 80.0f, 42.0f}; // beside the alien
        if (i == 9) return {xs[i], 112.0f, 176.0f, 42.0f}; // above FACTORY WAVES
        return {xs[i], 112.0f, 150.0f, 72.0f}; }
    juce::Rectangle<float> toggleBounds() const { return {196.0f, 112.0f, 110.0f, 72.0f}; }
    static float dialX(int i) { return kGridX + kPitchX * (0.5f + float(kDials[size_t(i)].col)); }
    static float dialY(int i) { return kRowY + kPitchY * float(kDials[size_t(i)].row); }
    juce::Rectangle<float> dialCell(int i) const { return {dialX(i) - kPitchX * 0.5f, dialY(i) - 62.0f, kPitchX, kPitchY}; }
    juce::Point<float> dialCentre(int i) const { return {dialX(i), dialY(i)}; }

    // A fine orange bracket over a group of columns, the group's name set into it: the path the
    // knobs below it act on.
    void drawBracket(juce::Graphics &g, int row, int col0, int cols, const juce::String &titleIn, juce::Colour orange)
    {
        const juce::String title = tr(titleIn);
        const float x0 = kGridX + kPitchX * float(col0) + 5.0f, x1 = kGridX + kPitchX * float(col0 + cols) - 5.0f;
        const float y = kRowY + kPitchY * float(row) - 62.0f;
        if (skin::variety != 0) { // by role: OSC / PITCH / UNISON / TABLE, VCF, ENV / AMP / ATTACK, LFO / DELAY / REVERB
            const int role = titleIn.startsWith("OSC") || titleIn.startsWith("PITCH") || titleIn.startsWith("UNISON") || titleIn.startsWith("TABLE") ? 0
                             : titleIn.startsWith("VCF") ? 1 : titleIn.startsWith("ENV") || titleIn.startsWith("AMP") || titleIn.startsWith("ATTACK") ? 2
                             : titleIn.startsWith("LFO") || titleIn.startsWith("DELAY") || titleIn.startsWith("REVERB") ? 3 : -1;
            if (role >= 0) orange = juce::Colour(skin::roleColour(role));
        }
        const juce::Font font(juce::FontOptions(uiFamily(), 12.5f, juce::Font::bold));
        juce::GlyphArrangement ga;
        ga.addLineOfText(font, title, 0.0f, 0.0f);
        const float tw = ga.getBoundingBox(0, -1, true).getWidth();
        g.setColour(orange);
        g.fillRect(x0, y, 10.0f, 1.0f);
        g.fillRect(x0 + 16.0f + tw + 6.0f, y, x1 - (x0 + 16.0f + tw + 6.0f), 1.0f);
        g.fillRect(x0, y, 1.0f, 8.0f);
        g.fillRect(x1 - 1.0f, y, 1.0f, 8.0f);
        g.setFont(font);
        g.drawText(title, juce::Rectangle<float>(x0 + 16.0f, y - 9.0f, tw + 6.0f, 18.0f), juce::Justification::centredLeft);
    }

    // The drawer's sections: each a bracket over its knobs. In a page they take the skin's four section colours in turn, so
    // neighbours always differ, and each knob's dot (and its EDITED mark) wears its section's colour.
    struct Bracket { int page, row, col0, cols; const char *title; };
    static constexpr Bracket kBrackets[] = {
        {0, 0, 0, 7, "OSC  OSCILLATOR PATH"}, {0, 1, 0, 5, "VCF  FILTER PATH"}, {0, 1, 5, 2, "TABLE  AND  TIGHT"},
        {1, 0, 0, 2, "LFO  MODULATION"}, {1, 0, 2, 2, "LFO 2  MODULATION"}, {1, 0, 4, 2, "PITCH ENV  MAIN / SUB"},
        {1, 1, 0, 1, "UNISON"}, {1, 1, 1, 3, "DELAY  ECHO"}, {1, 1, 4, 1, "REVERB"}, {1, 1, 5, 2, "LFO 3  AUX"},
        {2, 0, 0, 4, "ENV  AUX ENVELOPE"}, {2, 0, 4, 3, "ENV 2  ROUTABLE"}, {2, 1, 0, 2, "ATTACK  PAD SWEEPS"}, {2, 1, 2, 4, "AMP  AMPLIFIER PATH"},
        {3, 0, 0, 7, "TRIM  HARDWARE CALIBRATION"}};
    // Four section colours per skin, from its own palette (808: its key runs; FAUXNET: poppy, sky, wheat, lavender ...)
    static juce::Colour sectionColour(int n)
    {
        static const uint32_t pal[18][4] = {
            {0xffff8c1a, 0xff3ec9e0, 0xff9be34a, 0xffe85ab4}, // DNA BLACK
            {0xfff08a24, 0xffe8c25a, 0xff8fbf9a, 0xffc9a0dc}, // GRAPHITE
            {0xfff2b441, 0xff6fb6ff, 0xff7ed6a5, 0xfff28a8a}, // MIDNIGHT
            {0xffff6a2b, 0xffe3c27a, 0xffa9c48a, 0xffd99a7a}, // BONE
            {0xff4a90ff, 0xff4fd6e8, 0xffa0e36a, 0xffff8a5c}, // COBALT
            {0xff7dff2e, 0xffffe63a, 0xff3af0ff, 0xffff4fd8}, // ACID
            {0xffff9ccf, 0xff8fd3ff, 0xffb8f5a0, 0xffffd36e}, // COTTON CANDY (its drawer is black)
            {0xfff0482a, 0xffe8b84a, 0xff6fa88c, 0xffb58fd0}, // NIHON
            {0xffffb02e, 0xffff5a4c, 0xff6fd3ff, 0xff9be36a}, // WALDO
            {0xffe8553c, 0xff8fb8e8, 0xffe0c15a, 0xffb9a6d8}, // FAUXNET: poppy, sky, wheat, lavender
            {0xffff8c1a, 0xff3ec9e0, 0xff9be34a, 0xffe85ab4}, // DNA REAL
            {0xffe8941c, 0xff8fc1ea, 0xff6fe0a2, 0xfff2d35a}, // MC-202
            {0xffd9a233, 0xffe8692c, 0xfff3ead6, 0xff8fb9cc}, // MONO 79
            {0xfff2c21a, 0xffef7a1e, 0xffeeeae0, 0xff3c8fe6}, // POLY 82
            {0xffd2512a, 0xffe8b04a, 0xff7fb0d8, 0xff9ad08a}, // SILVERBOX
            {0xffff8c1a, 0xff4fd6e8, 0xff9be34a, 0xffe85ab4}, // PLEXI
            {0xffee7364, 0xfff6dc45, 0xff7fe08a, 0xffe85aa6}, // POP SHOP
            {0xffe5502f, 0xfff2903f, 0xfff4d064, 0xfff3f1ea}, // 808: the key runs
        };
        const int s = juce::jlimit(0, 17, lemus::pixel::skinIndex());
        juce::Colour c(pal[s][n & 3]);
        if (lemus::pixel::flipped()) c = c.darker(0.45f); // a light drawer: deeper shades so they read
        return c;
    }
    // The colour of the bracket a page's knob sits under (the skin's accent if none covers it).
    static juce::Colour colourAt(int page, int row, int col)
    {
        int n = 0;
        for (const auto &b : kBrackets) {
            if (b.page != page) continue;
            if (b.row == row && col >= b.col0 && col < b.col0 + b.cols) return page == 3 ? juce::Colour(skin::kOrange) : sectionColour(n);
            ++n;
        }
        return juce::Colour(skin::kOrange);
    }
    // EDITED: how many of a page's knobs are away from their defaults (shown on its tab)
    int editedOn(int page) const
    {
        int n = 0;
        for (const auto &d : kDials)
            if (d.page == page)
                if (auto *p = m_proc.params().getParameter(d.id); p != nullptr && std::abs(p->getValue() - p->getDefaultValue()) > 1e-3f) ++n;
        return n;
    }

    void drawSections(juce::Graphics &g)
    {
        int n = 0;
        for (const auto &b : kBrackets)
            if (b.page == m_page) {
                drawBracket(g, b.row, b.col0, b.cols, b.title, m_page == 3 ? juce::Colour(skin::kOrange) : sectionColour(n));
                ++n;
            }
        // (the old "double-click any knob" hint is gone from the header: it is in the help page under DBL-CLICK)
    }

    void drawSection(juce::Graphics &g, float x, const juce::String &text)
    {
        g.setColour(juce::Colour(skin::kOrange));
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 13.0f, juce::Font::bold)));
        g.drawText(text, x, 164.0f, 220.0f, 18.0f, juce::Justification::centredLeft);
    }

    void drawButton(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &text, bool active, bool hover)
    {
        g.setColour(active ? juce::Colour(skin::kText) : juce::Colour(skin::kKnobFace));
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(hover ? juce::Colours::white : juce::Colour(skin::kText));
        g.drawRoundedRectangle(r, 3.0f, 1.0f);
        g.setColour(active ? juce::Colour(skin::kCase) : boxInk()); // print on the knob-coloured face
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 12.0f, juce::Font::bold)));
        g.drawText(tr(text), r, juce::Justification::centred);
    }

    void drawChoice(juce::Graphics &g, int index, juce::Rectangle<float> r,
                    const juce::String &label, const juce::StringArray &items, float boxH = 36.0f, float labelH = 18.0f, float boxDy = 22.0f)
    {
        g.setColour(juce::Colour(skin::kText));
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 11.0f, juce::Font::bold)));
        g.drawText(tr(label), r.removeFromTop(labelH), juce::Justification::centredLeft);
        const char *id = index == 0 ? "lfomode" : index == 1 ? "lfodest" : index == 3 ? "lfo2dest" : index == 4 ? "lfo2mode" : index == 5 ? "driveshape" : index == 6 ? "envinvert" : index == 7 ? "delaysync" : index == 8 ? "arpmode" : index == 9 ? "microtune" : index == 10 ? "envloop" : index == 11 ? "wavelfo" : index == 12 ? "delaylfo" : index == 13 ? "lfo3wave" : index == 14 ? "lfo3mode" : index == 15 ? "lfo3dest" : index == 16 ? "env2dest" : "suboctave";
        auto *parameter = m_proc.params().getParameter(id);
        const int count = items.size();
        const int pos = parameter ? juce::jlimit(0, count - 1, juce::roundToInt(parameter->getValue() * float(count - 1))) : 0;
        const juce::Rectangle<float> box(r.getX(), r.getY() + boxDy, r.getWidth(), boxH);
        drawButton(g, box, tr(items[pos]), false, false);
        g.setColour(boxInk());
        juce::Path arrow;
        const float x = box.getRight() - 18.0f, y = box.getCentreY() - 1.0f;
        arrow.startNewSubPath(x - 5.0f, y - 2.0f);
        arrow.lineTo(x, y + 2.0f);
        arrow.lineTo(x + 5.0f, y - 2.0f);
        g.strokePath(arrow, juce::PathStrokeType(1.6f));
    }

    // SUB SYNC reads OFF / SOFT / HARD: "subsync" is on for both syncs, "softsync" picks the soft one.
    int syncPos() const
    {
        auto *on = m_proc.params().getParameter("subsync");
        auto *soft = m_proc.params().getParameter("softsync");
        if (!on || on->getValue() <= 0.5f)
            return 0;
        return soft && soft->getValue() > 0.5f ? 1 : 2;
    }
    void setSyncPos(int pos)
    {
        if (auto *on = m_proc.params().getParameter("subsync"))
            on->setValueNotifyingHost(pos > 0 ? 1.0f : 0.0f);
        if (auto *soft = m_proc.params().getParameter("softsync"))
            soft->setValueNotifyingHost(pos == 1 ? 1.0f : 0.0f);
    }
    void drawSyncChoice(juce::Graphics &g, juce::Rectangle<float> r)
    {
        static const char *const names[3] = {"OFF", "SOFT", "HARD"};
        g.setColour(juce::Colour(skin::kText));
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 11.0f, juce::Font::bold)));
        g.drawText(tr("SUB SYNC"), r.removeFromTop(18.0f), juce::Justification::centredLeft);
        const juce::Rectangle<float> box(r.getX(), r.getY() + 22.0f, r.getWidth(), 36.0f);
        drawButton(g, box, tr(names[syncPos()]), false, false);
        g.setColour(boxInk());
        juce::Path arrow;
        const float x = box.getRight() - 18.0f, y = box.getCentreY() - 1.0f;
        arrow.startNewSubPath(x - 5.0f, y - 2.0f);
        arrow.lineTo(x, y + 2.0f);
        arrow.lineTo(x + 5.0f, y - 2.0f);
        g.strokePath(arrow, juce::PathStrokeType(1.6f));
    }

    void drawToggle(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &label, const char *id)
    {
        auto *parameter = m_proc.params().getParameter(id);
        const bool on = parameter && parameter->getValue() > 0.5f;
        g.setColour(juce::Colour(skin::kText));
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 11.0f, juce::Font::bold)));
        g.drawText(tr(label), r.removeFromTop(18.0f), juce::Justification::centredLeft);
        const juce::Rectangle<float> box(r.getX(), r.getY() + 28.0f, 22.0f, 22.0f);
        g.setColour(juce::Colour(skin::kKnobFace));
        g.fillRoundedRectangle(box, 3.0f);
        g.setColour(juce::Colour(skin::kText));
        g.drawRoundedRectangle(box, 3.0f, 1.0f);
        if (on) {
            g.setColour(boxInk());
            g.drawLine(box.getX() + 5.0f, box.getCentreY(), box.getX() + 9.0f, box.getBottom() - 5.0f, 2.0f);
            g.drawLine(box.getX() + 9.0f, box.getBottom() - 5.0f, box.getRight() - 4.0f, box.getY() + 5.0f, 2.0f);
        }
        g.setColour(juce::Colour(skin::kText));
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 12.0f, juce::Font::bold)));
        g.drawText(tr(on ? "ON" : "OFF"), box.getRight() + 10.0f, box.getY(), 60.0f, box.getHeight(),
                   juce::Justification::centredLeft);
    }

    void drawDial(juce::Graphics &g, int i)
    {
        const auto c = dialCentre(i);
        auto *parameter = m_proc.params().getParameter(kDials[size_t(i)].id);
        const float value = parameter ? parameter->getValue() : 0.0f;

        g.setColour(juce::Colour(skin::kText));
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 11.5f, juce::Font::bold)));
        g.drawText(tr(kDials[size_t(i)].label), c.x - 57.0f, c.y - 55.0f, 114.0f, 16.0f, juce::Justification::centred);

        // Fine printed scale and a square zero marker, as on the panel's flat knobs.
        for (int k = 0; k <= 10; ++k) {
            if (k == 5) continue;
            const float tickSpan = skin::real ? 120.0f : 150.0f; // the photo knob turns about 240 degrees
            const float a = juce::degreesToRadians(-tickSpan + (tickSpan / 5.0f) * k);
            const float r0 = 21.0f * kDialScale, r1 = 23.5f * kDialScale;
            g.drawLine(c.x + r0 * std::sin(a), c.y - r0 * std::cos(a),
                       c.x + r1 * std::sin(a), c.y - r1 * std::cos(a), 1.0f);
        }
        g.fillRect(c.x - 2.0f, c.y - 26.0f * kDialScale, 4.0f, 4.0f);

        const float angle = juce::degreesToRadians(-150.0f + 300.0f * value);
        if (skin::monoKnobs) {
            if (skin::silver) silverUnder(g, c.x, c.y, 18.3f * kDialScale); else knobShadow(g, c.x, c.y, 19.0f * kDialScale);
            monoknobs::knob(g, c.x, c.y, 19.0f * kDialScale, value, false, skin::silver);
            if (skin::silver) silverOver(g, c.x, c.y, 17.9f * kDialScale);
        } else if (skin::junoKnobs) {
            knobShadow(g, c.x, c.y, 19.0f * kDialScale);
            junoknobs::dial(g, c.x, c.y, 19.0f * kDialScale, value, false, junoknobs::lineFor(knobRole(kDials[size_t(i)].id)));
        } else if (skin::real) {
            knobShadow(g, c.x, c.y, 19.0f * kDialScale);
            realknobs::knob(g, c.x, c.y, 19.0f * kDialScale, value);
        } else if (skin::gel) {
            gel::gelDisc(g, c.x, c.y, 18.0f * kDialScale, gel::babyBlue(), 1.0f);
        } else if (skin::tr808) { // 808: the panel's orange cap
            tr808::knob(g, c.x, c.y, 19.0f * kDialScale, angle);
        } else if (skin::pop) { // POP SHOP: the panel's flat pink knob, black ring and a black arc for its position
            const float r = 18.0f * kDialScale;
            g.setColour(juce::Colour(0xffe85aa6));
            g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
            g.setColour(juce::Colour(0xff141414));
            g.drawEllipse(c.x - r, c.y - r, 2 * r, 2 * r, 1.8f);
            juce::Path arc;
            arc.addCentredArc(c.x, c.y, r * 0.72f, r * 0.72f, 0.0f, angle - 0.42f, angle + 0.42f, true);
            g.strokePath(arc, juce::PathStrokeType(r * 0.16f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.drawLine(c.x, c.y, c.x + r * 0.6f * std::sin(angle), c.y - r * 0.6f * std::cos(angle), r * 0.12f);
        } else {
            g.setColour(juce::Colour(skin::kKnobFace));
            g.fillEllipse(c.x - 18.0f * kDialScale, c.y - 18.0f * kDialScale, 36.0f * kDialScale, 36.0f * kDialScale);
            g.setColour(juce::Colour(skin::kText));
            g.drawEllipse(c.x - 18.0f * kDialScale, c.y - 18.0f * kDialScale, 36.0f * kDialScale, 36.0f * kDialScale, 1.0f);
        }
        if (!skin::real && !skin::monoKnobs && !skin::junoKnobs && !skin::pop && !skin::tr808) {
            if (!skin::gel)
                drawKnobGloss(g, c.x, c.y, 18.0f * kDialScale, angle, value, 1.4f);
            // Position shown by one small orange dot, set in from the rim.
            const float dr = 2.6f * kDialScale, dd = 12.6f * kDialScale;
            const int role = skin::variety != 0 ? knobRole(kDials[size_t(i)].id) : -1;
            const auto &dd0 = kDials[size_t(i)];
            g.setColour(role >= 0 ? juce::Colour(skin::roleColour(role, true)) : colourAt(dd0.page, dd0.row, dd0.col)); // the section's colour
            g.fillEllipse(c.x + dd * std::sin(angle) - dr, c.y - dd * std::cos(angle) - dr, 2 * dr, 2 * dr);
        }
        if (parameter != nullptr && std::abs(value - parameter->getDefaultValue()) > 1e-3f) { // EDITED: a small dot in the section's colour before the name
            const auto &dd0 = kDials[size_t(i)];
            juce::GlyphArrangement ga;
            ga.addLineOfText(juce::Font(juce::FontOptions(uiFamily(), 11.5f, juce::Font::bold)), tr(dd0.label), 0.0f, 0.0f);
            const float tw = ga.getBoundingBox(0, -1, true).getWidth();
            g.setColour(colourAt(dd0.page, dd0.row, dd0.col));
            g.fillEllipse(c.x - tw * 0.5f - 9.0f, c.y - 50.0f, 5.0f, 5.0f);
        }

        juce::String valueText = parameter ? parameter->getText(value, 32) : juce::String("0.00");
        {   // the LFO rate knobs read in note values while their LFO is synced to the host tempo
            const bool one = std::strcmp(kDials[size_t(i)].id, "lforate") == 0, two = std::strcmp(kDials[size_t(i)].id, "lfo2rate") == 0;
            if (one || two) {
                auto *mode = m_proc.params().getParameter(one ? "lfomode" : "lfo2mode");
                if (mode && mode->getValue() >= 0.5f)
                    valueText = juce::String(tb303::lfo::divisions[size_t(juce::jlimit(0, 15, juce::roundToInt(value * 15.0f)))].label) + "  SYNC";
                else
                    valueText = juce::String(0.07 * std::pow(20000.0 / 0.07, double(value)), 2) + " Hz";
            }
        }
        if (std::strcmp(kDials[size_t(i)].id, "delaytime") == 0)
            if (auto *sync = m_proc.params().getParameter("delaysync"); sync && sync->getValue() >= 0.5f)
                valueText = juce::String(TB303Processor::delayDivName(TB303Processor::delayDivIndex(value))) + "  SYNC"; // the note value while synced
        g.setColour(juce::Colour(skin::invertArt ? 0xff4a4a4a : 0xffc8c8c8));
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 10.5f, juce::Font::plain)));
        g.drawText(valueText, c.x - 57.0f, c.y + 24.0f * kDialScale + 2.0f, 114.0f, 14.0f, juce::Justification::centred);
    }

    // What each knob does, shown while the mouse is over it.
    static juce::String dialTip(const char *id)
    {
        static const std::map<std::string, const char *> tips{
            {"subwavemorph", "SUB WAVE: morphs the sub oscillator's shape, from a plain square toward a rounder tone"},
            {"sublevel", "SUB LEVEL: how much of the sub oscillator is mixed in with the main one"},
            {"subfinetune", "SUB FINE: detunes the sub oscillator, centre is in tune. TIP: hold SHIFT and drag to move it in whole semitones"},
            {"fmwavemorph", "FM WAVE: the shape of the wave that frequency-modulates the filter (see FILTER FM)"},
            {"keytrack", "KEY TRACK: the filter cutoff follows the note you play, so high notes are brighter"},
            {"filterfm", "FILTER FM: how much the oscillator wobbles the filter cutoff at audio rate"},
            {"feedback", "FEEDBACK: feeds the output back into the filter for a harder, more resonant acid bite"},
            {"overdrive", "DIST: how hard the signal is pushed into the distortion. Past 6 it starts to break up, and 10 is wrecked. PRE/POST switch is under VOLUME. Pick the curve (TUBE, TRANSISTOR, ASYM, FOLD, OD, FUZZ, AMP) and TIGHT in the MODS drawer"},
            {"delaytime", "DELAY TIME: how far apart the echoes are, from a short slapback to a second. Longer times are darker, as on the PT2399 echo chip. SHIFT-click the knob to sync it to the tempo: it then steps through note values (1/16 up to 1/2), shown under the knob. SHIFT-click again for free time. Only heard when DELAY MIX is up"},
            {"delayfeedback", "DELAY FEEDBACK: how many times the echo repeats. Each repeat gets darker and bounces between left and right. Like the Korg monotron DELAY's PT2399 chip it is voiced after, the repeats get grainier as you turn it up (smoothly, not a harsh bit-crush). Turn it right for long dubby trails"},
            {"reverbmix", "REVERB MIX: how much of the REVERB button's sound you hear. The middle is the plain setting. Turn it up and the dry sound fades away while the reverb grows, until at the top it is all cloud. Needs the REVERB button on (it is in the header, left of SAFE)"},
            {"delaymix", "DELAY MIX: how loud the echoes are. At zero the delay is off. Turn it up to hear it"},
            {"userlevel", "USER LEVEL: how loud the USER WAVE is mixed in with the SAW, SUB or SQR. Turn it up to hear your wavetable, down to bring back the plain oscillator. Has no effect while the USER WAVE switch is off"},
            {"seqprob", "PROB: the chance the internal sequencer skips each note it plays. A little thins a pattern out and keeps it moving; turned up it barely plays at all. 0 is off"},
            {"lfo3rate", "LFO 3 RATE: the aux LFO's speed (a note value in SYNC). Set its target with LFO 3 DEST"},
            {"env2attack", "ENV 2 ATTACK: how long ENV 2 takes to rise on each note (1 ms to 1.5 s)"},
            {"env2decay", "ENV 2 DECAY: how long it takes to fall away again (20 ms to 6 s)"},
            {"env2depth", "ENV 2 DEPTH: how far ENV 2 pushes its destination (ENV 2 DEST), and which way: right of centre up, left of centre down. Centre is off"},
            {"lfo3depth", "LFO 3 DEPTH: how much the aux LFO moves its target. Zero is off and costs nothing"},
            {"delayintensity", "DLY INTENSITY: how hard the sound is driven into the echo. Low: faint, clean repeats. Middle: as it was. High: loud repeats that saturate like hot tape (never overloads)"},
            {"accentdecay", "ACCENT DECAY: how long an accented note's extra filter sweep takes to fade"},
            {"lforate", "LFO RATE: speed of the first LFO. SHIFT-click the knob to sync it to the tempo (it then counts note values of the host tempo), SHIFT-click again for free running"},
            {"lfodepth", "LFO DEPTH: how far the first LFO moves its destination"},
            {"auxattack", "AUX ATTACK: rise time of the extra envelope"},
            {"auxdecay", "AUX DECAY: fall time of the extra envelope"},
            {"auxfilter", "AUX FILTER: how much the extra envelope opens (right) or closes (left) the filter"},
            {"auxvca", "AUX VCA: how much the extra envelope adds to (right) or takes from (left) the volume"},
            {"softattack", "SOFT ATTACK: softens the start of unaccented notes, the Devil Fish soft attack"},
            {"vcarelease", "VCA RELEASE: how long a note's volume takes to die away after the key is let go"},
            {"velocitydepth", "VELOCITY: how much MIDI velocity affects the sound (see VELOCITY DEST on the panel)"},
            {"slidetime", "SLIDE TIME: how long a slid note takes to glide to the next pitch"},
            {"tm1", "TM1 TEMPO: the board's tempo trimmer. Leave it unless you want to detune the sequencer"},
            {"tm2", "TM2 INT: the board's internal clock trimmer, it also sets how sync clocks are read"},
            {"tm3", "TM3 FREQ: the filter's ring frequency trimmer, the factory setting is already the notes' value"},
            {"tm4", "TM4 TUNE: the board's tuning trimmer, moves the pitch of every note"},
            {"tm5", "TM5 WIDTH: the board's volts-per-octave trimmer, how wide an octave is"},
            {"tm6", "TM6 CV OUT: the board's control voltage reference trimmer"},
            {"fullcutoff", "VR3 CUT OFF: how high a fully turned CUT OFF knob reaches. Double-click for the shipped 2.3 kHz"},
            {"pitchenv", "MAIN PITCH ENV: how much each note's envelope bends the MAIN oscillator's pitch, up (right) or down (left)"},
            {"subpitchenv", "SUB PITCH ENV: the same for the SUB oscillator alone, so the two can bend on their own"},
            {"lfo2rate", "LFO2 RATE: speed of the second LFO. SHIFT-click the knob to sync it to the tempo, SHIFT-click again for free running"},
            {"lfo2depth", "LFO2 DEPTH: how far the second LFO moves its destination"},
            {"vcaattack", "VCA ATTACK: the volume rises over this time instead of starting at once, for pads"},
            {"vcfattack", "VCF ATTACK: the filter opens over this time instead of at once, for sweeping pads"},
            {"sidpw", "SID PULSE: the pulse width of the SID oscillator (SQR position, SID switch on). Centre is a square"},
            {"drivetight", "DIST TIGHT: rolls the bass off before the distortion so low notes stay tight instead of farting out. Up = tighter. The curve is the DIST CURVE choice above"},
            {"unisonvoices", "UNISON VOICES: how many saws are stacked when the UNISON button in the bar is on, 2 to 7, on any waveform"},
            {"stereospread", "S. SPREAD: stereo width. Turn it up and the sound spreads wider across left and right, the same loudness each side. It folds down to mono cleanly: the same tone, no cancelling"},
            {"unispread", "U. SPREAD: how far the stacked oscillators are detuned from each other. Low = a slow chorus, high = a wide supersaw"},
            {"reverbmix", "R. MIX: how much of the reverb you hear. The middle is the plain setting; up to full the dry sound fades into the space. Pick the reverb with the REVERB button beside it"},
            {"wavepos", "TABLE POS: which frame of your wavetable plays (USER WAVE switch on). Between two frames it blends them"},
        };
        const auto it = tips.find(id);
        return it == tips.end() ? juce::String() : juce::String(it->second);
    }

    int dialAt(juce::Point<float> p) const
    {
        for (int i = 0; i < int(kDials.size()); ++i)
            if (kDials[size_t(i)].page == m_page && dialCell(i).contains(p))
                return i;
        return -1;
    }

    void setValue(const char *id, float value)
    {
        if (auto *parameter = m_proc.params().getParameter(id))
            parameter->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, value));
    }

    juce::String divNowText() const // ARP's speed right now: a sixteenth of the tempo, moved by the panel's DIV switch
    {
        static const char *const kDiv[6] = {"1/4 SPEED", "1/2 TIME", "TRIPLET", "NORMAL", "DOTTED", "DOUBLE"};
        auto *dp = m_proc.params().getParameter("timediv");
        const int di = dp ? std::clamp(juce::roundToInt(dp->getValue() * 5.0f), 0, 5) : 2;
        return juce::String(". DIV NOW: ") + kDiv[di == 5 ? 0 : di + 1];
    }

    void chooseTuningFile()
    {
        m_chooser = std::make_unique<juce::FileChooser>("Choose a tuning (.scl or .tun)", juce::File(), "*.scl;*.tun");
        m_chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                               [this](const juce::FileChooser &c) {
                                   if (c.getResult().existsAsFile()) {
                                       const auto err = m_proc.loadTuningFile(c.getResult());
                                       if (err.isNotEmpty())
                                           m_tableMsg = err;
                                   }
                                   repaint();
                               });
    }

    void cycleChoice(int index, int direction)
    {
        const char *id = index == 0 ? "lfomode" : index == 1 ? "lfodest" : index == 3 ? "lfo2dest" : index == 4 ? "lfo2mode" : index == 5 ? "driveshape" : index == 6 ? "envinvert" : index == 7 ? "delaysync" : index == 8 ? "arpmode" : index == 9 ? "microtune" : index == 10 ? "envloop" : index == 11 ? "wavelfo" : index == 12 ? "delaylfo" : index == 13 ? "lfo3wave" : index == 14 ? "lfo3mode" : index == 15 ? "lfo3dest" : index == 16 ? "env2dest" : "suboctave";
        const int count = index == 16 ? 6 : index == 13 ? 6 : index == 14 ? 2 : index == 15 ? 8 : index == 11 || index == 12 ? 3 : index == 10 ? 9 : index == 9 ? tb303::tuningCount() + 1 : index == 8 ? 11 : index == 0 || index == 4 || index == 6 || index == 7 ? 2 : index == 5 ? 7 : (index == 1 || index == 3) ? 4 : 5;
        if (auto *parameter = m_proc.params().getParameter(id)) {
            const int old = juce::roundToInt(parameter->getValue() * float(count - 1));
            const int next = (old + direction + count) % count;
            parameter->setValueNotifyingHost(float(next) / float(count - 1));
        }
    }

    void toggle(const char *id)
    {
        if (auto *parameter = m_proc.params().getParameter(id))
            parameter->setValueNotifyingHost(parameter->getValue() > 0.5f ? 0.0f : 1.0f);
    }
};


// ====================================================================== setup

HardwareView::HardwareView(TB303Processor &p) : m_proc(p)
{
	setSize(kWidth, kHeight);
	// In a DAW the computer keys stay the DAW's (its computer MIDI keyboard, shortcuts): the panel takes them only in the standalone
	// app, or while a name is being typed.
	setWantsKeyboardFocus(juce::JUCEApplicationBase::isStandaloneApp());
	setOpaque(true);

	juce::MemoryInputStream dnaLogoIn(dna_logo::kPng, dna_logo::kPngSize, false);
	m_dnaLogo = juce::PNGImageFormat().decodeImage(dnaLogoIn);

	auto knob = [this](const char *id, const char *param) { m_knobs.push_back({findElement(id), param}); };
	knob("knob_tuning", "tuning");
	knob("knob_cutoff", "cutoff");
	knob("knob_resonance", "resonance");
	knob("knob_envmod", "envmod");
	knob("knob_decay", "decay");
	knob("knob_accent", "accent");

    knob("knob_subwavemorph", "subwavemorph");
    knob("knob_sublevel", "sublevel");
    knob("knob_accentdecay", "accentdecay");
    knob("knob_filterfm", "filterfm");
    knob("knob_feedback", "feedback");
	knob("knob_auxdecay", "auxdecay");
    knob("knob_auxattack", "auxattack");
    knob("knob_auxfilter", "auxfilter");
    knob("knob_auxvca", "auxvca");
    knob("knob_velocitydepth", "velocitydepth");
    knob("knob_slidetime", "slidetime");
	knob("knob_softattack", "softattack");
    knob("knob_subfinetune", "subfinetune");
	knob("knob_vcarelease", "vcarelease");
    knob("knob_keytrack", "keytrack");
    knob("knob_pitchenv", "pitchenv");
    knob("knob_subpitchenv", "subpitchenv");
    knob("knob_vcaattack", "vcaattack");
    knob("knob_vcfattack", "vcfattack");
    knob("knob_lfo2rate", "lfo2rate");
    knob("knob_lfo2depth", "lfo2depth");
    knob("knob_overdrive", "overdrive");
    knob("knob_spread", "unispread");
    knob("knob_stspread", "stereospread");
    knob("knob_revmix", "reverbmix"); // R.MIX: in the bar, beside the SPREAD knobs
    knob("knob_prob", "seqprob"); // PROB: beside RANDOM / WILD / SAFE
    knob("knob_fmwavemorph", "fmwavemorph");
	knob("knob_mutate", "delayintensity"); // the old MUTATE spot: DLY INTENSITY
	knob("knob_userlevel", "userlevel");
	knob("knob_delaytime", "delaytime");
	knob("knob_delayfeedback", "delayfeedback");
	knob("knob_delaymix", "delaymix");
	knob("knob_lforate", "lforate");

	knob("knob_lfodepth", "lfodepth");
	knob("knob_tempo", "tempo");
	knob("knob_volume", "volume");
	m_switches.push_back({findElement("switch_patt_group"), TB303Processor::kTrackId, {-105, -75, -45, -15, 15, 45, 75}});
	m_switches.push_back({findElement("switch_mode"), TB303Processor::kModeId, {45, 75, 105, 135}});

	auto key = [this](const char *id, int k) { m_keys.push_back({findElement(id), k}); };
	key("key_C", int(Machine::Key::C));
	key("key_Cs", int(Machine::Key::Cs));
	key("key_D", int(Machine::Key::D));
	key("key_Ds", int(Machine::Key::Ds));
	key("key_E", int(Machine::Key::E));
	key("key_F", int(Machine::Key::F));
	key("key_Fs", int(Machine::Key::Fs));
	key("key_G", int(Machine::Key::G));
	key("key_Gs", int(Machine::Key::Gs));
	key("key_A", int(Machine::Key::A));
	key("key_As", int(Machine::Key::As));
	key("key_B", int(Machine::Key::B));
	key("key_C2", int(Machine::Key::C2));
	key("key_down", int(Machine::Key::Down));
	key("key_up", int(Machine::Key::Up));
	key("key_accent", int(Machine::Key::Accent));
	key("key_slide", int(Machine::Key::Slide));
	key("key_function", int(Machine::Key::Function));
	key("key_pitch_mode", int(Machine::Key::PitchMode));
	key("key_time_mode", int(Machine::Key::TimeMode));
	key("key_pattern_clear", int(Machine::Key::PatternClear));
	key("key_back", int(Machine::Key::Back));
	key("key_tap", int(Machine::Key::Tap));
	key("key_run_stop", -1);
	m_held.reset(m_keys.size(), [this](int i, bool down) {
		const int k = m_keys[size_t(i)].key;
		if (k < 0) { // RUN/STOP acts on the press
			if (down)
				m_proc.toggleRun();
		} else {
			m_proc.setKey(Machine::Key(k), down);
		}
		repaint();
	});
	using Bar = lemus::panel::Bar;
	// The pills are wide enough for their pixel-font words (host/PixelUi.h): the longest wording each
	// shows, plus 12 px either side. SERVICE has a little more, for the orange off-factory dot.
	auto pillWidth = [](const char *text, int extra = 0) { return float(lemus::pixel::textWidth(text, 2, true) + 24 + extra); };
	m_barSync = m_bar.add(pillWidth("SYNC: HOST"), "OFF: the 303's own clock. HOST: run from the DAW's transport (DIN sync)");
	m_barMods = m_bar.add(pillWidth("MODS"), "Open the DNA mod drawer");
	m_modsPanel = std::make_unique<TB303ModsPanel>(m_proc, [this] { setModsOpen(false); });
	m_modsPanel->onExportMidi = [this] { exportMidi(); };
	addAndMakeVisible(*m_modsPanel);
	layoutModsDrawer();
	m_modsPanel->setVisible(false);
	{
		auto decode = [](const unsigned char *png, int size, int w, int h) {
			juce::MemoryInputStream in(png, size_t(size), false);
			const auto img = juce::PNGImageFormat().decodeImage(in);
			return img.isValid() ? img.rescaled(w, h, juce::Graphics::highResamplingQuality) : juce::Image();
		};
		// kept at twice the size they are drawn at (the panel is 4 px per millimetre)
		m_dnaLogo = decode(dna_art::kLogoPng, dna_art::kLogoPngSize, juce::roundToInt(51.75f * 8), juce::roundToInt(13.06f * 8));
		m_badge = decode(dna_art::kBadgePng, dna_art::kBadgePngSize, juce::roundToInt(13.0f * 8), juce::roundToInt(18.26f * 8));
		m_dna303 = decode(dna_303_mark::kPng, dna_303_mark::kPngSize, 230, 49);
	}

	auto led = [this](const char *id, Machine::Led l) { m_leds.push_back({findElement(id), l}); };
	led("led_pitch_mode", Machine::Led::PitchMode);
	led("led_time_mode", Machine::Led::TimeMode);
	led("led_function", Machine::Led::Function);
	led("led_run", Machine::Led::Run);
	led("led_C", Machine::Led::C);
	led("led_Cs", Machine::Led::Cs);
	led("led_D", Machine::Led::D);
	led("led_Ds", Machine::Led::Ds);
	led("led_E", Machine::Led::E);
	led("led_F", Machine::Led::F);
	led("led_Fs", Machine::Led::Fs);
	led("led_G", Machine::Led::G);
	led("led_Gs", Machine::Led::Gs);
	led("led_A", Machine::Led::A);
	led("led_As", Machine::Led::As);
	led("led_B", Machine::Led::B);
	led("led_C2", Machine::Led::C2);
	led("led_down", Machine::Led::Down);
	led("led_up", Machine::Led::Up);
	led("led_accent", Machine::Led::Accent);
	led("led_slide", Machine::Led::Slide);

	// The brand marks come from the user's artwork (the Artwork pop-up's files, or an older
	// tb303.svg pack); without it the panel has none. Their ids are the panel's logo ids without
	// "logo_".
	for (const auto &mark : p.artwork().marks())
		m_logos["logo_" + mark.id.toStdString()] = mark;

	m_trim = juce::jlimit(0, kPart, int(p.params().state.getProperty("serviceTrim", m_trim)));
	setService(false); // the SERVICE view is gone: the trimmers live in the MODS drawer
	startTimerHz(30);
}

HardwareView::~HardwareView()
{
	m_proc.setScopeOn(false);
	releaseAllKeys();
}

void HardwareView::layoutModsDrawer()
{
    if (m_modsPanel != nullptr)
        m_modsPanel->setBounds(0, kHeight, kWidth, kDrawerHeight);
}

void HardwareView::resized()
{
    // The editor sizes this view to kHeight + the drawer when it is open. Reposition the
    // drawer here so it tracks the view's bottom edge on the first layout and every resize.
    layoutModsDrawer();
}

void HardwareView::setModsPage(int page)
{
    if (m_modsPanel)
        m_modsPanel->setPage(page);
}

void HardwareView::setModsOpen(bool open)
{
	if (!m_modsPanel || m_modsOpen == open)
		return;
	m_modsOpen = open;
	layoutModsDrawer();
	m_modsPanel->setVisible(open);
	if (open)
		m_modsPanel->toFront(false);
	if (onModsToggled)
		onModsToggled();
	repaint();
}

// ====================================================================== parameters

float HardwareView::paramValue(const char *id) const
{
	if (auto *p = m_proc.params().getParameter(id))
		return p->getValue();
	return 0;
}

void HardwareView::setParamValue(const char *id, float v)
{
	if (auto *p = m_proc.params().getParameter(id))
		p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v));
}

juce::String HardwareView::paramText(const char *id) const
{
    if (std::strcmp(id, "lfo2rate") == 0) {
        const double rate = std::clamp(double(paramValue("lfo2rate")), 0.0, 1.0);
        if (paramValue("lfo2mode") >= 0.5f)
            return "LFO2 RATE  SYNC  " + juce::String(tb303::lfo::divisions[size_t(std::clamp(int(std::lround(rate * 15.0)), 0, 15))].label);
        return "LFO2 RATE  " + juce::String(0.07 * std::pow(20000.0 / 0.07, rate), 2) + " Hz";
    }

    if (std::strcmp(id, "delaytime") == 0) { // synced: SYNC and the note value it is locked to
        if (paramValue("delaysync") >= 0.5f)
            return "DLY TIME  SYNC  " + juce::String(TB303Processor::delayDivName(TB303Processor::delayDivIndex(paramValue("delaytime")))) + "  (SHIFT-CLICK FOR FREE TIME)";
        if (auto *q = m_proc.params().getParameter("delaytime"))
            return "DLY TIME  " + q->getText(q->getValue(), 16) + "  (SHIFT-CLICK TO SYNC)";
    }

    if (std::strcmp(id, "lforate") == 0) {
        const double rate = std::clamp(double(paramValue("lforate")), 0.0, 1.0);

        if (paramValue("lfomode") >= 0.5f) {
            const int division = std::clamp(
                int(std::lround(rate * 15.0)), 0, 15);
            return "LFO RATE  SYNC  " +
                juce::String(tb303::lfo::divisions[size_t(division)].label);
        }

        constexpr double minHz = 0.07;
        constexpr double maxHz = 20000.0;
        const double hz = minHz * std::pow(maxHz / minHz, rate);
        return "LFO RATE  " + juce::String(hz, 2) + " Hz";
    }

    if (std::strcmp(id, "subfinetune") == 0) {
        // The value in semitones (the knob spans +-1, or +-18 with SUB SYNC on) and the hint for the semitone steps.
        const float st = (paramValue("subfinetune") - 0.5f) * (paramValue("subsync") > 0.5f ? 36.0f : 2.0f);
        return "SUB FINE  " + juce::String(st >= 0.0f ? "+" : "") + juce::String(st, 2) + " st    TIP: hold SHIFT and drag to move in whole semitones";
    }

    if (auto *p = m_proc.params().getParameter(id))
        return p->getName(32) + "  " + p->getCurrentValueAsText();

    return {};
}

void HardwareView::pressKey(int keyIndex, bool down)
{
	m_held.set(keyIndex, down);
}

void HardwareView::releaseAllKeys()
{
	m_held.releaseAll(true);
}

void HardwareView::timerCallback()
{
	m_snap = m_proc.snapshot();
	if (m_service)
		updateScope();
	for (int i = 0; i < 3; ++i) {
		const HitKind k = i == 0 ? HitKind::Random : i == 1 ? HitKind::RandomWild : HitKind::RandomSafe;
		m_patGlow[i] = (m_drag.kind == k || m_proc.takeGenFlash(i)) ? 1.0f : m_patGlow[i] * 0.8f;
		if (m_patGlow[i] < 0.02f)
			m_patGlow[i] = 0.0f;
	}
	for (int ch = 0; ch < 2; ++ch) // the meter: jumps up to a new peak at once, falls back about 20 dB a second
		m_meterShown[ch] = juce::jmax(m_proc.takeMeterPeak(ch), m_meterShown[ch] * 0.927f);
	repaint();
}

// ====================================================================== static artwork

void HardwareView::drawElement(juce::Graphics &g, int index)
{
	const Element &e = el(index);
	{ // the waveform glyphs and pointer are replaced by the slide switch (drawWaveformSwitch)
		const std::string_view id(e.id);
		if (id == "tri_waveform" || id == "sym_saw" || id == "sym_square")
			return;
	}
	const auto box = boxOf(e);
	switch (e.type) {
	case PType::Case:
		break;
	case PType::Region: {
		g.setColour(col(skin::elementColour(e)));
		g.fillRect(box);
		break;
	}
	case PType::Fill: {
		g.setColour(col(skin::elementColour(e)));
		if (e.corner > 0) {
			// Bottom corners rounded (printed keys and bands).
			juce::Path p;
			p.addRoundedRectangle(box.getX(), box.getY(), box.getWidth(), box.getHeight(), e.corner, e.corner, false, false, true, true);
			g.fillPath(p);
		} else {
			g.fillRect(box);
		}
		break;
	}
	case PType::Outline:
		g.setColour(col(skin::elementColour(e)));
		if (std::strcmp(e.id, "box_function") == 0) {
			// The FUNCTION box's right edge stops where the PATTERN band's keyline takes over.
			juce::Path p;
			p.startNewSubPath(e.x0, e.y1);
			p.lineTo(e.x0, e.y0);
			p.lineTo(e.x1, e.y0);
			p.lineTo(e.x1, 111.23f);
			g.strokePath(p, juce::PathStrokeType(e.stroke));
		} else {
			g.drawRect(box, e.stroke);
		}
		break;
	case PType::Line: {
		// The rule between the tb303 and computer_controlled marks goes with them: without either
		// (no artwork for them) it would stand on its own.
				juce::Path p;
		for (int i = 0; i < e.pointCount; ++i) {
			const float x = points[2 * (e.pointStart + i)], y = points[2 * (e.pointStart + i) + 1];
			if (i == 0)
				p.startNewSubPath(x, y);
			else
				p.lineTo(x, y);
		}
		g.setColour(col(skin::elementColour(e)));
		if (skin::mc202 && e.pointCount == 2) { // MC-202: the fine dividers between the small mod knob sections stay a clear white, as on the default
			const float x0 = points[2 * e.pointStart], y0 = points[2 * e.pointStart + 1], x1 = points[2 * (e.pointStart + 1)], y1 = points[2 * (e.pointStart + 1) + 1];
			if (std::abs(x0 - x1) < 0.01f && x0 > 214.0f && x0 < 298.0f && y0 < 28.0f && y1 < 28.0f)
				g.setColour(juce::Colours::white.withAlpha(0.8f));
		}
		if (e.pointCount > 2)
			p = p.createPathWithRoundedCorners(1.4f); // printed keylines turn with rounded corners
		g.strokePath(p, juce::PathStrokeType(e.stroke, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
		break;
	}
	case PType::LabelBox: {
		g.setColour(col(skin::elementColour(e)));
		g.fillRect(box);
		const float capH = juce::jmin(box.getHeight() * 0.64f, 2.3f);
		drawLegendPath(g, juce::String(e.label), box.reduced(box.getWidth() * 0.12f, 0), legendFont(e.font, capH),
		               col(skin::textColour(e)), false);
		break;
	}
	case PType::OutlineBox: {
		g.setColour(col(skin::elementColour(e)));
		g.drawRect(box, e.stroke);
		const juce::String label(e.label);
		if (e.font == PFont::Segno) {
			// Segno: a slanted S with a slash and two dots.
			const auto c = box.getCentre();
			const float h = box.getHeight() * 0.72f;
			juce::Path s;
			juce::GlyphArrangement ga;
			ga.addLineOfText(legendFont(PFont::TimesBoldItalic, h * 0.75f), "S", 0, 0);
			ga.createPath(s);
			const auto bb = s.getBounds();
			s.applyTransform(juce::AffineTransform::translation(c.x - bb.getCentreX(), c.y - bb.getCentreY()));
			g.fillPath(s);
			g.drawLine(c.x - h * 0.32f, c.y + h * 0.42f, c.x + h * 0.32f, c.y - h * 0.42f, h * 0.07f);
			g.fillEllipse(c.x - h * 0.42f - h * 0.06f, c.y + h * 0.05f - h * 0.06f, h * 0.12f, h * 0.12f);
			g.fillEllipse(c.x + h * 0.42f - h * 0.06f, c.y - h * 0.05f - h * 0.06f, h * 0.12f, h * 0.12f);
		} else {
			const float capH = e.font == PFont::TimesBoldItalic ? box.getHeight() * 0.56f : 1.9f;
			drawLegendPath(g, label, box.reduced(box.getWidth() * (e.font == PFont::TimesBoldItalic ? 0.14f : 0.06f), 0),
			               legendFont(e.font, capH), col(skin::elementColour(e)), false);
		}
		break;
	}
	case PType::Text: {
		juce::String label(e.label);
		drawLegendPath(g, label, box, legendFont(e.font, e.capH), col(skin::elementColour(e)), label.length() > 1);
		break;
	}
	case PType::Symbol: {
		const juce::String label(e.label);
		const auto c = box.getCentre();
		g.setColour(col(skin::elementColour(e)));
		if (label == "square") {
			g.fillRect(box);
		} else if (label == "dot") {
			g.fillEllipse(box);
		} else if (label.startsWith("filled triangle")) {
			juce::Path t;
			t.addTriangle(box.getX(), box.getBottom(), box.getRight(), box.getBottom(), c.x, box.getY());
			g.fillPath(t);
		} else if (label.startsWith("sawtooth")) {
			juce::Path p;
			const float w = box.getWidth(), h = box.getHeight();
			p.startNewSubPath(box.getX(), box.getBottom());
			for (int i = 0; i < 2; ++i) {
				const float x = box.getX() + i * w / 2;
				p.lineTo(x, box.getY());
				p.lineTo(x + w / 2, box.getBottom());
			}
			(void)h;
			g.strokePath(p, juce::PathStrokeType(0.42f));
		} else if (label.startsWith("square-wave")) {
			juce::Path p;
			const float w = box.getWidth();
			float x = box.getX();
			p.startNewSubPath(x, box.getBottom());
			for (int i = 0; i < 2; ++i) {
				p.lineTo(x, box.getY());
				p.lineTo(x + w / 4, box.getY());
				p.lineTo(x + w / 4, box.getBottom());
				p.lineTo(x + w / 2, box.getBottom());
				x += w / 2;
			}
			g.strokePath(p, juce::PathStrokeType(0.42f));
		} else if (label.startsWith("filled dot")) {
			const float h = box.getHeight();
			g.fillEllipse(box.getX(), c.y - h * 0.12f, h * 0.28f, h * 0.28f);
			juce::Path n;
			noteGlyph(n, box.getRight() - h * 0.55f, box.getBottom() - h * 0.12f, h * 0.9f, 2);
			g.fillPath(n);
		} else if (label.startsWith("hollow dot")) {
			const float h = box.getHeight();
			g.drawEllipse(box.getX() + 0.15f, c.y - h * 0.1f, h * 0.24f, h * 0.24f, 0.18f);
			juce::Path n;
			noteGlyph(n, box.getRight() - h * 0.55f, box.getBottom() - h * 0.18f, h * 0.8f, 2);
			g.fillPath(n);
			juce::Path tie;
			tie.startNewSubPath(box.getRight() - h * 1.2f, box.getBottom() - h * 0.05f);
			tie.quadraticTo(box.getRight() - h * 0.8f, box.getBottom() + h * 0.12f, box.getRight() - h * 0.45f, box.getBottom() - h * 0.1f);
			g.strokePath(tie, juce::PathStrokeType(0.2f));
		} else if (label.startsWith("dash")) {
			const float h = box.getHeight();
			g.fillRect(box.getX(), c.y - 0.15f, h * 0.55f, 0.32f);
			// sixteenth rest: two flags on a slanted stem
			const float x = box.getRight() - h * 0.45f;
			juce::Path r;
			r.startNewSubPath(x + h * 0.25f, box.getY() + h * 0.1f);
			r.lineTo(x - h * 0.05f, box.getBottom());
			g.strokePath(r, juce::PathStrokeType(0.25f));
			for (int i = 0; i < 2; ++i) {
				const float fy = box.getY() + h * (0.15f + i * 0.3f);
				const float fx = x + h * 0.22f - i * h * 0.1f;
				g.fillEllipse(fx - h * 0.32f, fy, h * 0.18f, h * 0.18f);
				juce::Path f;
				f.startNewSubPath(fx - h * 0.25f, fy + h * 0.12f);
				f.quadraticTo(fx - h * 0.05f, fy + h * 0.15f, fx, fy);
				g.strokePath(f, juce::PathStrokeType(0.2f));
			}
		} else if (label.startsWith("three beamed")) {
			const float h = box.getHeight();
			juce::Path n;
			for (int i = 0; i < 3; ++i)
				noteGlyph(n, box.getX() + h * 0.25f + i * h * 0.4f, box.getY() + h * 0.58f, h * 0.5f, 0);
			n.addRectangle(box.getX() + h * 0.25f + h * 0.1f, box.getY() + h * 0.06f, h * 0.85f, h * 0.08f);
			g.fillPath(n);
			juce::Path br;
			const float by = box.getBottom() - h * 0.18f;
			br.startNewSubPath(box.getX() + h * 0.15f, by - h * 0.12f);
			br.lineTo(box.getX() + h * 0.15f, by);
			br.lineTo(box.getRight() - h * 0.15f, by);
			br.lineTo(box.getRight() - h * 0.15f, by - h * 0.12f);
			g.strokePath(br, juce::PathStrokeType(0.18f));
			drawLegendPath(g, "3", {c.x - 1.0f, by - 0.6f, 2.0f, 1.2f}, legendFont(PFont::HelvBold, 1.1f), col(skin::elementColour(e)), false);
		}
		break;
	}
	case PType::Logo: {
		// A place's own file as it looks, fitted to the mark's box; a pack's outline where it is,
		// in the print colour.
		// The DNA logo and the badge are baked in, so they are the same whatever the artwork pack holds.
		const std::string_view id(e.id);
		if (id == "logo_tb303" || id == "logo_alien303" || id == "logo_dna") {
			if (skin::japanese && id != "logo_alien303") { // NIHON: the logo in Japanese lettering
				const bool big = id == "logo_dna";
				juce::GlyphArrangement ga;
				ga.addLineOfText(jp::font(100.0f, true), big ? juce::String::fromUTF8("遺伝子") : juce::String::fromUTF8("遺伝子・303"), 0, 0);
				juce::Path lp;
				ga.createPath(lp);
				const auto bb = lp.getBounds();
				if (!bb.isEmpty()) {
					const float s = juce::jmin(box.getWidth() / bb.getWidth(), box.getHeight() / bb.getHeight());
					lp.applyTransform(juce::AffineTransform::translation(-bb.getCentreX(), -bb.getCentreY())
					                      .scaled(s * (big ? 1.0f : 1.0f))
					                      .translated(box.getCentreX(), box.getCentreY()));
					g.setColour(col(skin::kText));
					g.fillPath(lp);
					g.strokePath(lp, juce::PathStrokeType(1.4f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); // fatter strokes
				}
				break;
			}
			if (skin::mc202 && id == "logo_dna" && m_dnaLogo.isValid()) {
				const float splitX = box.getX() + 13.1f * box.getWidth() / 48.006f; // where the swirl ends and the lettering starts // MC-202: the swirl as it is, the lettering white, seen through a dot grid
				{
					juce::Graphics::ScopedSaveState keep(g);
					g.reduceClipRegion(juce::Rectangle<float>(box.getX(), box.getY(), splitX - box.getX(), box.getHeight()).toNearestInt());
					g.drawImageTransformed(skinned(m_dnaLogo), juce::AffineTransform::scale(box.getWidth() / float(m_dnaLogo.getWidth()), box.getHeight() / float(m_dnaLogo.getHeight()))
					                                              .translated(box.getX(), box.getY()));
				}
				drawDotGridLogo(g, m_dnaLogo, box, 0.8f * box.getWidth() / 48.006f, splitX);
				break;
			}
			const auto &img = id == "logo_dna" ? m_dnaLogo : id == "logo_tb303" ? m_dna303 : m_badge;
			if (skin::silver && &img != &m_badge && img.isValid()) { // SILVERBOX: the logos in the key bands' dark blue-black
				g.setColour(juce::Colour(0xff232b3a));
				g.drawImageTransformed(img, juce::AffineTransform::scale(box.getWidth() / float(img.getWidth()), box.getHeight() / float(img.getHeight()))
				                                .translated(box.getX(), box.getY()), true);
				break;
			}
			if (img.isValid())
				g.drawImageTransformed(skinned(img, &img == &m_badge), juce::AffineTransform::scale(box.getWidth() / float(img.getWidth()), box.getHeight() / float(img.getHeight()))
				                                .translated(box.getX(), box.getY()));
			break;
		}
		auto it = m_logos.find(e.id);
		if (it != m_logos.end()) {
			if (it->second.picture != nullptr) {
				it->second.picture->drawWithin(g, box);
			} else {
				g.setColour(col(skin::elementColour(e)));
				g.fillPath(it->second.outline);
			}
		}
		break;
	}
	default:
		break;
	}
}

void HardwareView::renderStatic(juce::Graphics &g)
{
	// Case and the three surfaces.
	g.fillAll(juce::Colour(0xff000000));
	g.setColour(col(skin::kCase));
	g.fillRoundedRectangle(0, 0, panel::kWidth, panel::kHeight, 1.3f);

	for (int i = 0; i < kElementCount; ++i)
		if (el(i).type == PType::Region)
			drawElement(g, i);
	if (skin::gel) { // iridescent mylar on top, baby-blue gel under the keys
		gel::mylar(g, {0.0f, 0.0f, panel::kWidth, 69.98f});
		g.setColour(juce::Colour(0xff6f9ccb)); // a flat, darker baby blue plate: no gradient
		g.fillRect(juce::Rectangle<float>(2.39f, 71.55f, 295.86f, 63.82f));
	}

	if (lemus::pixel::flipped()) { // INVERT ALL SKINS: a plain flat plate, no depth, no speckle
		const juce::Rectangle<float> plateR(2.39f, 71.55f, 295.86f, 63.82f);
		const juce::Colour flat = juce::Colour(skin::kSubpanel).interpolatedWith(juce::Colours::white, 0.6f);
		g.setColour(flat);
		g.fillRect(plateR);
		g.setColour(flat.interpolatedWith(juce::Colours::black, 0.12f)); // a hairline only
		g.drawRect(plateR.reduced(0.3f), 0.3f);
	}
	if (skin::real) { // the plate stands proud of the case: a lit top and left edge, a shadowed bottom and right
		const juce::Rectangle<float> pl(2.39f, 71.55f, 295.86f, 63.82f);
		g.setColour(juce::Colour(0x66ffffff));
		g.drawLine(pl.getX(), pl.getY() + 0.12f, pl.getRight(), pl.getY() + 0.12f, 0.3f);
		g.drawLine(pl.getX() + 0.12f, pl.getY(), pl.getX() + 0.12f, pl.getBottom(), 0.25f);
		g.setColour(juce::Colour(0x88000000));
		g.drawLine(pl.getX(), pl.getBottom() - 0.15f, pl.getRight(), pl.getBottom() - 0.15f, 0.35f);
		g.drawLine(pl.getRight() - 0.15f, pl.getY(), pl.getRight() - 0.15f, pl.getBottom(), 0.3f);
		// the shadow it casts up on the face: deep on DNA REAL's black, faint on SILVERBOX's aluminium (with the case's fine dark lip)
		g.setGradientFill(juce::ColourGradient(juce::Colour(skin::silver ? 0x22000000u : 0x70000000u), 0, skin::silver ? 70.2f : 68.0f, juce::Colour(0x00000000), 0, 71.3f, false));
		g.fillRect(pl.getX(), skin::silver ? 69.6f : 66.5f, pl.getWidth(), skin::silver ? 1.9f : 5.0f);
		if (skin::silver) {
			g.setColour(juce::Colour(0xff6f7173));
			g.fillRect(pl.getX(), 71.3f, pl.getWidth(), 0.22f);
		}
	}
	if (skin::silver) { // SILVERBOX: matte aluminium, flat, with a faint even grain and no shine;
		// face, a bevelled top edge and a darker front edge (drawn once, into the cached layer). The keyboard plate stays a flat grey.
		auto brushed = [&g](juce::Rectangle<float> r, uint32_t seed, float sheenX) {
			juce::Graphics::ScopedSaveState keep(g);
			g.reduceClipRegion(r.toNearestInt().expanded(1));
			(void)sheenX; // matte: no shine, only an even grain
			juce::Random rng{juce::int64(seed)}; // the grain: a line every 0.09 mm, each a little lighter or darker, broken into long streaks
			for (float y = r.getY(); y < r.getBottom(); y += 0.09f) {
				float x = r.getX();
				while (x < r.getRight()) {
					const float len = 6.0f + rng.nextFloat() * 40.0f, a = rng.nextFloat() * 0.035f;
					g.setColour((rng.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha(a));
					g.fillRect(x, y, juce::jmin(len, r.getRight() - x), 0.05f);
					x += len;
				}
			}
			g.setColour(juce::Colours::white.withAlpha(0.65f)); // the bevel: lit top edge, shaded bottom edge
			g.fillRect(r.getX(), r.getY(), r.getWidth(), 0.22f);
			g.setColour(juce::Colours::black.withAlpha(0.28f));
			g.fillRect(r.getX(), r.getBottom() - 0.3f, r.getWidth(), 0.3f);
		};
		brushed({0.0f, 0.0f, panel::kWidth, 69.98f}, 303, 0.62f);
	}
	if (lemus::pixel::skinIndex() == 4 && !lemus::pixel::flipped()) { // COBALT: deep under water, looking up at the light
		const juce::Rectangle<float> face(0.0f, 0.0f, panel::kWidth, 69.98f);
		cobalt::scene(g, face);
		g.setColour(juce::Colour(0xff050c1c).withAlpha(0.18f)); // a thin dark wash so the light print stays crisp
		g.fillRect(face);
		cobalt::diver(g, 243.5f, 45.5f, 0.95f); // a small diver, just left of VOLUME
	}
	if (lemus::pixel::skinIndex() == 15) { // PLEXI: the real board (from the service notes) under a clear lid
		const juce::Rectangle<float> face(0.0f, 0.0f, panel::kWidth, 69.98f);
		drawPlexiBoard(g, face);
		g.setColour(juce::Colour(0xff050505)); // a solid black back under the small knob blocks
		g.fillRoundedRectangle(juce::Rectangle<float>(210.5f, 0.6f, 88.5f, 26.2f), 1.2f);
		g.fillRoundedRectangle(juce::Rectangle<float>(272.5f, 35.8f, 26.5f, 33.6f), 1.2f);
		plexi::glass(g, face);
	}
	if (skin::waldo) { // a storybook page of smileys, calmed with a light wash so the print reads; an indigo comic-book plate
		const juce::Rectangle<float> face(0.0f, 0.0f, panel::kWidth, 69.98f);
		waldo::crowd(g, face, 232.0f, 66.0f);
		g.setColour(waldo::paper().withAlpha(0.68f)); // a night-blue wash keeps the red print readable over the crowd
		g.fillRect(face);
		const juce::Rectangle<float> plateR(2.39f, 71.55f, 295.86f, 63.82f);
		g.setColour(waldo::indigo());
		g.fillRect(plateR);
		waldo::benday(g, plateR, juce::Colour(0xff2b3a74), 1.5f, 0.34f); // blue comic dots on the dark blue
		g.setColour(juce::Colour(0xff9aa1ae)); // the frame
		g.drawRoundedRectangle(plateR.reduced(0.7f), 1.2f, 1.1f);
		g.setColour(waldo::ink());
		g.drawRoundedRectangle(plateR.reduced(0.2f), 1.4f, 0.6f);
		g.drawRoundedRectangle(plateR.reduced(1.4f), 1.0f, 0.35f);
	}

	if (skin::ghibli) { // a painted sky and meadow with little dogs; a warm terracotta plate with a cream frame
		const juce::Rectangle<float> face(0.0f, 0.0f, panel::kWidth, 69.98f);
		{ // Monet's Poppy Field (1873, public domain): the band with the sky, the tree, the red-roofed house and the poppy hill
			static const juce::Image poppies = juce::ImageCache::getFromMemory(TB303Fonts::poppies_jpg, TB303Fonts::poppies_jpgSize);
			if (poppies.isValid())
				g.drawImage(poppies, face, juce::RectanglePlacement::fillDestination);
			else
				ghibli::monet(g, face);
		}
		g.setColour(juce::Colour(0xfff1efe2).withAlpha(0.1f)); // the faintest veil: the painting keeps its own colours (the print carries a cream outline)
		g.fillRect(face);
		{ // the weave of the canvas, very faint
			g.setColour(juce::Colour(0xff3a3426).withAlpha(0.04f));
			for (float y = face.getY(); y < face.getBottom(); y += 0.42f)
				g.fillRect(face.getX(), y, face.getWidth(), 0.12f);
			g.setColour(juce::Colour(0xffffffff).withAlpha(0.03f));
			for (float x = face.getX(); x < face.getRight(); x += 0.42f)
				g.fillRect(x, face.getY(), 0.12f, face.getHeight());
		}
		const juce::Rectangle<float> plateR(2.39f, 71.55f, 295.86f, 63.82f);
		g.setColour(juce::Colour(0xffc4d1cd)); // a light grey blue-green
		g.fillRect(plateR);
		g.setColour(juce::Colour(0xffeef2ee)); // a fine cream frame, then a thin slate rule
		g.drawRoundedRectangle(plateR.reduced(0.6f), 1.2f, 0.45f);
		g.setColour(juce::Colour(0xff55636a));
		g.drawRoundedRectangle(plateR.reduced(0.15f), 1.3f, 0.22f);
	}

	// Satin sheen and grain on the upper surfaces, a cooler sheen on the sub-panel.
	if constexpr (!skin::kFlat) {
		juce::ColourGradient sheen(juce::Colours::white.withAlpha(0.035f), 0, 0, juce::Colours::black.withAlpha(0.0f), 0, 70, false);
		g.setGradientFill(sheen);
		g.fillRect(0.0f, 0.0f, panel::kWidth, 69.98f);
	}
	// Seam between the tone strip and the middle section (a thin dark-grey rule, drawn as a
	// panel line), and the step down to the sub-panel.
	{
		juce::ColourGradient step(col(skin::kRim), 0, 69.98f, col(skin::kRim), 0, 71.55f, false);
		g.setGradientFill(step);
		g.fillRect(1.01f, 69.98f, 297.98f, 1.57f);
		if constexpr (!skin::kFlat) {
			g.setColour(juce::Colours::white.withAlpha(0.07f));
			g.fillRect(2.39f, 71.45f, 295.86f, 0.18f);
		}
		// shade along the sub-panel's left, right and front edges
				juce::ColourGradient front(col(skin::kRim), 0, 135.37f, col(skin::kRim), 0, 137.0f, false);
		g.setGradientFill(front);
		g.fillRect(0.0f, 135.37f, panel::kWidth, 1.63f);
		g.setColour(col(skin::kRim));
		g.fillRect(0.0f, 137.0f, panel::kWidth, 5.0f);
		if constexpr (!skin::kFlat) {
			g.setColour(juce::Colours::white.withAlpha(0.06f));
			g.fillRect(0.5f, 141.6f, panel::kWidth - 1, 0.2f);
		}
	}

	auto drawStars = [&] { if ((lemus::pixel::skinIndex() == 2 || lemus::pixel::skinIndex() == 6) && !lemus::pixel::flipped()) { // MIDNIGHT and COTTON CANDY: a scatter of tiny white stars across the dark face (fixed positions, drawn over the face fill, under the print)
		unsigned seed = 20241216u;
		auto rnd = [&seed]() { seed = seed * 1664525u + 1013904223u; return float((seed >> 8) & 0xffff) / 65535.0f; };
		for (int i = 0; i < 90; ++i) {
			const float x = 2.0f + rnd() * (panel::kWidth - 4.0f), y = 1.5f + rnd() * 67.0f, r = 0.24f + rnd() * 0.24f, a = 0.7f + rnd() * 0.3f;
			if (lemus::pixel::skinIndex() == 6) { // on the pale COTTON CANDY face a soft violet halo makes the white star read
				g.setColour(juce::Colour(0xff7a4aa8).withAlpha(0.28f));
				g.fillEllipse(x - r * 1.9f, y - r * 1.9f, r * 3.8f, r * 3.8f);
			}
			g.setColour(juce::Colours::white.withAlpha(a));
			g.fillEllipse(x - r, y - r, r * 2, r * 2);
			if (r > 0.38f) { // the brightest few get a faint cross
				g.setColour(juce::Colours::white.withAlpha(a * 0.4f));
				g.fillRect(x - r * 2.2f, y - 0.04f, r * 4.4f, 0.08f);
				g.fillRect(x - 0.04f, y - r * 2.2f, 0.08f, r * 4.4f);
			}
		}
	} };
	// Print, in layer order.
	// The lit edge along the foot of the keys (the fine lines between the keys are drawn live: see drawKeyGaps).
	const int bandIndex = findElement("fill_pattern_band");
	auto drawKeyLines = [&] {
		if (const int ref = findElement("lower_div_down_up"); ref >= 0) {
			g.setColour(col(skin::elementColour(el(ref))));
			const float kx0 = 74.31f;
			constexpr float bottom = 119.6f;
			{ // the lit edge along the foot of the keys, just above the band, as on the real keys
				g.setColour(juce::Colours::white.withAlpha(0.4f));
				g.fillRect(kx0 - 8.0f, bottom - 0.9f, 16.39f * 8.0f - 0.8f, 0.3f);
			}
		}
	};
	for (PType t : {PType::Fill, PType::Outline, PType::Line, PType::LabelBox, PType::OutlineBox, PType::Text, PType::Symbol, PType::Logo}) {
		if (skin::mc202 && t == PType::Fill) { // MC-202: the small mod knobs sit on a slightly darker inset plate, a section of their own above the switch row
			g.setColour(juce::Colour(0xff6a6c6f));
			g.fillRoundedRectangle(212.6f, 0.5f, 86.8f, 25.8f, 1.2f);
			g.setColour(juce::Colours::black.withAlpha(0.18f)); // a faint shade along its top edge: it is set into the panel
			g.fillRect(213.8f, 0.5f, 84.4f, 0.25f);
			g.setColour(juce::Colours::white.withAlpha(0.10f));
			g.fillRect(213.8f, 26.05f, 84.4f, 0.25f);
		}
		if (skin::mc202 && t == PType::Fill) { // MC-202: the boxes round the button groups are a light grey
			g.setColour(juce::Colour(skin::kLightBoxFill));
			for (const auto &b : skin::kLightBoxes)
				g.fillRoundedRectangle(b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0, 1.0f);
			for (const auto &b : skin::kLightBoxes) { // a fine lit top edge and a faint shade along the foot: the boxes sit just proud of the plate
				g.setColour(juce::Colours::white.withAlpha(0.32f));
				g.fillRect(b.x0 + 0.9f, b.y0 + 0.15f, b.x1 - b.x0 - 1.8f, 0.22f);
				g.setColour(juce::Colours::black.withAlpha(0.16f));
				g.fillRect(b.x0 + 0.9f, b.y1 - 0.37f, b.x1 - b.x0 - 1.8f, 0.22f);
			}
		}
		for (int i = 0; i < kElementCount; ++i)
			if (el(i).type == t) {
				if (t == PType::Fill && i == bandIndex)
					drawKeyLines();
				if (skin::mc202 && std::strcmp(el(i).id, "fill_patt_section_band") == 0)
					continue; // MC-202: no dark band behind PATT. SECTION, the plate shows through
				drawElement(g, i);
			}
		if (t == PType::Fill)
			drawStars();
	}
	drawPatternButton(g, kRandomX, m_hover.kind == HitKind::Random, m_drag.kind == HitKind::Random, 0xffdc2018u, juce::String(), kRandomX); // its label is the panel's own
	drawPatternButton(g, kWildX, m_hover.kind == HitKind::RandomWild, m_drag.kind == HitKind::RandomWild, 0xffe08a14u, "WILD", kWildX);
	drawPatternButton(g, kSafeX, m_hover.kind == HitKind::RandomSafe, m_drag.kind == HitKind::RandomSafe, 0xff2f8f4eu, "SAFE", kSafeX);

	// Knob scales and wells.
	for (const auto &k : m_knobs) {
		const Element &e = el(k.element);
		const auto c = centreOf(e);
		const bool large = e.extra > 15;
        const bool accentDecayKnob =
            std::strcmp(k.param, "accentdecay") == 0 ||
            std::strcmp(k.param, "filterfm") == 0 ||
            std::strcmp(k.param, "feedback") == 0 ||
		std::strcmp(k.param, "envrange") == 0 ||
            std::strcmp(k.param, "slidetime") == 0 ||
            std::strcmp(k.param, "softattack") == 0 ||
            std::strcmp(k.param, "keytrack") == 0 ||
        std::strcmp(k.param, "sublevel") == 0 ||
        std::strcmp(k.param, "subwavemorph") == 0 ||
        std::strcmp(k.param, "subfinetune") == 0 ||
            std::strcmp(k.param, "overdrive") == 0 ||
            std::strcmp(k.param, "unispread") == 0 ||
            std::strcmp(k.param, "stereospread") == 0 ||
            std::strcmp(k.param, "fmwavemorph") == 0 ||
            std::strcmp(k.param, "vcarelease") == 0 ||
            std::strcmp(k.param, "delayintensity") == 0 || std::strcmp(k.param, "reverbmix") == 0 || std::strcmp(k.param, "seqprob") == 0 ||
            std::strcmp(k.param, "userlevel") == 0 ||
            std::strcmp(k.param, "delaytime") == 0 ||
            std::strcmp(k.param, "delayfeedback") == 0 ||
            std::strcmp(k.param, "delaymix") == 0 ||
            std::strcmp(k.param, "lforate") == 0 ||

            std::strcmp(k.param, "lfodepth") == 0 ||
        std::strcmp(k.param, "velocitydepth") == 0 ||
        std::strcmp(k.param, "auxattack") == 0 ||
        std::strcmp(k.param, "auxdecay") == 0 ||
        std::strcmp(k.param, "auxfilter") == 0 ||
        std::strcmp(k.param, "auxvca") == 0 ||
        std::strcmp(k.param, "pitchenv") == 0 ||
        std::strcmp(k.param, "subpitchenv") == 0 ||
        std::strcmp(k.param, "vcaattack") == 0 ||
        std::strcmp(k.param, "vcfattack") == 0 ||
        std::strcmp(k.param, "lfo2rate") == 0 ||
        std::strcmp(k.param, "lfo2depth") == 0;
		const float tickSpan = skin::real ? 120.0f : 150.0f;
		g.setColour(col(skin::kText));
        if (large && std::strcmp(k.param, "volume") != 0 && std::strcmp(k.param, "tempo") != 0) {
            for (int i = 0; i <= 20; ++i) {
                const float a = juce::degreesToRadians(-tickSpan + (tickSpan / 10.0f) * i); // DNA REAL: the photo knob turns about 240 degrees, so the scale stops where it does
                const bool longTick = i % 2 == 0;
                const float r0 = 12.8f, r1 = longTick ? 14.83f : 13.72f;
                juce::Line<float> l(c.x + r0 * std::sin(a), c.y - r0 * std::cos(a), c.x + r1 * std::sin(a), c.y - r1 * std::cos(a));
                g.drawLine(l, 0.45f);
            }
        } else if (!large && !accentDecayKnob) {
			for (int i = 0; i <= 10; ++i) {
				if (i == 5)
					continue; // the square marker
				const float a = juce::degreesToRadians(-tickSpan + (tickSpan / 5.0f) * i);
				const float r0 = 8.66f, r1 = 10.41f;
				juce::Line<float> l(c.x + r0 * std::sin(a), c.y - r0 * std::cos(a), c.x + r1 * std::sin(a), c.y - r1 * std::cos(a));
				g.drawLine(l, 0.4f);
			}
		}
		// No well: the knobs sit straight on the black panel.
	}
	for (const auto &s : m_switches) {
		const Element &e = el(s.element);
		const auto c = centreOf(e);
		const float r = e.extra * 0.5f;
		g.setColour(col(skin::kKnobFace));
		g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
		g.setColour(col(skin::kText));
		g.drawEllipse(c.x - r, c.y - r, 2 * r, 2 * r, 0.4f);
	}
	// Key cut-outs and LED sockets.
	for (const auto &k : m_keys) {
		const Element &ke = el(k.element);
		const auto b = boxOf(ke);
		// Natural-key holes read as the plate; the sharp-key holes sit in a black printed band.
		const bool sharpKey = juce::String(ke.label).containsChar('#');
		g.setColour(col(sharpKey ? 0xff000000u : skin::kSubpanel));
		g.fillRoundedRectangle(b, 0.35f);
	}
	for (const auto &l : m_leds) {
		const Element &e = el(l.element);
		const auto c = centreOf(e);
		if (skin::real)
			continue; // no collar or ring behind the real skin's LEDs
		g.setColour(juce::Colours::black.withAlpha(0.55f));
		g.fillEllipse(c.x - 1.75f, c.y - 1.75f, 3.5f, 3.5f);
	}
}

// ====================================================================== live parts

// The colour of a knob meant to stay in the background: a lighter grey on a grey panel, a darker grey on a black one.
static uint32_t quietKnobFace()
{
	if (lemus::pixel::flipped()) return 0xff3a3b3eu; // INVERT ALL SKINS: dark grey knobs on a light background
	const juce::Colour bg = col(skin::kCase);
	return bg.interpolatedWith(juce::Colours::white, bg.getBrightness() > 0.3f ? 0.22f : 0.07f).getARGB();
}

bool HardwareView::isBarKnob(const Knob &k) { return std::strcmp(k.param, "unispread") == 0 || std::strcmp(k.param, "stereospread") == 0 || std::strcmp(k.param, "reverbmix") == 0; }

// What a knob belongs to, for the skins that colour by role (skin::variety): -1 none of them.
static int knobRole(const char *p)
{
	const juce::String s(p);
	for (const char *k : {"tuning", "sub", "fm", "sid", "waveform", "user", "wavepos", "unison", "unispread", "pitchenv", "slidetime"})
		if (s.startsWith(k)) return 0;
	for (const char *k : {"cutoff", "resonance", "envmod", "envrange", "decay", "accentdecay", "feedback", "filterfm", "keytrack", "mutate", "vcfattack", "overdrive", "drivetight"})
		if (s == k || (std::strcmp(k, "decay") == 0 && s == "decay")) return 1;
	for (const char *k : {"accent", "volume", "vcarelease", "softattack", "vcaattack", "aux", "velocity"})
		if (s.startsWith(k)) return 2;
	for (const char *k : {"lfo", "delay", "reverb", "stereospread", "tempo"})
		if (s.startsWith(k)) return 3;
	return -1;
}
static bool gQuietKnob = false; // set while a knob that should stay in the background is drawn (USER LVL, the bar's SPREAD knobs)

void HardwareView::drawKnob(juce::Graphics &g, const Knob &k, float v, bool hover)
{
	const Element &e = el(k.element);
	const auto c = centreOf(e);
    const bool large = e.extra > 15;
    const bool accentDecayKnob =
        std::strcmp(k.param, "accentdecay") == 0 ||
        std::strcmp(k.param, "filterfm") == 0 ||
        std::strcmp(k.param, "feedback") == 0 ||
        std::strcmp(k.param, "envrange") == 0 ||
        std::strcmp(k.param, "slidetime") == 0 ||
        std::strcmp(k.param, "softattack") == 0 ||
        std::strcmp(k.param, "keytrack") == 0 ||
        std::strcmp(k.param, "sublevel") == 0 ||
        std::strcmp(k.param, "subwavemorph") == 0 ||
        std::strcmp(k.param, "subfinetune") == 0 ||
        std::strcmp(k.param, "overdrive") == 0 ||
        std::strcmp(k.param, "unispread") == 0 ||
        std::strcmp(k.param, "stereospread") == 0 ||
        std::strcmp(k.param, "fmwavemorph") == 0 ||
        std::strcmp(k.param, "vcarelease") == 0 ||
        std::strcmp(k.param, "delayintensity") == 0 || std::strcmp(k.param, "reverbmix") == 0 || std::strcmp(k.param, "seqprob") == 0 ||
        std::strcmp(k.param, "userlevel") == 0 ||
        std::strcmp(k.param, "delaytime") == 0 ||
        std::strcmp(k.param, "delayfeedback") == 0 ||
        std::strcmp(k.param, "delaymix") == 0 ||
        std::strcmp(k.param, "lforate") == 0 ||

        std::strcmp(k.param, "lfodepth") == 0 ||
        std::strcmp(k.param, "velocitydepth") == 0 ||
        std::strcmp(k.param, "auxattack") == 0 ||
        std::strcmp(k.param, "auxdecay") == 0 ||
        std::strcmp(k.param, "auxfilter") == 0 ||
        std::strcmp(k.param, "auxvca") == 0 ||
        std::strcmp(k.param, "pitchenv") == 0 ||
        std::strcmp(k.param, "subpitchenv") == 0 ||
        std::strcmp(k.param, "vcaattack") == 0 ||
        std::strcmp(k.param, "vcfattack") == 0 ||
        std::strcmp(k.param, "lfo2rate") == 0 ||
        std::strcmp(k.param, "lfo2depth") == 0;

    const float knobScale = accentDecayKnob ? 0.66f : 1.0f;
    const float rSkirt = e.extra * 0.5f * knobScale;
	const float rDisc = rSkirt * (large ? 0.92f : accentDecayKnob ? 0.85f : 0.95f);
	const float angle = juce::degreesToRadians(-150.0f + 300.0f * v);
	const bool lfoKnob = std::strcmp(k.param, "lforate") == 0 || std::strcmp(k.param, "lfodepth") == 0;

	// The six tone knobs: the white rim (keyline and printed scale) turns through the rainbow with the
	// knob's value once it is moved off its default, and is plain white until then.
	juce::Colour rim = col(skin::kText);
	if (gQuietKnob)
		rim = rim.interpolatedWith(col(skin::kCase), 0.72f); // the keyline sinks into the panel
	const bool mainSix = large && (std::strcmp(k.param, "tuning") == 0 || std::strcmp(k.param, "cutoff") == 0 || std::strcmp(k.param, "resonance") == 0 ||
	                               std::strcmp(k.param, "envmod") == 0 || std::strcmp(k.param, "decay") == 0 || std::strcmp(k.param, "accent") == 0);
	if (mainSix) {
		if (auto *prm = m_proc.params().getParameter(k.param)) {
			const float t = juce::jmin(1.0f, std::abs(v - prm->getDefaultValue()) / 0.05f); // eases in, no jump
			rim = rim.interpolatedWith(juce::Colour::fromHSV(0.83f * v, 0.9f, 1.0f, 1.0f), t);
		}
	}
	// Printed scale: white ticks around the six tone knobs, and a fine ring around TEMPO.
	const float tickSpan = skin::real ? 120.0f : 150.0f;
	g.setColour(rim);
	if (large && std::strcmp(k.param, "volume") != 0 && std::strcmp(k.param, "tempo") != 0) {
		for (int i = 0; i <= 20; ++i) {
			const float a = juce::degreesToRadians(-tickSpan + (tickSpan / 10.0f) * i); // DNA REAL: the photo knob turns about 240 degrees, so the scale stops where it does
			const bool longTick = i % 2 == 0;
			const float r0 = mainSix ? 12.8f : 12.7f, r1 = mainSix ? (longTick ? 14.83f : 13.72f) : (longTick ? 13.3f : 13.05f);
			juce::Line<float> l(c.x + r0 * std::sin(a), c.y - r0 * std::cos(a), c.x + r1 * std::sin(a), c.y - r1 * std::cos(a));
			g.drawLine(l, mainSix ? 0.7f : 0.4f);
		}
	} else if (!large && !accentDecayKnob) {
		for (int i = 0; i <= 10; ++i) {
			if (i == 5)
				continue; // the square marker
			const float a = juce::degreesToRadians(-tickSpan + (tickSpan / 5.0f) * i);
			const float r0 = 8.66f, r1 = 10.41f;
			juce::Line<float> l(c.x + r0 * std::sin(a), c.y - r0 * std::cos(a), c.x + r1 * std::sin(a), c.y - r1 * std::cos(a));
			g.drawLine(l, 0.4f);
		}
	}

	// Flat black disc with a white keyline: the poster-cut silhouette of the knob.
	if (skin::monoKnobs) {
		if (false) { // (the soft offset shadow spilled past the ring: the bevelled bezel gives the depth now)
			g.setColour(juce::Colour::fromFloatRGBA(0, 0, 0, 0.16f));
			g.fillEllipse(c.x - rDisc * 1.02f + rDisc * 0.1f, c.y - rDisc * 1.02f + rDisc * 0.14f, 2.04f * rDisc, 2.04f * rDisc);
		}
		if (skin::silver) silverUnder(g, c.x, c.y, rDisc * 1.0f); else knobShadow(g, c.x, c.y, rDisc * 1.04f);
		monoknobs::knob(g, c.x, c.y, rDisc * 1.04f, v, large, skin::silver);
		if (skin::silver) silverOver(g, c.x, c.y, rDisc * 0.98f);
	} else if (skin::junoKnobs) {
		knobShadow(g, c.x, c.y, rDisc * 1.04f);
		auto line = junoknobs::lineFor(knobRole(k.param));
		if (gQuietKnob) line = line.interpolatedWith(juce::Colour(0xff2a2a2a), 0.5f);
		junoknobs::dial(g, c.x, c.y, rDisc * 1.04f, v, large, line);
	} else if (skin::real) {
		knobShadow(g, c.x, c.y, rDisc * 1.04f);
		realknobs::knob(g, c.x, c.y, rDisc * 1.04f, v);
	} else if (skin::tr808) { // 808: the big knobs a silver-ringed dial, the rest orange caps on black skirts
		if (large) tr808::bigDial(g, c.x, c.y, rDisc * 1.04f, angle);
		else { // the six main knobs a black dot, the small mod knobs a white one
			const juce::String pid(k.param);
			const bool six = pid == "tuning" || pid == "cutoff" || pid == "resonance" || pid == "envmod" || pid == "decay" || pid == "accent";
			tr808::knob(g, c.x, c.y, rDisc * 1.04f, angle, six ? juce::Colour(0xff111111) : juce::Colour(0xfff4f1e8));
		}
	} else if (skin::pop) { // POP SHOP: a flat yellow (big) or pink (small) disc in a bold black ring, a coral hub on the big ones
		g.setColour(juce::Colour(large ? 0xfff6dc45u : 0xffe85aa6u));
		g.fillEllipse(c.x - rDisc, c.y - rDisc, 2 * rDisc, 2 * rDisc);
		if (large) {
			g.setColour(juce::Colour(0xffee7364));
			g.fillEllipse(c.x - rDisc * 0.42f, c.y - rDisc * 0.42f, rDisc * 0.84f, rDisc * 0.84f);
			g.setColour(juce::Colour(0xff141414));
			g.drawEllipse(c.x - rDisc * 0.42f, c.y - rDisc * 0.42f, rDisc * 0.84f, rDisc * 0.84f, juce::jmax(0.3f, rDisc * 0.05f));
		}
		g.setColour(juce::Colour(0xff141414));
		g.drawEllipse(c.x - rDisc, c.y - rDisc, 2 * rDisc, 2 * rDisc, juce::jmax(0.35f, rDisc * 0.07f));
		// the pointer: a thick black arc segment hugging the rim, like the dial in the poster, and a line to the hub
		juce::Path arc;
		arc.addCentredArc(c.x, c.y, rDisc * 0.74f, rDisc * 0.74f, 0.0f, angle - 0.42f, angle + 0.42f, true);
		g.strokePath(arc, juce::PathStrokeType(juce::jmax(0.4f, rDisc * 0.14f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
		if (!large)
			g.drawLine(c.x, c.y, c.x + rDisc * 0.6f * std::sin(angle), c.y - rDisc * 0.6f * std::cos(angle), juce::jmax(0.35f, rDisc * 0.12f));
	} else if (skin::gel) {
		gel::gelDisc(g, c.x, c.y, rDisc, gel::babyBlue(), 0.3f);
	} else if (skin::ghibli) { // FAUXNET: a slate cap, lit softly from above, with a fine pale rim
		juce::ColourGradient cap(juce::Colour(0xff3a4a5c), c.x, c.y - rDisc, juce::Colour(0xff222d39), c.x, c.y + rDisc, false);
		g.setGradientFill(cap);
		g.fillEllipse(c.x - rDisc, c.y - rDisc, 2 * rDisc, 2 * rDisc);
		g.setColour(juce::Colour(0xffdfe6e2).withAlpha(0.55f));
		g.drawEllipse(c.x - rDisc, c.y - rDisc, 2 * rDisc, 2 * rDisc, juce::jmax(0.12f, rDisc * 0.04f));
	} else if (skin::mc202) { // MC-202: a matte dark cap; a very faint shadow and a slightly lighter rim for a touch of depth
		g.setColour(juce::Colour::fromFloatRGBA(0, 0, 0, 0.14f));
		g.fillEllipse(c.x - rDisc + rDisc * 0.06f, c.y - rDisc + rDisc * 0.09f, 2 * rDisc, 2 * rDisc);
		g.setColour(juce::Colour(0xff151618));
		g.fillEllipse(c.x - rDisc, c.y - rDisc, 2 * rDisc, 2 * rDisc);
		g.setColour(juce::Colour(0xff3a3c40));
		g.drawEllipse(c.x - rDisc + 0.12f, c.y - rDisc + 0.12f, 2 * rDisc - 0.24f, 2 * rDisc - 0.24f, juce::jmax(0.2f, rDisc * 0.04f));
	} else {
		g.setColour(skin::ghibli ? juce::Colour(0xff7f9470) : col(skin::kKnobFace)); // LHASA: the knobs take the frame's sage green
		g.fillEllipse(c.x - rDisc, c.y - rDisc, 2 * rDisc, 2 * rDisc);
		g.setColour(rim);
		g.drawEllipse(c.x - rDisc, c.y - rDisc, 2 * rDisc, 2 * rDisc, mainSix ? 0.55f : 0.4f);
		drawKnobGloss(g, c.x, c.y, rDisc, angle, v, juce::jmax(0.3f, rDisc * 0.06f));
	}
	if ((skin::mc202 || skin::ghibli) && !skin::real) { // MC-202 (and LHASA): the pointer is a short line from the middle out to the edge of the cap, orange on the big knobs, green on the small
		const bool modOr = std::strcmp(k.param, "vcaattack") == 0 || std::strcmp(k.param, "vcfattack") == 0 ||
		                   std::strcmp(k.param, "lfo2rate") == 0 || std::strcmp(k.param, "lfo2depth") == 0;
		juce::Colour lc = skin::ghibli ? juce::Colour(0xfff1ece0) : (large || modOr) ? juce::Colour(0xffeeaa3a) : juce::Colour(0xff6fe0a2);
		if (gQuietKnob)
			lc = lc.interpolatedWith(col(skin::kCase), 0.6f);
		const float r0 = rDisc * (skin::ghibli ? 0.45f : 0.22f), r1 = rDisc * (skin::ghibli ? 0.9f : 0.97f); // bold pointer, out to the very edge of the cap (FAUXNET: a slim cream one)
		g.setColour(lc);
		g.drawLine(c.x + r0 * std::sin(angle), c.y - r0 * std::cos(angle), c.x + r1 * std::sin(angle), c.y - r1 * std::cos(angle), juce::jmax(skin::ghibli ? 0.3f : 0.5f, rDisc * (skin::ghibli ? 0.07f : large ? 0.13f : 0.15f)));
	}
	// Position shown by one small orange dot, set in from the rim.
	if (!skin::real && !skin::monoKnobs && !skin::junoKnobs && !skin::mc202 && !skin::ghibli && !skin::pop && !skin::tr808) {
		const float dr = rDisc * (large ? 0.125f : 0.17f);
		const float dd = rDisc * 0.68f;
		// MC-202: the big knobs carry an orange dot, the small ones a green one; of the small MOD knobs, those that act on the filter,
		// the amplifier and the LFO are orange and the pitch ones green, by what they act on.
		const bool modOrange = std::strcmp(k.param, "vcaattack") == 0 || std::strcmp(k.param, "vcfattack") == 0 ||
		                       std::strcmp(k.param, "lfo2rate") == 0 || std::strcmp(k.param, "lfo2depth") == 0;
		auto dotCol = skin::gel ? juce::Colours::white : skin::mc202 ? ((large || modOrange) ? juce::Colour(0xffe8941c) : juce::Colour(0xff4fd08c)) : col(skin::kOrange);
		if (skin::variety != 0 && knobRole(k.param) >= 0)
			dotCol = juce::Colour(skin::roleColour(knobRole(k.param), true));
		if (gQuietKnob)
			dotCol = dotCol.interpolatedWith(col(skin::kCase), 0.6f);
		g.setColour(dotCol);
		g.fillEllipse(c.x + dd * std::sin(angle) - dr, c.y - dd * std::cos(angle) - dr, 2 * dr, 2 * dr);
	}
	if (hover) {
		g.setColour(juce::Colour(0x30ffffff));
		g.fillEllipse(c.x - rDisc, c.y - rDisc, 2 * rDisc, 2 * rDisc);
	}
}

void HardwareView::drawSwitch(juce::Graphics &g, const Switch &s, int pos, bool hover)
{
	const Element &e = el(s.element);
	const auto c = centreOf(e);
	const float rBase = e.extra * 0.5f;
	const float angle = juce::degreesToRadians(s.detentsDeg[size_t(juce::jlimit(0, int(s.detentsDeg.size()) - 1, pos))]);
	// Flat black disc, white keyline and a plain white pointer line, matching the tone knobs.
	if (skin::monoKnobs) {
		if (false) { // (no offset shadow: the bevelled bezel gives the depth)
			g.setColour(juce::Colour::fromFloatRGBA(0, 0, 0, 0.16f));
			g.fillEllipse(c.x - rBase * 1.02f + rBase * 0.1f, c.y - rBase * 1.02f + rBase * 0.14f, 2.04f * rBase, 2.04f * rBase);
		}
		if (skin::silver) silverUnder(g, c.x, c.y, rBase * 1.0f); else knobShadow(g, c.x, c.y, rBase * 1.04f);
		monoknobs::selector(g, c.x, c.y, rBase * 1.04f, juce::radiansToDegrees(angle), skin::silver);
		if (skin::silver) silverOver(g, c.x, c.y, rBase * 0.98f);
	} else if (skin::junoKnobs) { // the same black knob as the rest, uniform, its line in the Juno-6 colours
		knobShadow(g, c.x, c.y, rBase * 1.04f);
		junoknobs::selector(g, c.x, c.y, rBase * 1.04f, juce::radiansToDegrees(angle), junoknobs::lineFor(knobRole(s.param)));
	} else if (skin::real) {
		knobShadow(g, c.x, c.y, rBase * 1.04f);
		realknobs::selector(g, c.x, c.y, rBase * 1.04f, juce::radiansToDegrees(angle));
	} else if (skin::tr808) { // 808: a black selector with a red line
		tr808::selector(g, c.x, c.y, rBase * 1.04f, angle);
	} else if (skin::pop) { // POP SHOP: a flat yellow selector in a black ring, a black arc for its position
		g.setColour(juce::Colour(0xfff6dc45));
		g.fillEllipse(c.x - rBase, c.y - rBase, 2 * rBase, 2 * rBase);
		g.setColour(juce::Colour(0xff141414));
		g.drawEllipse(c.x - rBase, c.y - rBase, 2 * rBase, 2 * rBase, juce::jmax(0.35f, rBase * 0.07f));
		juce::Path arc;
		arc.addCentredArc(c.x, c.y, rBase * 0.72f, rBase * 0.72f, 0.0f, angle - 0.42f, angle + 0.42f, true);
		g.strokePath(arc, juce::PathStrokeType(juce::jmax(0.4f, rBase * 0.14f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
	} else if (skin::gel) {
		gel::gelDisc(g, c.x, c.y, rBase, gel::babyBlue(), 0.3f);
	} else if (skin::mc202) { // MC-202: no white ring; a very faint shadow and a slightly lighter rim give it a little depth
		g.setColour(juce::Colour::fromFloatRGBA(0, 0, 0, 0.14f));
		g.fillEllipse(c.x - rBase + rBase * 0.06f, c.y - rBase + rBase * 0.09f, 2 * rBase, 2 * rBase);
		g.setColour(juce::Colour(0xff151618));
		g.fillEllipse(c.x - rBase, c.y - rBase, 2 * rBase, 2 * rBase);
		g.setColour(juce::Colour(0xff3a3c40));
		g.drawEllipse(c.x - rBase + 0.15f, c.y - rBase + 0.15f, 2 * rBase - 0.3f, 2 * rBase - 0.3f, 0.3f);
		drawKnobGloss(g, c.x, c.y, rBase, angle, 0.5f, juce::jmax(0.25f, rBase * 0.045f));
	} else {
		g.setColour(skin::ghibli ? juce::Colour(0xff2b3846) : col(skin::kKnobFace));
		g.fillEllipse(c.x - rBase, c.y - rBase, 2 * rBase, 2 * rBase);
		g.setColour(col(skin::kText));
		g.drawEllipse(c.x - rBase, c.y - rBase, 2 * rBase, 2 * rBase, 0.4f);
		drawKnobGloss(g, c.x, c.y, rBase, angle, 0.5f, juce::jmax(0.25f, rBase * 0.045f));
	}
	if (!skin::real && !skin::monoKnobs && !skin::junoKnobs && !skin::pop && !skin::tr808) {
		const float dr = rBase * 0.125f, dd = rBase * 0.68f;
		g.setColour(skin::gel ? juce::Colours::white : col(skin::kOrange));
		g.fillEllipse(c.x + dd * std::sin(angle) - dr, c.y - dd * std::cos(angle) - dr, 2 * dr, 2 * dr);
	}
	if (hover) {
		g.setColour(juce::Colour(0x28ffffff));
		g.fillEllipse(c.x - rBase, c.y - rBase, 2 * rBase, 2 * rBase);
	}
}

void HardwareView::drawKey(juce::Graphics &g, const Key &k, bool down)
{
	const Element &e = el(k.element);
	const auto hole = boxOf(e);
	const float inset = 0.42f;
	auto cap = hole.reduced(inset);
	if (down)
		cap = cap.translated(0.1f, 0.25f);
	// Flat black caps: naturals carry a grey keyline, sharps a white one, as on the grey plate.
	const bool sharpKey = juce::String(e.label).containsChar('#');
	const auto edge = sharpKey ? col(skin::darkPlate ? 0xff000000u : 0xffffffffu) : juce::Colour(skin::kPlateEdge);
	if (skin::silver) { // SILVERBOX: DNA BLACK's cap, in flat silver: one fill, a fine dark keyline, the thin highlight down the right
		g.setColour(juce::Colour(down ? 0xffa9acae : 0xffc6c8ca));
		g.fillRoundedRectangle(cap, 0.45f);
		g.setColour(juce::Colour(0xff4a4c4f).withAlpha(down ? 0.6f : 1.0f));
		g.drawRoundedRectangle(cap.reduced(0.14f), 0.4f, 0.25f);
		const float hx = cap.getRight() - juce::jmax(0.9f, cap.getWidth() * 0.14f);
		g.setColour(juce::Colours::white.withAlpha(down ? 0.5f : 0.95f));
		g.fillRect(hx, cap.getY() + cap.getHeight() * 0.07f, cap.getWidth() > 6.0f ? 0.5f : 0.4f, cap.getHeight() * 0.78f);
		return;
	}
	if (skin::tr808) { // 808: the lower row's 12 keys in four runs of three (red, orange, yellow, white), the sharps black;
		// RUN/STOP red-orange, TAP orange, the other buttons light grey
		static const char *order[12] = {"key_C", "key_D", "key_E", "key_F", "key_G", "key_A", "key_B", "key_C2", "key_down", "key_up", "key_accent", "key_slide"};
		static const char *sharps[5][2] = {{"key_Cs", "key_C"}, {"key_Ds", "key_D"}, {"key_Fs", "key_F"}, {"key_Gs", "key_G"}, {"key_As", "key_A"}};
		const char *id = e.id;
		for (auto &s : sharps) if (std::strcmp(id, s[0]) == 0) { // the sharps: black caps, a fine grey edge so they read on the black field
			tr808::key(g, cap, juce::Colour(0xff1d1d1d), down);
			g.setColour(juce::Colour(0xff8a8a87).withAlpha(down ? 0.5f : 0.9f));
			g.drawRoundedRectangle(cap.reduced(0.12f), 0.35f, 0.22f);
			return;
		}
		juce::Colour fill(0xffdcddd8);
		for (int i = 0; i < 12; ++i) if (std::strcmp(id, order[i]) == 0) fill = tr808::keyColour(i / 3);
		if (std::strcmp(e.id, "key_run_stop") == 0) fill = juce::Colour(0xffe5502f);
		if (std::strcmp(e.id, "key_tap") == 0) fill = juce::Colour(0xfff07a32);
		tr808::key(g, cap, fill, down);
		return;
	}
	if (skin::real) { // glossy black caps with a bevel and a soft shadow
		realart::keyCap(g, cap, sharpKey, down, 0.5f);
		return;
	}
	if (skin::acid) { // neon-green keys on the black plate
		g.setColour(sharpKey ? juce::Colour(0xff000000) : juce::Colour(0xff000000));
		g.fillRoundedRectangle(cap, 0.5f);
		g.setColour(juce::Colour(0xffe8eaec).withAlpha(down ? 1.0f : sharpKey ? 0.7f : 0.9f)); // a very light grey outline
		g.drawRoundedRectangle(cap.reduced(0.12f), 0.5f, 0.28f);
		if (down) { g.setColour(juce::Colour(0xff7dff2e).withAlpha(0.35f)); g.fillRoundedRectangle(cap, 0.5f); }
		return;
	}
	if (skin::waldo) { // cartoon keys: fat dark outline, flat colour, a white gloss; blue on the indigo plate
		const juce::Colour fill = sharpKey ? juce::Colour(0xff0a0f2c) : juce::Colour(0xfffaf5e4);
		g.setColour(fill);
		g.fillRoundedRectangle(cap, 0.9f);
		g.setColour(sharpKey ? waldo::electric() : waldo::ink());
		g.drawRoundedRectangle(cap.reduced(0.12f), 0.9f, 0.34f);
		g.setColour((sharpKey ? juce::Colours::white : waldo::electric()).withAlpha(down ? 0.0f : sharpKey ? 0.25f : 0.55f));
		g.fillRoundedRectangle(cap.getX() + 0.35f, cap.getY() + 0.4f, cap.getWidth() * 0.22f, cap.getHeight() * 0.55f, 0.3f);
		if (down) { g.setColour(waldo::yellow().withAlpha(0.5f)); g.fillRoundedRectangle(cap, 0.9f); }
		return;
	}
	if (skin::ghibli) { // soft cream keys, brown outline; the sharps are deep brown
		g.setColour(sharpKey ? juce::Colour(0xff2a2d31) : juce::Colour(0xffe4f2fc));
		g.fillRoundedRectangle(cap, 0.8f);
		g.setColour(sharpKey ? juce::Colour(0xff55595e) : juce::Colour(0xff8c8f93));
		g.drawRoundedRectangle(cap.reduced(0.12f), 0.8f, 0.3f);
		g.setColour(juce::Colours::white.withAlpha(down ? 0.0f : 0.55f));
		g.fillRoundedRectangle(cap.getX() + 0.35f, cap.getY() + 0.4f, cap.getWidth() * 0.2f, cap.getHeight() * 0.5f, 0.3f);
		if (down) { g.setColour(juce::Colour(0xff7fb069).withAlpha(0.5f)); g.fillRoundedRectangle(cap, 0.8f); }
		return;
	}
	if (skin::gel) { // COTTON CANDY: pink-white caps with a fine pink edge and the thin light line down the right
		g.setColour(juce::Colour(down ? 0xfff1d3e1 : 0xfffcecf3));
		g.fillRoundedRectangle(cap, 0.45f);
		g.setColour(juce::Colour(0xffe596b9).withAlpha(down ? 0.7f : 1.0f));
		g.drawRoundedRectangle(cap.reduced(0.12f), 0.4f, 0.24f);
		const float hx = cap.getRight() - juce::jmax(0.9f, cap.getWidth() * 0.14f);
		g.setColour(juce::Colours::white.withAlpha(down ? 0.5f : 0.95f));
		g.fillRect(hx, cap.getY() + cap.getHeight() * 0.07f, cap.getWidth() > 6.0f ? 0.5f : 0.4f, cap.getHeight() * 0.78f);
		return;
	}
	juce::Colour capFace = col(down ? skin::kKeyCapFaceLo : skin::kKeyCapFace);
	if (skin::mc202) { // MC-202: white caps on the white keys, black on the sharps, pale blue on the function buttons
		const juce::String id(e.id);
		const bool note = id.startsWithIgnoreCase("key_") && juce::String("C D E F G A B C2 Cs Ds Fs Gs As").contains(id.substring(4)) && id.length() <= 6;
		if (note)
			capFace = sharpKey ? juce::Colour(down ? 0xff000000u : 0xff111113u) : juce::Colour(down ? 0xffc2c8cd : 0xffdde1e4u);
	}
	g.setColour(capFace);
	g.fillRoundedRectangle(cap, 0.45f);
	g.setColour(down ? edge.withAlpha(0.55f) : edge);
	g.drawRoundedRectangle(cap.reduced(0.14f), 0.4f, 0.25f);
	// The small highlight: one thin light line down the right of the cap, a little dimmer while pressed.
	{
		const float hx = cap.getRight() - juce::jmax(0.9f, cap.getWidth() * 0.14f);
		g.setColour(juce::Colour(0xffc8c8c8).withAlpha(down ? 0.5f : 1.0f)); // the original grey, but thicker, longer and fully solid so the fine line reads
		g.fillRect(hx, cap.getY() + cap.getHeight() * 0.07f, cap.getWidth() > 6.0f ? 0.5f : 0.4f, cap.getHeight() * 0.78f);
	}
}

void HardwareView::drawRandomButton(juce::Graphics &g)
{
	// A small red button with the same thin light highlight as the keys.
	const bool hover = m_hover.kind == HitKind::Random, pressed = m_drag.kind == HitKind::Random;
	const float r = 2.3f, cx = kRandomX, cy = kRandomY + (pressed ? 0.15f : 0.0f);
	if (skin::real) {
		realart::dome(g, cx, cy, r, juce::Colour(pressed ? 0xff9c1010 : hover ? 0xffff3a30 : 0xffdc2018), pressed);
		return;
	}
	g.setColour(juce::Colour(0xff6a6a6a));
	g.fillEllipse(cx - r - 0.35f, cy - r - 0.35f, 2 * (r + 0.35f), 2 * (r + 0.35f));
	g.setColour(juce::Colour(pressed ? 0xff9c1010 : hover ? 0xffff3a30 : 0xffdc2018));
	g.fillEllipse(cx - r, cy - r, 2 * r, 2 * r);
	juce::Path hl;
	hl.addCentredArc(cx, cy, r * 0.68f, r * 0.68f, 0.0f, 0.35f, 1.25f, true);
	g.setColour(juce::Colour(0xffffd2cc).withAlpha(pressed ? 0.35f : 0.85f));
	g.strokePath(hl, juce::PathStrokeType(0.26f));
}

void HardwareView::drawPatternButton(juce::Graphics &g, float cx, bool hover, bool pressed, juce::uint32 colour, const juce::String &label, float labelX, float cyIn)
{
	// A little brother of the RANDOM button: same outline and highlight, its own colour, its label below.
	const float r = 2.0f, cy = (cyIn >= 0.0f ? cyIn : kRandomY) + (pressed ? 0.15f : 0.0f);
	if (!skin::real && !skin::monoKnobs) {
		g.setColour(juce::Colour(0xff6a6a6a));
		g.fillEllipse(cx - r - 0.3f, cy - r - 0.3f, 2 * (r + 0.3f), 2 * (r + 0.3f));
	}
	const juce::Colour c(colour);
	if (skin::real) {
		realart::dome(g, cx, cy, r, pressed ? c.darker(0.2f) : hover ? c.brighter(0.25f) : c, pressed);
	} else {
		g.setColour(pressed ? c.darker(0.2f) : hover ? c.brighter(0.25f) : c); // pressed used to be darker(0.35)
		g.fillEllipse(cx - r, cy - r, 2 * r, 2 * r);
		if (!lemus::pixel::flipped()) { // INVERT ALL SKINS: no highlight on the buttons
			juce::Path hl;
			hl.addCentredArc(cx, cy, r * 0.68f, r * 0.68f, 0.0f, 0.35f, 1.25f, true);
			g.setColour(juce::Colours::white.withAlpha(pressed ? 0.3f : 0.7f));
			g.strokePath(hl, juce::PathStrokeType(0.24f));
		}
	}
	if (label.isNotEmpty())
		drawLegendPath(g, label, {labelX - 4.2f, (cyIn >= 0.0f ? cyIn + 3.4f : 65.9f), 8.4f, 1.1f}, legendFont(PFont::HelvMedium, 1.485f), col(skin::kText), false);
}

bool HardwareView::ledOnSharpBand(juce::Point<float> c) const
{
	for (const auto &k : m_keys) {
		if (!juce::String(el(k.element).label).containsChar('#'))
			continue;
		const auto b = boxOf(el(k.element));
		if (c.x >= b.getX() - 0.5f && c.x <= b.getRight() + 0.5f && c.y < b.getY() + 1.0f && c.y > b.getY() - 6.0f)
			return true;
	}
	return false;
}

void HardwareView::drawLed(juce::Graphics &g, const Led &l, float level)
{
	const Element &e = el(l.element);
	const auto c = centreOf(e);
	const float r = 1.5f;
	level = juce::jlimit(0.0f, 1.0f, level);
	if (skin::silver) { // the dark lens, and the user's glowing red LED over it as it blinks
		g.setColour(juce::Colour(0xff4a0c0a));
		g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
		g.setColour(juce::Colour(0xff1c0605));
		g.drawEllipse(c.x - r, c.y - r, 2 * r, 2 * r, 0.25f);
		if (level > 0.01f) photoparts::led(g, c.x, c.y, r * 0.8f, level);
		return;
	}
	if (skin::real) {
		realart::led(g, c.x, c.y, r * 1.01f, level);
		return;
	}
	// Flat indicator: a plain lens, bright when on, dark red when off. No glow or specular.
	const juce::Colour unlit = col(c_led_unlit), lit = col(c_led_lit);
	const juce::Colour body = level > 0.02f ? lit : unlit;
	g.setColour(body);
	g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
	g.setColour(body.darker(0.55f));
	g.drawEllipse(c.x - r, c.y - r, 2 * r, 2 * r, 0.25f);
}

void HardwareView::drawWaveformSwitch(juce::Graphics &g, int position)
{
	// The same slide switch as the row below it: SAW, SUB (the sub-oscillator alone) or SQR, with
	// the printed WAVEFORM name under it (the old glyphs and pointer are not drawn any more).
	const juce::Rectangle<float> slot(28.15f, 0.4f, 11.0f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 3);
	const int count = 3;
	const char *const names[3] = {"SAW", "SUB", "SQR"};
	const float boxW = 5.0f;
	for (int i = 0; i < count; ++i) {
		const float cx = slideDetentCentre(slot, i, count);
		drawLegendPath(g, names[i], {cx - 0.5f * boxW, slot.getBottom() + 0.45f, boxW, 1.4f},
		               legendFont(PFont::HelvMedium, 1.2f), col(skin::kText), false);
	}
}


void HardwareView::drawSweepSpeedSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot = rowSlot({138.4f, 34.0f, 13.5f, 3.0f});
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 3);
	drawSlideDetents(g, slot, {"F", "N", "S"}, kSlideDetentCap, col(skin::kText));
	drawSlideName(g, slot, "ACCENT SWEEP");
}

void HardwareView::drawVelocityDestinationSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot = rowSlot({174.8f, 34.0f, 13.5f, 3.0f});
	position = juce::jlimit(0, 3, position);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 4);
	const bool hovered = m_hover.kind == HitKind::VelocityDestination;
	drawSlideDetents(g, slot, {"OFF", "VCA", "VCF", "BOTH"}, 1.35f, col(skin::kText),
	                 hovered ? position : -1, col(skin::kOrange));
	drawSlideName(g, slot, "VEL TO");
}

void HardwareView::drawFilterModeSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot = rowSlot({83.8f, 34.0f, 16.0f, 3.0f});
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 4);
	drawSlideDetents(g, slot, {"LP", "BP", "SEM", "HP"}, kSlideDetentCap, col(skin::kText));
	drawSlideName(g, slot, "FILTER MODE");
}

void HardwareView::drawFilterSlopeSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot = rowSlot({102.0f, 34.0f, 13.5f, 3.0f});
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 3);
	drawSlideDetents(g, slot, {"12", "24", "48"}, kSlideDetentCap, col(skin::kText));
	drawSlideName(g, slot, "FILTER SLOPE");
}

void HardwareView::drawAccentSweepModeSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot = rowSlot({156.6f, 34.0f, 13.5f, 3.0f});
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 3);
	drawSlideDetents(g, slot, {"OFF", "HI", "NORM"}, 1.4f, col(skin::kText));
	drawSlideName(g, slot, "ACC MODE");
}

void HardwareView::drawResonanceRangeSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot = rowSlot({120.2f, 34.0f, 13.5f, 3.0f});
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 2);
	drawSlideDetents(g, slot, {"NORM", "EXT"}, 1.45f, col(skin::kText));
	drawSlideName(g, slot, "RESONANCE");
}

void HardwareView::drawLfoDestinationSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot = rowSlot({193.0f, 34.0f, 13.5f, 3.0f});
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 4);
	drawSlideDetents(g, slot, {"VCF", "VCO", "VCA", "SUB"}, 1.35f, col(skin::kText));
	drawSlideName(g, slot, "LFO DEST");
}

void HardwareView::drawLfo2DestinationSwitch(juce::Graphics &g, int position)
{
	// LFO 2's selectors: a column left of the track rotary, the same kind of switch as LFO 1's.
	const juce::Rectangle<float> slot = rowSlot({229.4f, 34.0f, 13.5f, 3.0f});
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 4);
	drawSlideDetents(g, slot, {"VCF", "VCO", "VCA", "SUB"}, 1.35f, col(skin::kText));
	drawSlideName(g, slot, "LFO2 DEST");
}

void HardwareView::drawLfo2WaveSwitch(juce::Graphics &g, int position)
{
	position = juce::jlimit(0, 5, position);
	const juce::Rectangle<float> slot = rowSlot({246.55f, 34.0f, 15.6f, 3.0f}); // 2.1 mm longer than the other sliders: the six glyphs spread out
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 6);

	// Six waveform glyphs, each centred over its selector detent.
	for (int i = 0; i < 6; ++i) {
		const float cx = slideDetentCentre(slot, i, 6);
		const float top = 28.0f;
		const float height = 2.2f;
		const float width = 2.0f;
		g.setColour(i == position ? col(skin::kOrange) : juce::Colour(0xff999999));
		juce::Path p;
		auto point = [&](float x, float y) {
			return juce::Point<float>(cx - width * 0.5f + x * width, top + y * height);
		};
		switch (i) {
		case 0: // sine
			for (int n = 0; n <= 20; ++n) {
				const float t = float(n) / 20.0f;
				const auto q = point(t, 0.5f - 0.43f * std::sin(t * juce::MathConstants<float>::twoPi));
				if (n == 0) p.startNewSubPath(q);
				else p.lineTo(q);
			}
			break;
		case 1: // triangle
			p.startNewSubPath(point(0.0f, 0.92f));
			p.lineTo(point(0.5f, 0.08f));
			p.lineTo(point(1.0f, 0.92f));
			break;
		case 2: // saw
			p.startNewSubPath(point(0.0f, 0.92f));
			p.lineTo(point(1.0f, 0.08f));
			p.startNewSubPath(point(1.0f, 0.08f));
			p.lineTo(point(1.0f, 0.92f));
			break;
		case 3: // square
			p.startNewSubPath(point(0.0f, 0.9f));
			p.lineTo(point(0.0f, 0.1f));
			p.lineTo(point(0.5f, 0.1f));
			p.lineTo(point(0.5f, 0.9f));
			p.lineTo(point(1.0f, 0.9f));
			break;
		case 4: // sample and hold
			p.startNewSubPath(point(0.0f, 0.75f));
			p.lineTo(point(0.18f, 0.75f));
			p.lineTo(point(0.18f, 0.25f));
			p.lineTo(point(0.48f, 0.25f));
			p.lineTo(point(0.48f, 0.62f));
			p.lineTo(point(0.76f, 0.62f));
			p.lineTo(point(0.76f, 0.12f));
			p.lineTo(point(1.0f, 0.12f));
			break;
		case 5: // noise
			p.startNewSubPath(point(0.0f, 0.55f));
			p.lineTo(point(0.14f, 0.12f));
			p.lineTo(point(0.30f, 0.88f));
			p.lineTo(point(0.46f, 0.28f));
			p.lineTo(point(0.62f, 0.72f));
			p.lineTo(point(0.78f, 0.08f));
			p.lineTo(point(1.0f, 0.58f));
			break;
		}
		g.strokePath(p, juce::PathStrokeType(0.22f));
	}
	drawLegendPath(g, "LFO2 WAVE", {slot.getX() - 0.5f, slot.getY() - 3.35f, slot.getWidth() + 1.0f, 2.6f}, legendFont(PFont::HelvMedium, kSlideNameCap), col(skin::kText), true);
}

void HardwareView::drawLfo2ModeSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot = rowSlot({284.0f, 34.0f, 13.5f, 3.0f});
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 2);
	drawSlideDetents(g, slot, {"FREE", "SYNC"}, 1.45f, col(skin::kText));
	drawLegendPath(g, "LFO2 MODE", {slot.getX() - 0.5f, slot.getY() - 3.35f, slot.getWidth() + 1.0f, 2.6f}, legendFont(PFont::HelvMedium, kSlideNameCap), col(skin::kText), true);
}

void HardwareView::drawLfoWaveSwitch(juce::Graphics &g, int position)
{
	position = juce::jlimit(0, 5, position);
	const juce::Rectangle<float> slot = rowSlot({210.15f, 34.0f, 15.6f, 3.0f}); // 2.1 mm longer than the other sliders: the six glyphs spread out
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 6);

	// Six waveform glyphs, each centred over its selector detent.
	for (int i = 0; i < 6; ++i) {
		const float cx = slideDetentCentre(slot, i, 6);
		const float top = 27.5f;
		const float height = 2.5f;
		const float width = 2.0f;
		g.setColour(i == position ? col(skin::kOrange) : juce::Colour(0xff999999));
		juce::Path p;
		auto point = [&](float x, float y) {
			return juce::Point<float>(cx - width * 0.5f + x * width, top + y * height);
		};
		switch (i) {
		case 0: // sine
			for (int n = 0; n <= 20; ++n) {
				const float t = float(n) / 20.0f;
				const auto q = point(t, 0.5f - 0.43f * std::sin(t * juce::MathConstants<float>::twoPi));
				if (n == 0) p.startNewSubPath(q);
				else p.lineTo(q);
			}
			break;
		case 1: // triangle
			p.startNewSubPath(point(0.0f, 0.92f));
			p.lineTo(point(0.5f, 0.08f));
			p.lineTo(point(1.0f, 0.92f));
			break;
		case 2: // saw
			p.startNewSubPath(point(0.0f, 0.92f));
			p.lineTo(point(1.0f, 0.08f));
			p.startNewSubPath(point(1.0f, 0.08f));
			p.lineTo(point(1.0f, 0.92f));
			break;
		case 3: // square
			p.startNewSubPath(point(0.0f, 0.9f));
			p.lineTo(point(0.0f, 0.1f));
			p.lineTo(point(0.5f, 0.1f));
			p.lineTo(point(0.5f, 0.9f));
			p.lineTo(point(1.0f, 0.9f));
			break;
		case 4: // sample and hold
			p.startNewSubPath(point(0.0f, 0.75f));
			p.lineTo(point(0.18f, 0.75f));
			p.lineTo(point(0.18f, 0.25f));
			p.lineTo(point(0.48f, 0.25f));
			p.lineTo(point(0.48f, 0.62f));
			p.lineTo(point(0.76f, 0.62f));
			p.lineTo(point(0.76f, 0.12f));
			p.lineTo(point(1.0f, 0.12f));
			break;
		case 5: // noise
			p.startNewSubPath(point(0.0f, 0.55f));
			p.lineTo(point(0.14f, 0.12f));
			p.lineTo(point(0.30f, 0.88f));
			p.lineTo(point(0.46f, 0.28f));
			p.lineTo(point(0.62f, 0.72f));
			p.lineTo(point(0.78f, 0.08f));
			p.lineTo(point(1.0f, 0.58f));
			break;
		}
		g.strokePath(p, juce::PathStrokeType(0.22f));
	}
	drawSlideName(g, slot, "LFO 1 WAVE");
}

void HardwareView::drawLfoModeSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot = rowSlot({229.4f, 34.0f, 13.5f, 3.0f});
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 2);
	drawSlideDetents(g, slot, {"FREE", "SYNC"}, 1.45f, col(skin::kText));
	drawSlideName(g, slot, "LFO MODE");
}

void HardwareView::drawSubOctaveSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot = rowSlot({65.6f, 34.0f, 13.5f, 3.0f});
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 5);
	drawSlideDetents(g, slot, {"-2", "-1", "0", "+1", "+2"}, 1.35f, col(skin::kText));
	drawSlideName(g, slot, "SUB OCT");
}

void HardwareView::drawDroneSwitch(juce::Graphics &g, bool on)
{
	const juce::Rectangle<float> slot = rowSlot({284.0f, 34.0f, 13.5f, 3.0f}); // beside ATK DEST
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, on ? 1 : 0, 2);
	drawSlideDetents(g, slot, {"OFF", "ON"}, 1.35f, col(skin::kText), on ? 1 : -1, col(skin::kOrange));
	drawSlideName(g, slot, "DRONE");
}

// SID: the main oscillator becomes a C64 SID-style one (SAW and SQR positions); the SUB stays analog.
void HardwareView::drawSidSwitch(juce::Graphics &g, bool on)
{
	// Laid out exactly like the WAVEFORM switch beside it: the OFF / ON names under the slot, the printed
	// SID name under them, all in the same print.
	const juce::Rectangle<float> slot(46.3f, 0.4f, 11.0f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, on ? 1 : 0, 2);
	const char *const names[2] = {"OFF", "ON"};
	const float boxW = 4.0f;
	for (int i = 0; i < 2; ++i) {
		const float cx = slideDetentCentre(slot, i, 2);
		drawLegendPath(g, names[i], {cx - 0.5f * boxW, slot.getBottom() + 0.45f, boxW, 1.4f},
		               legendFont(PFont::HelvMedium, 1.2f), col(skin::kText), false);
	}
	drawLegendPath(g, "SID", {slot.getX(), 5.42f, slot.getWidth(), 1.75f}, legendFont(PFont::HelvMedium, 1.75f), col(skin::kText), false);
}

// USER WAVE: the main oscillator plays the user's wavetable (dropped in the MODS drawer). Left of the WAVEFORM switch, laid out like SID.
void HardwareView::drawUserWaveSwitch(juce::Graphics &g, bool on)
{
	// In the switch row, where DRONE used to be, laid out like the others there: OFF / ON over the slot, the name over them.
	const juce::Rectangle<float> slot = rowSlot({9.7f, 34.0f, 13.5f, 3.0f});
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, on ? 1 : 0, 2);
	drawSlideDetents(g, slot, {"OFF", "ON"}, 1.35f, col(skin::kText), on ? 1 : -1, col(skin::kOrange));
	drawSlideName(g, slot, "USER WAVE");
}

// FILTER TYPE: 303 (the original diode ladder), OTA or MOG. It sits in the corner where the white
// divider beside the main oscillator section meets the line above the switch row, on a red plate
// that stays obvious on every skin.
void HardwareView::drawFilterTypeSwitch(juce::Graphics &g, int position)
{
	const juce::Colour red(skin::mc202 ? 0xff8fc1ea : 0xffff3b2a); // MC-202: blue in place of red
	g.saveState();
	g.addTransform(juce::AffineTransform::translation(-17.75f, -32.85f).scaled(0.84f).translated(67.5f, 20.3f));
	const juce::Rectangle<float> slot(11.0f, 34.0f, 13.5f, 3.0f); // drawn scaled, by the logo: not part of the row
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 3);
	drawSlideDetents(g, slot, {"303", "OTA", "MOG"}, 1.45f, col(skin::kText), position, red);
	drawSlideName(g, slot, "FILTER", skin::mc202 ? juce::Colour(0xffe8941c) : col(skin::kOrange));
	g.restoreState();
}

// VOICES: MONO (the one 303 voice) or POLY (four voices from MIDI). Just above the FILTER switch.
void HardwareView::drawVoicesSwitch(juce::Graphics &g, bool poly)
{
	const juce::Colour red(skin::mc202 ? 0xff8fc1ea : 0xffff3b2a); // MC-202: blue in place of red
	g.saveState();
	g.addTransform(juce::AffineTransform::translation(-17.75f, -32.85f).scaled(0.84f).translated(67.5f, 11.9f));
	const juce::Rectangle<float> slot(11.0f, 34.0f, 13.5f, 3.0f); // drawn scaled, by the logo: not part of the row
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, poly ? 1 : 0, 2);
	drawSlideDetents(g, slot, {"MONO", "POLY"}, 1.45f, col(skin::kText), poly ? 1 : 0, red);
	drawSlideName(g, slot, "VOICES", skin::mc202 ? juce::Colour(0xffe8941c) : col(skin::kOrange));
	g.restoreState();
}

// VOICE COUNT: how many of POLY's four voices are dealt notes (2, 3 or 4). Above the MONO/POLY switch.
void HardwareView::drawVoiceCountSwitch(juce::Graphics &g, int count, bool poly)
{
	const juce::Colour red(skin::mc202 ? 0xff8fc1ea : 0xffff3b2a); // MC-202: blue in place of red
	g.saveState();
	g.addTransform(juce::AffineTransform::translation(-17.75f, -32.85f).scaled(0.84f).translated(67.5f, 3.9f));
	const juce::Rectangle<float> slot(11.0f, 34.0f, 13.5f, 3.0f); // drawn scaled, by the logo: not part of the row
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, count, 3);
	drawSlideDetents(g, slot, {"2", "3", "4"}, 1.45f, col(skin::kText), count, poly ? red : col(skin::kOrange));
	drawSlideName(g, slot, "COUNT", skin::mc202 ? juce::Colour(0xffe8941c) : col(skin::kOrange));
	g.restoreState();
}

// TIME DIV: the pattern generator's speed against the tempo (knob or host): 1/2, 2/3, 1, 3/2, 2. Under
// the tempo knob's SLOW mark.
void HardwareView::drawTimeDivSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot(33.0f, 64.6f, 13.5f, 3.0f); // DIV: on one line with the DIST switch by VOLUME, the same size // the same length and height as the other slide switches
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 6);
	static const char *const kLabels[6] = {"1/4", "1/2", "2/3", "1", "3/2", "2"};
	for (int i = 0; i < 6; ++i) {
		const float mid = slot.getCentreX();
		const float cx = mid + (slideDetentCentre(slot, i, 6) - mid) * 1.22f; // labels spread a little wider than the detents so they are not cramped
		drawLegendPath(g, kLabels[i], {cx - 1.5f, slot.getBottom() + 0.6f, 3.0f, 1.4f},
		               legendFont(PFont::HelvMedium, 1.1f), i == position ? col(skin::kOrange) : col(skin::kText), false);
	}
	drawLegendPath(g, "DIV", {slot.getRight() + 1.2f, 69.3f, 6.0f, 2.0f},
	               legendFont(PFont::HelvMedium, 1.45f), col(skin::kText), true);
}

// DIST: PRE / POST - the distortion sits before the filter or after it. Under VOLUME, the mirror of DIV under TEMPO.
void HardwareView::drawDriveSwitch(juce::Graphics &g, bool post)
{
	const juce::Rectangle<float> slot(257.75f, 64.6f, 13.5f, 3.0f); // DIST PRE/POST: the standard switch size, on DIV's line
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, post ? 1 : 0, 2);
	static const char *const kNames[2] = {"PRE", "POST"};
	for (int i = 0; i < 2; ++i) {
		const float cx = slideDetentCentre(slot, i, 2);
		drawLegendPath(g, kNames[i], {cx - 2.2f, slot.getBottom() + 0.75f, 4.4f, 1.5f},
		               legendFont(PFont::HelvMedium, 1.3f), (i == 1) == post ? col(skin::kOrange) : col(skin::kText), false);
	}
	drawLegendPath(g, "DIST", {slot.getX() - 6.2f, slot.getY() + 0.1f, 5.2f, 2.0f},
	               legendFont(PFont::HelvMedium, 1.45f), col(skin::kText), true);
}

int HardwareView::filterModePosition() const
{
	return paramValue("filterhp") > 0.5f ? 3 : std::clamp(juce::roundToInt(paramValue("filtermode") * 2.0f), 0, 2);
}

// ATK DEST: where VCA ATK works - the VCA, the filter's envelope depth, or both. Under LFO2 MODE.
void HardwareView::drawAttackDestSwitch(juce::Graphics &g, int position)
{
	g.saveState();
	const juce::Rectangle<float> slot = rowSlot({265.8f, 34.0f, 13.5f, 3.0f}); // ATK DEST
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 3);
	drawSlideDetents(g, slot, {"VCA", "VCF", "BOTH"}, 1.45f, col(skin::kText));
	drawSlideName(g, slot, "ATK DEST");
	g.restoreState();
}

void HardwareView::drawQualitySwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot = rowSlot({29.2f, 34.0f, 13.5f, 3.0f});
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 4);
	drawSlideDetents(g, slot, {"E", "N", "H", "B"}, 1.45f, col(skin::kText));
	drawSlideName(g, slot, "QUALITY");
}

void HardwareView::drawSubSyncSwitch(juce::Graphics &g, int position)
{
	// OFF / SOFT / HARD
	const juce::Rectangle<float> slot = rowSlot({47.4f, 34.0f, 13.5f, 3.0f});
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, juce::jlimit(0, 2, position), 3);
	drawSlideDetents(g, slot, {"OFF", "SOFT", "HARD"}, 1.35f, col(skin::kText));
	drawSlideName(g, slot, "SUB SYNC");
}


// ====================================================================== plugin bar

juce::Rectangle<float> HardwareView::barRect(BarItem i) const
{
	switch (i) {
	case BarItem::Sync: return m_bar[m_barSync];
	case BarItem::Service: return {};
	case BarItem::Mods: return m_bar[m_barMods];
	case BarItem::Help: return m_bar.help();
	}
	return {};
}

bool HardwareView::offFactory() const
{
	for (int i = 0; i < 6; ++i)
		if (!m_proc.trimAtFactory(i))
			return true;
	const auto *p = m_proc.params().getParameter(pickId(kPart));
	return std::abs(p->getValue() - p->getDefaultValue()) > 1e-4f;
}

void HardwareView::drawBar(juce::Graphics &g)
{
	namespace lp = lemus::panel;
	namespace px = lemus::pixel;
	// The bar in the pixel look (host/PixelUi.h): black, white pixel letters, a dotted rule on top. A
	// lit pill (SYNC on, SERVICE or MODS open, ? showing) is white with black letters.
	g.setColour(px::black);
	g.fillRect(m_bar.area());
	px::drawDots(g, 0, juce::roundToInt(m_bar.area().getY()), kWidth, 2, px::white);
	auto pill = [&](BarItem i, const juce::String &text, bool on, bool hover) {
		const auto r = barRect(i).toNearestInt();
		px::drawBox(g, r, 2, on ? px::white : hover ? px::hover : px::black, px::white);
		px::drawFit(g, text, r.withTrimmedRight(i == BarItem::Service ? 16 : 0), 2, true, on ? px::black : px::white, true);
	};
	pill(BarItem::Sync, paramValue("sync") > 0.5f ? "SYNC: HOST" : "SYNC: OFF", paramValue("sync") > 0.5f, m_hover.kind == HitKind::BarSync);
	pill(BarItem::Mods, "MODS", m_modsOpen, m_hover.kind == HitKind::BarMods);
	if (offFactory()) { // a trimmer or the CUT OFF part is off the factory setting: a dot on MODS
		const auto r = barRect(BarItem::Mods);
		g.setColour(juce::Colour(0xffff8c1a));
		g.fillEllipse(r.getRight() - 9, r.getY() + 4, 6, 6);
	}
	pill(BarItem::Help, "?", m_showHelp, m_hover.kind == HitKind::BarHelp);
	if (!m_service) { // RANDOM PATCH: green ink and outline in the same pill
		const auto r = patchPillRect();
		const juce::Colour green(0xff3ddc6a);
		const bool hov = m_hover.kind == HitKind::BarPatch, down = m_drag.kind == HitKind::BarPatch;
		px::drawBox(g, r, 2, down ? green.brighter(0.15f) : hov ? green : px::black, green);
		px::drawFit(g, "RANDOM PATCH", r, 1, true, down || hov ? px::black : green, true);
		const auto sr = selectPillRect(); // RANDOM SELECT: the same pill in red
		const juce::Colour red(0xffff3b30);
		const bool sh = m_hover.kind == HitKind::BarSelect, sd = m_drag.kind == HitKind::BarSelect;
		px::drawBox(g, sr, 2, sd ? red.brighter(0.15f) : sh ? red : px::black, red);
		px::drawFit(g, "RANDOM SELECT", sr, 1, true, sd || sh ? px::black : red, true);
		const auto mr = midiPillRect(); // REVERB (moved here from the drawer): steps OFF, SPRING, PLATE, HALL, AMBIENT; lit while one is on
		const bool mh = m_hover.kind == HitKind::BarMidi, md = m_drag.kind == HitKind::BarMidi;
		static const char *const kRevName[5] = {"REVERB", "SPRING", "PLATE", "HALL", "AMBIENT"};
		const int rmode = juce::jlimit(0, 4, juce::roundToInt(paramValue("reverb") * 4.0f));
		const juce::Colour rcol = rmode == 0 ? px::white : rmode == 1 ? juce::Colour(0xffffffff) : rmode == 2 ? juce::Colour(0xffff8412) : rmode == 3 ? juce::Colour(0xff2f6bff) : juce::Colour(0xff8b4dff);
		const bool lit = rmode > 0 || md || mh;
		px::drawBox(g, mr, 2, lit ? rcol : px::black, rcol);
		px::drawFit(g, kRevName[rmode], mr, 1, true, lit ? px::black : rcol, true);
		{ // DECLICK: a teal pill, lit while this patch has it on
			const auto dr = declickPillRect();
			const juce::Colour teal(0xff3fd0c8);
			const bool dOn = paramValue("declick") > 0.5f, dh = m_hover.kind == HitKind::BarDeclick;
			px::drawBox(g, dr, 2, dOn || dh ? (dOn && dh ? teal.brighter(0.2f) : teal) : px::black, teal);
			px::drawFit(g, "DECLICK", dr, 1, true, dOn || dh ? px::black : teal, true);
		}
		const auto ur = unisonPillRect(); // UNISON: an orange pill, lit (filled) while the stack is on
		const juce::Colour orange(0xffff8412);
		const bool uOn = paramValue("unisonon") > 0.5f, uh = m_hover.kind == HitKind::BarUnison;
		px::drawBox(g, ur, 2, uOn || uh ? (uOn && uh ? orange.brighter(0.2f) : orange) : px::black, orange);
		px::drawFit(g, "UNISON", ur, 1, true, uOn || uh ? px::black : orange, true);
		const auto smr = smoothPillRect(); // SMOOTH: a blue pill, lit while it is on
		const juce::Colour blue(0xff4aa8ff);
		const bool smOn = paramValue("smooth") > 0.5f, smh = m_hover.kind == HitKind::BarSmooth;
		px::drawBox(g, smr, 2, smOn || smh ? (smOn && smh ? blue.brighter(0.2f) : blue) : px::black, blue);
		px::drawFit(g, "SMOOTH", smr, 1, true, smOn || smh ? px::black : blue, true);
	}

	// Status: clock source, tempo, what the voice is doing.
	juce::String status;
	status << (m_snap.synced ? "HOST " : m_snap.running ? "RUN  " : "STOP ") << juce::String(m_snap.bpm, 1) << " BPM";
	const auto &l = m_snap.lines;
	static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	(void)names;
	(void)l; // the GATE / ACC / SLIDE read-outs are gone: the bar's room goes to the buttons
	if (!m_proc.romLoaded())
		status = "NO ROM: MIDI"; // short, so it stays clear of the UNISON pill
	// Keys held down by a right-click: easy to forget, and the firmware won't leave pitch mode while TAP
	// is down, so they take over the status until let go.
	static const char *keyNames[] = {"C",    "C#",   "D",      "D#",    "E",             "F",        "F#",         "G",
	                                 "G#",   "A",    "A#",     "B",     "C'",            "DOWN",     "UP",         "ACCENT",
	                                 "SLIDE", "PATTERN CLEAR", "FUNCTION", "PITCH MODE", "TIME MODE", "BACK", "TAP"};
	const auto held = m_held.latchedNames([this](int i) { return juce::String(keyNames[m_keys[size_t(i)].key]); });
	if (!held.isEmpty() && !m_service)
		status = lp::heldStatus(held);
	if (m_service)
		status = m_trim == kPart ? juce::String::fromUTF8("PANEL OFF  VR3 CUT OFF: \xe2\x86\x90\xe2\x86\x92 turn, double-click: 2.30 kHz, a typical unit's \xc2\xb7 \xe2\x86\x91\xe2\x86\x93 pick \xc2\xb7 the keys play")
		                         : juce::String::fromUTF8("PANEL OFF  pick a trimmer or part on the right \xc2\xb7 \xe2\x86\x91\xe2\x86\x93 pick, \xe2\x86\x90\xe2\x86\x92 turn \xc2\xb7 the keys play");
	// The pixel letters are wider than the old font, so the padding that kept the columns in place is
	// squeezed to two spaces; what still doesn't fit is drawn a size smaller.
	if (int(juce::Time::getMillisecondCounter() - m_randomUntil) < 0)
		status = m_randomMsg;
	while (status.contains("   "))
		status = status.replace("   ", "  ");
	const bool plainStatus = held.isEmpty() && !m_service && m_proc.romLoaded() && int(juce::Time::getMillisecondCounter() - m_randomUntil) >= 0;
	if (plainStatus) {
		// "STOP 120.0 BPM", then the scope, then GATE / ACC / SLIDE when they are lit.
		const auto st = m_bar.status().toNearestInt();
		const juce::String tempo = juce::String(m_snap.synced ? "HOST " : m_snap.running ? "RUN  " : "STOP ") + juce::String(m_snap.bpm, 1) + " BPM";
		const int tw = px::textWidth(tempo, 2, false);
		const int scopeX = scopeBarX(), roomEnd = (m_service ? scopeX : unisonPillRect().getX() - 128) - 12; // 84 px for the two SPREAD knobs
		(void)tw; // fitted into the room before the buttons, so it can never run into them
		const int tx = m_service ? st.getX() : smoothPillRect().getRight() + 10; // the status text starts after the SMOOTH pill
		if (m_service) // (the bar no longer shows the tempo and status line: its room goes to the knobs)
			px::drawFit(g, tempo, {tx, st.getY(), juce::jmax(0, roomEnd - tx), st.getHeight()}, 2, false, px::white, !m_service);
		drawBarScope(g, scopeX);
		return;
	}
	{ // any other message gets the bar up to the scope, which stays put at the right
		auto area = m_bar.status().toNearestInt();
		if (!m_service)
			area.setLeft(smoothPillRect().getRight() + 10);
		const int scopeX = scopeBarX();
		area.setWidth(juce::jmax(0, (m_service ? scopeX : unisonPillRect().getX() - 128) - 12 - area.getX()));
		if (m_service)
			px::drawFit(g, status, area, 2, false, held.isEmpty() || m_service ? px::white : lp::col::accent, !m_service);
		drawBarScope(g, scopeX);
	}
}

// The green RANDOM PATCH pill: same box as the other pills, just left of the scope.
juce::Rectangle<int> HardwareView::patchPillRect() const
{
	namespace px = lemus::pixel;
	const auto help = m_bar.help().toNearestInt();
	const int w = juce::roundToInt(0.6f * float(px::textWidth("RANDOM PATCH", 2, true) + 16)); // 40% smaller than the other pills
	return {scopeBarX() - 12 - w, help.getY(), w, help.getHeight()}; // as tall as SYNC and MODS
}

// The red RANDOM SELECT pill, just left of RANDOM PATCH.
juce::Rectangle<int> HardwareView::selectPillRect() const
{
	namespace px = lemus::pixel;
	const auto patch = patchPillRect();
	const int w = juce::roundToInt(0.6f * float(px::textWidth("RANDOM SELECT", 2, true) + 16));
	return {patch.getX() - 8 - w, patch.getY(), w, patch.getHeight()};
}

juce::Rectangle<int> HardwareView::smoothPillRect() const
{
	const auto midi = midiPillRect();
	const auto st = m_bar.status().toNearestInt();
	return {st.getX(), midi.getY(), midi.getWidth(), midi.getHeight()};
}

juce::Rectangle<int> HardwareView::unisonPillRect() const
{
	namespace px = lemus::pixel;
	const auto midi = midiPillRect();
	const int w = midi.getWidth(); // the same length as EXPORT MIDI
	return {midi.getX() - 8 - w, midi.getY(), w, midi.getHeight()};
}

// UNISON, REVERB and DECLICK: three pills of one size, left of RANDOM SELECT
static int smallPillWidth() { namespace px = lemus::pixel; return juce::roundToInt(0.42f * float(px::textWidth("EXPORT MIDI", 2, true) + 16)); }

juce::Rectangle<int> HardwareView::declickPillRect() const
{
	const auto select = selectPillRect();
	const int w = smallPillWidth();
	return {select.getX() - 8 - w, select.getY(), w, select.getHeight()};
}

juce::Rectangle<int> HardwareView::midiPillRect() const
{
	const auto d = declickPillRect();
	const int w = smallPillWidth();
	return {d.getX() - 8 - w, d.getY(), w, d.getHeight()};
}

// Saves the selected pattern as a .mid file the user picks the place for (not on the audio thread).
void HardwareView::exportMidi()
{
	const auto start = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("DNA-303 pattern.mid");
	m_midiChooser = std::make_unique<juce::FileChooser>("Save the pattern as a MIDI file", start, "*.mid");
	m_midiChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
	                           [safe = juce::Component::SafePointer<HardwareView>(this)](const juce::FileChooser &fc) {
		                           auto file = fc.getResult();
		                           if (safe == nullptr || file == juce::File())
			                           return;
		                           if (!file.hasFileExtension("mid"))
			                           file = file.withFileExtension("mid");
		                           juce::String info;
		                           const auto err = safe->m_proc.exportPatternMidi(file, info);
		                           safe->m_randomMsg = err.isNotEmpty() ? err : "SAVED " + file.getFileName().toUpperCase() + "  " + info;
		                           safe->m_randomUntil = juce::Time::getMillisecondCounter() + 5000;
		                           safe->repaint();
	                           });
}

// The scope's left edge: against the "?" at the bar's right-hand corner.
int HardwareView::scopeBarX() const
{
	return juce::roundToInt(m_bar.help().getX()) - 14 - kScopeW;
}

// A tiny tracker-style scope on the bar, after the tempo: what the plugin is playing, a thin white trace in a
// black box with the same white outline as the pills, as the channel meters of a module player draw theirs.
void HardwareView::drawBarScope(juce::Graphics &g, int x)
{
	namespace px = lemus::pixel;
	const int y = juce::roundToInt(m_bar.area().getY() + (m_bar.area().getHeight() - float(kScopeH)) * 0.5f);
	const juce::Rectangle<int> box(x, y, kScopeW, kScopeH);
	px::drawBox(g, box, 2, px::black, px::white);
	const auto in = box.reduced(3);
	const int cy = in.getCentreY();
	float s[512];
	const int n = m_proc.scopeSnapshot(s, 512);
	double mean = 0;
	for (int i = 0; i < n; ++i)
		mean += s[i];
	mean /= juce::jmax(1, n);
	float peak = 0.0f;
	for (int i = 0; i < n; ++i)
		peak = juce::jmax(peak, std::abs(s[i] - float(mean)));
	if (peak < 1.0e-4f) { // silent: a dim centre line
		g.setColour(juce::Colour(0xff6a6a6a));
		g.fillRect(in.getX(), cy, in.getWidth(), 1);
		return;
	}
	int i0 = 0; // start at a rising crossing so a steady note holds still
	for (int i = 1; i < n / 2; ++i)
		if (s[i - 1] < mean && s[i] >= mean) {
			i0 = i;
			break;
		}
	const float gain = (float(in.getHeight()) * 0.5f - 1.0f) / juce::jmax(peak, 0.05f);
	g.setColour(juce::Colours::white);
	int prev = cy;
	for (int k = 0; k < in.getWidth(); ++k) {
		const int idx = juce::jmin(n - 1, i0 + k * 2);
		const int yy = juce::jlimit(in.getY(), in.getBottom() - 1, cy - juce::roundToInt((s[idx] - float(mean)) * gain));
		const int top = k == 0 ? yy : juce::jmin(prev, yy), len = k == 0 ? 1 : std::abs(yy - prev) + 1;
		g.fillRect(in.getX() + k, top, 1, len);
		prev = yy;
	}
}

// The little animal for this skin, hiding by the window's resize handle in the bottom-right corner.
void HardwareView::drawCritter(juce::Graphics &g)
{
	const auto bar = m_bar.area();
	critter::draw(g, lemus::pixel::skinIndex() == 10 ? 0 : lemus::pixel::skinIndex(), float(kWidth) - 34.0f, bar.getBottom() - 4.0f, 2.3f);
}

void HardwareView::drawHelp(juce::Graphics &g)
{
	// The help page in the plugin's own pixel style: panel colour, ink-coloured pixel text, inverted
	// section tabs and dotted rules (host/PixelUi.h).
	namespace px = lemus::pixel;
	const juce::Rectangle<int> over(0, 0, kWidth, kPanelHeight);
	g.setColour(px::black);
	g.fillRect(over);
	px::drawBox(g, over.reduced(8), 2, px::black, px::white);

	px::drawText(g, "DNA-303 HELP", 36, 28, 3, true, px::white);
	px::drawText(g, "BETA", 36 + px::textWidth("DNA-303 HELP", 3, true) + 18, 35, 2, true, px::warn);
	px::drawDots(g, 36, 64, kWidth - 72, 2, px::grey);

	struct Row { const char *key; const char *text; };
	auto section = [&](int x, int &y, const char *title) {
		const int w = px::textWidth(title, 2, true) + 16;
		g.setColour(px::white);
		g.fillRect(x, y, w, 20);
		px::drawText(g, title, x + 8, y + 3, 2, true, px::black);
		y += 30;
	};
	auto rows = [&](int x, int &y, int keyChars, std::initializer_list<Row> list) {
		for (const auto &r : list) {
			px::drawText(g, r.key, x, y, 2, false, px::white);
			px::drawText(g, r.text, x + keyChars * 12, y, 2, false, px::grey);
			y += 20;
		}
		y += 10;
	};

	int y = 80;
	const int left = 36, right = 624;
	if (m_helpPage == 1) {
		px::drawText(g, "WHAT'S NEW", 36 + px::textWidth("DNA-303 HELP", 3, true) + 18 + px::textWidth("BETA", 2, true) + 18, 35, 2, true, px::white);
		section(left, y, "DISTORTION");
		rows(left, y, 12, {
			{"DIST KNOB", "PAST 6 IT BREAKS UP"},
			{"PRE / POST", "SWITCH UNDER VOLUME:"},
			{"", "PRE = BEFORE THE FILTER, FAT"},
			{"", "POST = AFTER IT, RESO BITES"},
			{"CURVE", "TUBE, TRANSISTOR, ASYM, FOLD"},
			{"", "OD, FUZZ, AMP (NEW)"},
			{"", "PICK IT IN MODS > SOUND"},
			{"TIGHT", "KEEPS THE BASS CLEAN BEFORE"},
			{"", "THE DISTORTION (MODS > SOUND)"},
		});
		section(left, y, "HIGH-PASS FILTER");
		rows(left, y, 12, {
			{"HP", "4TH FILTER MODE, LIKE A JUNO"},
			{"", "12 DB/OCT, CUTOFF 20 HZ-3 KHZ"},
			{"RESONANCE", "PEAKS IT, UP TO SINGING"},
			{"FILTER ENV", "MODS > SOUND: INVERTED"},
			{"", "PULLS THE CUTOFF DOWN"},
		});
		section(left, y, "DELAY");
		rows(left, y, 12, {
			{"KNOBS", "TIME, FDBK, MIX (ZERO = OFF)"},
			{"", "PING-PONG, DARKER EACH REPEAT"},
			{"SYNC", "SHIFT-CLICK DLY TIME: 1/16 - 1/2"},
			{"LFO SYNC", "SHIFT-CLICK AN LFO RATE KNOB"},
		});
		y = 80;
		section(right, y, "UNISON AND SPREAD");
		rows(right, y, 15, {
			{"UNISON", "ORANGE BAR BUTTON, ON / OFF"},
			{"", "STACKS 2 TO 7 DETUNED COPIES"},
			{"", "ON ANY WAVEFORM"},
			{"VOICES", "MODS > MODULATION, 2 TO 7"},
			{"U. SPREAD", "KNOB BESIDE THE UNISON BUTTON"},
			{"", "HOW FAR THE COPIES DETUNE"},
			{"S. SPREAD", "STEREO WIDTH, MONO-SAFE"},
			{"", "(BOTH IN THE BAR NOW)"},
		});
		section(right, y, "ALSO");
		rows(right, y, 15, {
			{"USER WAVE", "12 BUILT-IN WAVES, < > IN MODS"},
			{"", "OR DROP A .WAV (SERUM OK)"},
			{"USER LVL", "MIXES IT WITH SAW, SUB, SQR"},
			{"SMOOTH", "MODS HEADER: LESS ALIASING"},
			{"LIMITER", "SOFT CLIP ABOVE -1 DB"},
			{"RANDOM", "SAFE, REGULAR, WILD: MODS"},
			{"SKINS", "MENU > INVERT ALL SKINS"},
			{"OLD PRESETS", "NEW DIST STAGE, SOUND DIFFERS"},
			{"MIDI ROOT", "HOLD A KEY: MIDDLE C = AS IS"},
			{"", "IT PLAYS FROM THAT NOTE"},
			{"DAW KEYS", "COMPUTER KEYS STAY WITH DAW"},
		});
		px::drawDots(g, 36, kPanelHeight - 36, kWidth - 72, 2, px::grey);
		px::drawText(g, "CLICK FOR SYNTH TIPS", 36, kPanelHeight - 28, 2, false, px::grey);
		return;
	}
	if (m_helpPage == 2) {
		px::drawText(g, "SYNTH TIPS", 36 + px::textWidth("DNA-303 HELP", 3, true) + 18 + px::textWidth("BETA", 2, true) + 18, 35, 2, true, px::white);
		section(left, y, "BASS AND ACID");
		rows(left, y, 12, {
			{"ACID", "SAW, CUTOFF LOW, RESONANCE UP,"},
			{"", "ENV MOD UP, DECAY SHORT"},
			{"SQUELCH", "ACCENT AND SLIDE ON A FEW STEPS,"},
			{"", "RESONANCE AND ENV MOD HIGH"},
			{"FAT LOW END", "SUB LEVEL UP, SUB OCTAVE -1,"},
			{"", "OR UNISON 3 WITH LOW SPREAD"},
			{"PLUCK", "SHORT DECAY, ENV MOD UP"},
			{"ZAP / KICK", "MAIN PITCH UP, SHORT DECAY"},
		});
		section(left, y, "GRIT");
		rows(left, y, 12, {
			{"DIST", "PRE = FAT, POST = BITES"},
			{"FOLD", "METALLIC: TURN DIST DOWN FIRST"},
			{"TIGHT", "UP WHEN THE LOWS GO MUDDY"},
		});
		section(left, y, "PATTERNS");
		rows(left, y, 12, {
			{"INTERNAL", "SOME PATTERNS RUN ON THE"},
			{"", "BUILT-IN SEQUENCER (CPU ROM)"},
			{"EXTERNAL", "SOME ARE MADE FOR EXTERNAL"},
			{"", "MIDI CONTROL FROM YOUR DAW"},
		});
		y = 80;
		section(right, y, "LEADS, PADS AND MOTION");
		rows(right, y, 15, {
			{"SUPERSAW", "UNISON 7, SPREAD UP, CUTOFF UP"},
			{"PAD", "VCA + VCF ATTACK UP, ATK DEST"},
			{"", "BOTH, DRONE ON, UNISON 4"},
			{"TEARING LEAD", "SUB SYNC HARD, SWEEP SUB FINE"},
			{"WOBBLE", "LFO TO VCF, SYNC MODE, SLOW"},
			{"RISER", "HP MODE, RESONANCE UP, AUTOMATE"},
			{"", "THE CUTOFF IN YOUR DAW"},
			{"THIN OUT", "HP AT A LOW CUTOFF CLEARS MUD"},
			{"WAVETABLE", "AUTOMATE TABLE POS IN YOUR DAW"},
			{"ALIVE", "LFO 2 SLOW ON THE VCF: SLOW DRIFT"},
			{"IDEAS", "RANDOM PATCH: KEEP WHAT WORKS"},
		});
		px::drawDots(g, 36, kPanelHeight - 36, kWidth - 72, 2, px::grey);
		px::drawText(g, "CLICK FOR MORE TIPS", 36, kPanelHeight - 28, 2, false, px::grey);
		return;
	}
	if (m_helpPage == 3) {
		px::drawText(g, "MORE TIPS", 36 + px::textWidth("DNA-303 HELP", 3, true) + 18 + px::textWidth("BETA", 2, true) + 18, 35, 2, true, px::white);
		section(left, y, "START RIGHT AWAY");
		rows(left, y, 11, {
			{"ROM IN?", "TURN SYNC ON: IT FOLLOWS YOUR DAW"},
			{"PATTERNS", "THE SMALL RED AND YELLOW ROUND"},
			{"", "BUTTONS MAKE RANDOM PATTERNS"},
			{"SOUNDS", "THE GREEN RANDOM PATCH BUTTON"},
			{"", "SHOWS WHAT THE DNA-303 CAN DO;"},
			{"", "THEN SCULPT IT WITH THE KNOBS"},
		});
		section(left, y, "FATTER AND WIDER");
		rows(left, y, 11, {
			{"DETUNE", "SUB FINE A FEW CENTS OFF: THE TWO"},
			{"", "OSCILLATORS BEAT, RICH AND MOVING"},
			{"UNISON", "ON, U.SPR A LITTLE: A THICK STACK"},
			{"STEREO", "S.SPR SPREADS IT LEFT AND RIGHT"},
			{"", "KEEP BOTH LOW ON BASS LINES"},
		});
		section(left, y, "FM AND THE USER WAVE");
		rows(left, y, 11, {
			{"FM", "ADDS GRIT AND A METALLIC EDGE"},
			{"ALIEN", "MIX IN THE USER WAVE WITH FM UP:"},
			{"", "STRANGE, OTHER-WORLDLY TONES"},
		});
		y = 80;
		section(right, y, "MOVEMENT");
		rows(right, y, 11, {
			{"DELAY MOD", "MODS: DELAY LFO TO LFO 1 OR 2."},
			{"", "SLOW RATE: THE ECHOES BEND AND"},
			{"", "FLOAT, LIKE OLD TAPE"},
			{"ENV LOOP", "MODS: ENVELOPE LOOP RETRIGGERS"},
			{"", "THE ENVELOPE IN TIME: RHYTHMS"},
			{"", "FROM ONE HELD NOTE, LIKE A SEQ"},
			{"ARPEGGIO", "LFO 1 AND 2 ON VCO, SQUARE WAVE,"},
			{"", "SYNC MODE: THE PITCH STEPS IN"},
			{"", "TIME, AN ARP FROM A SINGLE KEY"},
		});
		section(right, y, "WHY AM I HEARING NOISE?");
		rows(right, y, 11, {
			{"LFO WAVE", "ONE SET TO NOISE ADDS HISS"},
			{"LFO RATE", "A VERY HIGH RATE BUZZES AND"},
			{"", "FIZZES: CHECK BOTH LFOS' WAVE"},
			{"", "SWITCHES AND RATE KNOBS"},
		});
		px::drawDots(g, 36, kPanelHeight - 36, kWidth - 72, 2, px::grey);
		px::drawText(g, "CLICK FOR A LITTLE HISTORY", 36, kPanelHeight - 28, 2, false, px::grey);
		return;
	}
	if (m_helpPage == 4) {
		px::drawText(g, "HISTORY", 36 + px::textWidth("DNA-303 HELP", 3, true) + 18 + px::textWidth("BETA", 2, true) + 18, 35, 2, true, px::white);
		section(left, y, "ACID HOUSE AND DETROIT");
		rows(left, y, 9, {
			{"1981", "ROLAND'S TB-303 BASS LINE: MEANT"},
			{"", "TO BACK GUITARISTS. IT FLOPPED;"},
			{"", "MADE ONLY UNTIL 1984, THEN SOLD"},
			{"", "CHEAP SECOND HAND"},
			{"CHICAGO", "PHUTURE'S ACID TRACKS (1987):"},
			{"", "RESONANCE AND ENV MOD TWISTED"},
			{"", "LIVE. THE SQUELCH BECAME ACID"},
			{"", "HOUSE"},
			{"DETROIT", "ATKINS, MAY AND SAUNDERS SHAPE"},
			{"", "TECHNO: MACHINES, FUTURE, SOUL"},
			{"UK 1988", "THE SECOND SUMMER OF LOVE:"},
			{"", "RAVES, SMILEYS, ACID EVERYWHERE"},
		});
		y = 80;
		section(right, y, "AFX AND ANALORD");
		rows(right, y, 10, {
			{"2005", "RICHARD D. JAMES (APHEX TWIN),"},
			{"", "AS AFX: ANALORD, A LONG SERIES"},
			{"", "OF VINYL EPS"},
			{"THE KIT", "MADE ON HARDWARE: ROLAND'S X0X"},
			{"", "BOXES (303, 808, 909) WITH OTHER"},
			{"", "VINTAGE ANALOG SYNTHS"},
			{"THE MYTH", "HE IS SAID TO HAVE BOUGHT MUCH"},
			{"", "OF THAT GEAR ON EBAY; THE STORY"},
			{"", "IS LORE MORE THAN RECORD"},
		});
		px::drawDots(g, 36, kPanelHeight - 36, kWidth - 72, 2, px::grey);
		px::drawText(g, "CLICK TO CLOSE", 36, kPanelHeight - 28, 2, false, px::grey);
		return;
	}
	section(left, y, juce::JUCEApplicationBase::isStandaloneApp() ? "KEYS" : "KEYS (STANDALONE APP ONLY)");
	rows(left, y, 12, {
		{"A TO K", "NOTES: A W S E D F T G Y H U J K"},
		{"Z X C V", "DOWN UP ACCENT SLIDE"},
		{"Q", "PITCH MODE"},
		{"R", "TIME MODE (NOTE, TIE, REST)"},
		{"I", "FUNCTION (BAR)"},
		{"BKSP, DEL", "PATTERN CLEAR"},
		{",", "BACK"},
		{"RETURN", "WRITE/NEXT (TAP)"},
		{"SPACE", "RUN/STOP (STANDALONE ONLY)"},
		{"1 TO 7", "TRACK / PATTERN GROUP"},
		{"F1 TO F4", "MODE: TRACK AND PATTERN"},
	});
	section(left, y, "MOUSE AND MIDI");
	rows(left, y, 12, {
		{"DRAG", "TURNS A KNOB, SHIFT = FINE"},
		{"DBL-CLICK", "BACK TO THE DEFAULT"},
		{"WHEEL", "ALSO TURNS KNOBS"},
		{"RIGHT-CLICK", "HOLDS A KEY, ESC LETS GO"},
		{"MIDI IN", "VELOCITY 100+ = ACCENT"},
		{"", "OVERLAPPING NOTES SLIDE"},
		{"", "SUSTAIN PEDAL: ALL NOTES SLIDE"},
		{"SYNC", "INTERNAL OR HOST TRANSPORT"},
	});

	y = 80;
	section(right, y, "SOUND");
	rows(right, y, 15, {
		{"USER WAVE", "PLAYS YOUR OWN WAVETABLE"},
		{"", "DROP A .WAV IN MODS > SOUND"},
		{"", "TABLE POS SCROLLS THE FRAMES"},
		{"SUB SYNC", "OFF, SOFT OR HARD"},
		{"PITCH ENVS", "MAIN + SUB: MODS > MODULATION"},
		{"SID", "C64 PULSE, WIDTH = SID PULSE"},
		{"POLY", "2 TO 4 VOICES, DRONE HOLDS"},
		{"QUALITY", "ECO, NORMAL, HIGH, BOUNCE"},
		{"FILTER", "303, OTA, MOG; LP BP SEM HP12"},
		{"DIST", "DRIVE KNOB; PRE OR POST FILTER"},
		{"", "CURVE + TIGHT: MODS > SOUND"},
		{"UNISON", "BAR BUTTON, 2-7 COPIES, SPREAD"},
	});
	section(right, y, "RANDOM AND PRESETS");
	rows(right, y, 15, {
		{"RANDOM PATCH", "A NEW SOUND, KEEPS VOLUME"},
		{"", "AND TEMPO. MAP IT IN YOUR DAW"},
		{"RANDOM SELECT", "A PRESET FROM THE LOADED"},
		{"", "PRESET'S OWN FOLDER, MAPPABLE"},
		{"RAND WILD SAFE", "NEW PATTERNS"},
		{"EXPORT MIDI", "PATTERN TO A .MID FILE"},
		{"PRESETS", "CLICK THE NAME IN THE BAR"},
	});

	px::drawDots(g, 36, kPanelHeight - 36, kWidth - 72, 2, px::grey);
	px::drawText(g, juce::JUCEApplicationBase::isStandaloneApp() ? "HOVER ANY CONTROL FOR A TIP. CLICK FOR WHAT'S NEW. ? OR ESC CLOSES" : "HOVER ANY CONTROL FOR A TIP. COMPUTER KEYS GO TO YOUR DAW. CLICK FOR WHAT'S NEW", 36, kPanelHeight - 28, 2, false, px::grey);
}

// The QUALITY switch's hover text: what each setting does, the current one marked.
void HardwareView::drawQualityTip(juce::Graphics &g)
{
	static const char *const lines[4] = {
		"ECO     Light on CPU: about half of NORMAL, a third less in POLY.",
		"NORMAL  The reference sound. Balanced CPU use for everyday playing.",
		"HIGH    Cleanest sync, FM and bright filters. About 60% more CPU.",
		"BOUNCE  Plays like NORMAL, switches to HIGH while your DAW bounces or exports.",
	};
	const int cur = TB303Processor::quality();
	const auto font = kMono(12.0f * kTipScale, 1);
	g.setFont(font);
	float w = 0;
	for (const char *l : lines) {
		juce::GlyphArrangement ga;
		ga.addLineOfText(font, juce::String("> ") + l, 0, 0);
		w = std::max(w, ga.getBoundingBox(0, -1, true).getWidth());
	}
	w += 20 * kTipScale;
	const float lineH = 18.0f * kTipScale, h = lineH * 5 + 14;
	const float cx = 24.0f * kPxPerMm, top = 39.5f * kPxPerMm;
	auto box = juce::Rectangle<float>(cx - 20, top, w, h).constrainedWithin(getLocalBounds().toFloat().reduced(4));
	g.setColour(lemus::panel::col::tip);
	g.fillRoundedRectangle(box, 5);
	g.setColour(lemus::panel::col::inkOn);
	g.drawText("QUALITY: how much CPU the sound engine uses (all plugin windows)", box.withHeight(lineH + 10).withTrimmedLeft(10), juce::Justification::centredLeft);
	for (int i = 0; i < 4; ++i) {
		auto row = juce::Rectangle<float>(box.getX() + 10, box.getY() + 10 + lineH * (i + 1), box.getWidth() - 20, lineH);
		g.setColour(lemus::panel::col::inkOn.withAlpha(i == cur ? 1.0f : 0.6f));
		g.drawText(juce::String(i == cur ? "> " : "  ") + lines[i], row, juce::Justification::centredLeft);
	}
}

void HardwareView::drawTooltip(juce::Graphics &g)
{
	juce::String text;
	juce::Point<float> at;
	const Hit &h = m_drag.kind != HitKind::None ? m_drag : m_hover;
	if (h.kind == HitKind::Knob) {
		const auto &k = m_knobs[size_t(h.index)];
		text = paramText(k.param);
		const Element &e = el(k.element);
		at = {centreOf(e).x * kPxPerMm, e.y1 * kPxPerMm + 6};
	} else if (h.kind == HitKind::Switch) {
		const auto &s = m_switches[size_t(h.index)];
		text = paramText(s.param);
		const Element &e = el(s.element);
		at = {centreOf(e).x * kPxPerMm, e.y1 * kPxPerMm + 6};
	} else if (h.kind == HitKind::AttackDest) {
		text = "ATK DEST: where VCA ATK works. VCA = the amplifier. VCF = the filter envelope's depth swells in. BOTH = a full pad swell";
		at = {250.0f * kPxPerMm, 40.0f * kPxPerMm};
	} else if (h.kind == HitKind::VoiceCount) {
		text = "COUNT: how many voices POLY uses, 2, 3 or 4. Fewer voices use less CPU (a new note takes over the oldest one)";
		at = {60.0f * kPxPerMm, 9.0f * kPxPerMm};
	} else if (h.kind == HitKind::TimeDiv) {
		static const char *const kDivNow[6] = {"1/4 (QUARTER SPEED)", "1/2 (HALF TIME)", "2/3 (TRIPLET FEEL)", "1 (NORMAL SPEED)", "3/2 (DOTTED FEEL)", "2 (DOUBLE TIME)"};
		const int di = std::clamp(juce::roundToInt(paramValue("timediv") * 5.0f), 0, 5);
		text = juce::String("DIV NOW: ") + kDivNow[di == 5 ? 0 : di + 1]
		       + ". This switch above PITCH MODE sets the rate division: the pattern, the ARP and the ENV LOOP all run at this multiple of the tempo (knob or host). Click to step up, shift-click to step down";
		at = {30.0f * kPxPerMm, 60.0f * kPxPerMm};
	} else if (h.kind == HitKind::BarHelp) {
		text = "HELP: the computer keys, what the mouse does, and a second page with what is new in this build (click once more)";
		at = {float(kWidth) - 420.0f, 500.0f};
	} else if (h.kind == HitKind::BarPatch) {
		text = "RANDOM PATCH: a brand new sound from scratch, never silence. Volume, tuning, tempo and your patterns stay. Use it with DRONE to audition sounds while a note plays. The SAFE / REGULAR / WILD versions are in the MODS drawer";
		at = {float(patchPillRect().getX()), 500.0f};
	} else if (h.kind == HitKind::BarSelect) {
		text = "RANDOM SELECT: loads a random preset from the folder you are in. Your DAW can trigger it too (the Random Select parameter)";
		at = {float(selectPillRect().getX()), 500.0f};
	} else if (h.kind == HitKind::BarDeclick) {
		text = "DECLICK: part of this patch (saved with it). Softens the 303 VCA's built-in click: the amp opens over 0.7 ms instead of at once, so notes no longer start with a tick (a touch less snap on the attack). Also rounds the hard corners of the LFOs (square, sample & hold, random) so they stop clicking the filter, pitch and volume, and smooths any sudden step in the synth's sound. Steady tones are untouched";
		at = {float(declickPillRect().getX()), 500.0f};
	} else if (h.kind == HitKind::BarMidi) {
		text = "REVERB: click to step OFF, SPRING, PLATE, HALL, AMBIENT. SPRING: a Moog Grandmother's two-spring tank driven hot as King Tubby drove his Fisher valve unit, pingy, crashes when hit. PLATE: after the Quadraverb's Holmes Plate, 45 ms late, splashy, tight bass. HALL: after the Lexicon 224 concert halls, wandering and slow to build. AMBIENT: after the Quadraverb's TAJ MAHAL, chorus into a six-second wash. Right-click or shift-click goes back. OFF uses no CPU and leaves the sound untouched";
		at = {float(midiPillRect().getX()), 500.0f};
	} else if (h.kind == HitKind::BarSmooth) {
		text = "SMOOTH: less aliasing (digital fizz) on the harsh sources: SID, hard sync, FOLD distortion and a user wave. Slightly increases CPU while one of them is in use";
		at = {float(smoothPillRect().getX()), 500.0f};
	} else if (h.kind == HitKind::BarUnison) {
		text = "UNISON: stacks 2 to 7 detuned copies of the oscillator, whatever the waveform (SAW, SUB, SQR, SID or your wavetable). The SPREAD knob sets the detune; the voice count is in the MODS drawer, MODULATION tab";
		at = {float(unisonPillRect().getX()), 500.0f};
	} else if (h.kind == HitKind::DriveSwitch) {
		text = "DIST: PRE = the distortion drives the filter (fat, the resonance stays clean). POST = it squashes the filter's output (the resonance bites). Curve and TIGHT are in the MODS drawer, SOUND tab";
		at = {222.0f * kPxPerMm, 60.0f * kPxPerMm};
	} else if (h.kind == HitKind::FilterMode) {
		text = "FILTER MODE: LP = low-pass, BP = band-pass, SEM = SEM style band-pass, HP = 12 dB per octave high-pass";
		at = {70.0f * kPxPerMm, 30.0f * kPxPerMm};
	} else if (h.kind == HitKind::Voices) {
		text = "VOICES: MONO = one 303 voice. POLY = four voices from MIDI (the sequencer still plays the first voice)";
		at = {60.0f * kPxPerMm, 16.0f * kPxPerMm};
	} else if (h.kind == HitKind::FilterType) {
		text = "FILTER: 303 = the original diode ladder. OTA = four-pole OTA ladder. MOG = Moog transistor ladder. Low-pass only; BP and SEM stay as they are";
		at = {60.0f * kPxPerMm, 26.5f * kPxPerMm};
	} else if (h.kind == HitKind::Sid) {
		text = "SID: the main oscillator becomes a C64 SID chip style one (saw or pulse). The SUB stays analog, so it layers under it. Pulse width is in the MODS drawer";
		at = {45.0f * kPxPerMm, 9.0f * kPxPerMm};
	} else if (h.kind == HitKind::UserWave) {
		text = m_proc.wavetable() == nullptr
		           ? "USER WAVE: mixes your own wavetable in with the SAW, SUB or SQR (the USER LEVEL knob sets how much). No wave is loaded yet: open the MODS drawer and drop a .wav file into the USER WAVETABLE box"
		           : "USER WAVE: mixes your own wavetable in with the SAW, SUB or SQR (the USER LEVEL knob sets how much). Change the wave in the MODS drawer (SOUND tab, USER WAVETABLE box); TABLE POS picks the frame";
		at = {12.0f * kPxPerMm, 42.0f * kPxPerMm};
	} else if (h.kind == HitKind::Drone) {
		text = "DRONE: holds the last note you played (C2 at first) sounding until you switch it off";
		at = {270.0f * kPxPerMm, 39.5f * kPxPerMm};
	} else if (h.kind == HitKind::PatchRandom) {
		text = "PATCH: a completely new random sound - knobs and switches all change (not volume, tuning, tempo or the pattern). Press again for another";
		at = {(kPatchX + 6.0f) * kPxPerMm, (kPatchY + 4.0f) * kPxPerMm};
	} else if (h.kind == HitKind::Random) {
		text = "RANDOM: a new random pattern in the selected pattern. Shift-click to undo";
		at = {kRandomX * kPxPerMm, (kRandomY + 5.0f) * kPxPerMm};
	} else if (h.kind == HitKind::ControlText) {
		text = "WHO'S CONTROLLING THIS? Click, type a name, press Enter. Leave it empty to start over";
		at = {kCtlX0 * kPxPerMm, (kCtlY1 + 1.0f) * kPxPerMm};
	} else if (h.kind == HitKind::RandomWild) {
		text = "WILD: a random pattern with wild pitch. Notes leap between the low octave and the high one. Shift-click to undo";
		at = {kWildX * kPxPerMm, (kRandomY + 5.0f) * kPxPerMm};
	} else if (h.kind == HitKind::RandomSafe) {
		text = "SAFE: a super-conservative pattern. Stays near one root with small steps, few accents. Root is not always C. Shift-click to undo";
		at = {kSafeX * kPxPerMm, (kRandomY + 5.0f) * kPxPerMm};
	} else if (h.kind == HitKind::Waveform) {
		text = paramText("waveform");
		at = {36.0f * kPxPerMm, 10 * kPxPerMm};
	} else if (h.kind == HitKind::BarSync || h.kind == HitKind::BarService || h.kind == HitKind::BarMods) {
		if (!m_showHelp)
			lemus::panel::drawBarTip(g, m_bar,
			                         h.kind == HitKind::BarSync      ? m_barSync
			                         : h.kind == HitKind::BarMods ? m_barMods
			                                                         : lemus::panel::Bar::kHelp,
			                         getLocalBounds().toFloat(), kMono, kTipScale);
		return;
	} else if (h.kind == HitKind::Trimmer) {
		text = trimmerText(h.index);
		const auto c = trimmerPos(h.index);
		at = {c.x, c.y + 26};
	}
	if (h.kind == HitKind::Quality) {
		drawQualityTip(g);
		return;
	}
	if (m_service && (h.kind == HitKind::Knob || h.kind == HitKind::Switch || h.kind == HitKind::Waveform || h.kind == HitKind::SubOctave)) {
		const auto c = h.kind == HitKind::Knob     ? servicePos(m_knobs[size_t(h.index)].element)
		               : h.kind == HitKind::Switch ? servicePos(m_switches[size_t(h.index)].element)
		                                           : h.kind == HitKind::SubOctave ? juce::Point<float>(169.5f * kPxPerMm, 35.5f * kPxPerMm) : waveformPos();
		at = {c.x, c.y + 32};
	}
	lemus::panel::drawTooltip(g, text, at, getLocalBounds().toFloat(), kMono, kTipScale);
}

// ====================================================================== paint

bool HardwareView::redrawCache(const juce::Image &image, float drawnAt, float phys) const
{
	if (!image.isValid())
		return true;
	if (std::abs(phys - drawnAt) <= 0.01f)
		return false;
	// The timer's next repaint after the resizing stops does it.
	return juce::Time::getMillisecondCounter() - m_resizedAt >= 200;
}

void HardwareView::paint(juce::Graphics &g)
{
	if (m_service) {
		paintService(g);
		drawBar(g);
		drawCritter(g);
		drawTooltip(g);
		if (m_showHelp)
			drawHelp(g);
		return;
	}
	const bool ownFace = (lemus::pixel::skinIndex() == 14 || lemus::pixel::skinIndex() == 16) && !lemus::pixel::flipped(); // SILVERBOX, POP SHOP: the face isn't the bars' colour
	if ((!ownFace && (skin::kCase != lemus::pixel::black.getARGB() || skin::kText != lemus::pixel::white.getARGB())) || skin::kOrange != lemus::pixel::warn.getARGB() || skin::kSubpanel != (skin::inverted ? (lemus::pixel::flipped() ? lemus::pixel::plate.interpolatedWith(juce::Colours::white, 0.42f) : lemus::pixel::plate).getARGB() : 0xffb0b0b0u) || skin::japanese != lemus::pixel::kSkins[lemus::pixel::skinIndex()].jp || m_skinSeen != lemus::pixel::skinIndex()) {
		m_skinSeen = lemus::pixel::skinIndex();
		skin::japanese = lemus::pixel::kSkins[lemus::pixel::skinIndex()].jp; // the MENU's skin toggle changed
		skin::apply(lemus::pixel::inverted(), lemus::pixel::black.getARGB(), lemus::pixel::white.getARGB(), lemus::pixel::warn.getARGB(), (lemus::pixel::flipped() ? lemus::pixel::plate.interpolatedWith(juce::Colours::white, 0.42f) : lemus::pixel::plate).getARGB(), lemus::pixel::kSkins[lemus::pixel::skinIndex()].band);
		if (lemus::pixel::skinIndex() == 14) // SILVERBOX: the bars and menus wear the dark blue-black of the key bands; the face stays silver
			skin::apply(true, 0xffbdbbb6u, 0xff26272au, lemus::pixel::warn.getARGB(), lemus::pixel::plate.getARGB(), lemus::pixel::kSkins[14].band);
		if (lemus::pixel::skinIndex() == 16 && !lemus::pixel::flipped()) // POP SHOP: green bars, a cobalt face
			skin::apply(true, 0xff3a74bdu, 0xff141414u, lemus::pixel::warn.getARGB(), lemus::pixel::plate.getARGB(), lemus::pixel::kSkins[16].band);
		skin::gel = lemus::pixel::skinIndex() == 6;
		skin::acid = lemus::pixel::skinIndex() == 5;
		if (skin::acid) { skin::darkPlate = !lemus::pixel::flipped(); skin::kPlateInk = lemus::pixel::flipped() ? 0xff1c2a18 : 0xffd6f0cc; } // inverted ACID has a light plate, so dark print
		skin::waldo = lemus::pixel::skinIndex() == 8;
		skin::ghibli = lemus::pixel::skinIndex() == 9;
		skin::real = lemus::pixel::skinIndex() == 10 || lemus::pixel::skinIndex() == 14 || lemus::pixel::skinIndex() == 15; // PLEXI too // SILVERBOX wears DNA REAL's photo knobs, caps and plate
		skin::mc202 = lemus::pixel::skinIndex() == 11;
		const bool silverKnobs = lemus::pixel::skinIndex() == 12 && !lemus::pixel::flipped();
		skin::variety = lemus::pixel::skinIndex() == 12 ? 1 : lemus::pixel::skinIndex() == 13 ? 2 : 0;
		skin::silver = lemus::pixel::skinIndex() == 14;
		skin::pop = lemus::pixel::skinIndex() == 16;
		skin::tr808 = lemus::pixel::skinIndex() == 17 && !lemus::pixel::flipped();
		if (skin::pop) { skin::kSeamDark = 0xff141414; skin::kKeyCapFace = 0xffee7364; skin::kKeyCapFaceLo = 0xffd95f52; }
		skin::monoKnobs = silverKnobs || skin::silver;
		skin::junoKnobs = lemus::pixel::skinIndex() == 13 && !lemus::pixel::flipped(); // SILVERBOX: the silver knurled knobs and bar selectors
		if (skin::mc202) { skin::darkPlate = false; skin::kPlateInk = 0xff1e1e20; skin::kSeamDark = 0xffffffff; skin::kKnobFace = 0xff18191c; skin::kKeyCapFace = 0xff5892c2; skin::kKeyCapFaceLo = 0xff467aa6; }
		if (skin::waldo) { skin::darkPlate = true; skin::kPlateInk = 0xffff5a4c; skin::kKnobFace = 0xff262d44; } // WALDO: the labels a bright, legible red (Skin.h), the outlines white
		if (silverKnobs) { skin::kKnobFace = 0xffc6c8cb; skin::kSeamDark = 0xffd8cfbd; } // MONO 79: silver caps, a cream rule
		if (skin::gel) {
			skin::kKnobFace = gel::babyBlue().getARGB();
			if (!lemus::pixel::flipped()) { skin::darkPlate = true; skin::kPlateInk = 0xffffffffu; } // COTTON CANDY: a darker baby-blue plate, white print
		}
		if (lemus::pixel::flipped() && !skin::real && !skin::gel && !skin::mc202 && !skin::waldo) skin::kKnobFace = 0xff222326; // INVERT ALL SKINS: a light background gets dark grey knobs
		m_staticScale = 0;
		m_swScale = 0; // the cached switch layer belongs to the old skin too
	}
	const float phys = juce::jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
	// Drawing the whole panel at a big (Retina, enlarged) size takes a while, and the window stays black until it is done. So a first,
	// quick draft is made at 1x and shown at once; the sharp one follows a moment later (50 ms, a couple of frames).
	bool wantStatic = redrawCache(m_static, m_staticScale, phys);
	float staticPhys = phys;
	if (wantStatic && phys > 1.25f) {
		const uint32_t nowMs = juce::Time::getMillisecondCounter();
		if (std::abs(m_staticScale - 1.0f) > 0.01f) { // no draft up yet: make one
			staticPhys = 1.0f;
			m_staticDraft = true;
			m_draftAt = nowMs;
		} else if (m_staticDraft && nowMs - m_draftAt < 50) {
			wantStatic = false; // the draft stays on screen for a moment first
		} else {
			m_staticDraft = false;
		}
	}
	if (wantStatic) {
		const float phys = staticPhys; // this render is made at that scale
		m_staticScale = phys;
		m_static = juce::Image(juce::Image::RGB, juce::roundToInt(kWidth * phys), juce::roundToInt(kPanelHeight * phys), true);
		juce::Graphics sg(m_static);
		sg.addTransform(juce::AffineTransform::scale(phys * kPxPerMm));
		renderStatic(sg);
		// Paint grain: faint per-pixel noise on the silver surfaces (not on the print).
		juce::Image::BitmapData bd(m_static, juce::Image::BitmapData::readWrite);
		juce::Random rng(303);
		if constexpr (!skin::kFlat) {
			if (bd.pixelFormat == juce::Image::RGB && bd.pixelStride == 3) { // the same arithmetic as the slow path below, read straight from the pixels (2 to 3 times faster)
				for (int y = 0; y < bd.height; ++y) {
					auto *px = reinterpret_cast<juce::PixelRGB *>(bd.getLinePointer(y));
					for (int x = 0; x < bd.width; ++x, ++px) {
						const int r = px->getRed(), gr = px->getGreen(), b = px->getBlue();
						const int hi = std::max(r, std::max(gr, b)), lo = std::min(r, std::min(gr, b));
						if (float(hi) / 255.0f < 0.55f || (hi > 0 ? float(hi - lo) / float(hi) : 0.0f) > 0.12f)
							continue;
						const float n = (rng.nextFloat() - 0.5f) * 0.035f;
						if (n > 0) {
							const float a = 1.0f / (1.0f + n);
							px->setARGB(255, juce::uint8(255 - a * float(255 - r)), juce::uint8(255 - a * float(255 - gr)), juce::uint8(255 - a * float(255 - b)));
						} else {
							const float a = 1.0f / (1.0f + (-n));
							px->setARGB(255, juce::uint8(a * float(r)), juce::uint8(a * float(gr)), juce::uint8(a * float(b)));
						}
					}
				}
			} else {
				for (int y = 0; y < bd.height; ++y)
					for (int x = 0; x < bd.width; ++x) {
						auto c = bd.getPixelColour(x, y);
						if (c.getBrightness() < 0.55f || c.getSaturation() > 0.12f)
							continue;
						const float n = (rng.nextFloat() - 0.5f) * 0.035f;
						bd.setPixelColour(x, y, n > 0 ? c.brighter(n) : c.darker(-n));
					}
			}
		}
		if (skin::mc202) {
			// MC-202: a very faint depth. The painted face and the plate fall off a touch from top to bottom, with a soft light from the
			// top left and a fine lit edge along the top; only pixels that are still the plain face or plate colour are touched.
			const juce::Colour face(skin::kCase), plate(skin::kSubpanel);
			const int faceEnd = juce::jmin(bd.height, juce::roundToInt(69.9f * kPxPerMm * phys));
			auto near = [](juce::Colour a2, juce::Colour b2) { return std::abs(a2.getRed() - b2.getRed()) + std::abs(a2.getGreen() - b2.getGreen()) + std::abs(a2.getBlue() - b2.getBlue()) < 9; };
			const float edge = 1.3f * phys;
			for (int y = 0; y < bd.height; ++y)
				for (int x = 0; x < bd.width; ++x) {
					const auto c = bd.getPixelColour(x, y);
					const bool onFace = y < faceEnd && near(c, face), onPlate = y >= faceEnd && near(c, plate);
					if (!onFace && !onPlate)
						continue;
					const float u = float(x) / float(bd.width), v = onFace ? float(y) / float(faceEnd) : float(y - faceEnd) / float(juce::jmax(1, bd.height - faceEnd));
					float d = (onFace ? 5.0f : 3.0f) * (0.5f - v) + (onFace ? 3.0f : 1.5f) * (0.5f - u) * 0.6f;
					if (onFace && y < edge) d += 9.0f * (1.0f - float(y) / edge);
					auto lift = [d](juce::uint8 ch) { return juce::uint8(juce::jlimit(0.0f, 255.0f, float(ch) + d)); };
					bd.setPixelColour(x, y, juce::Colour(lift(c.getRed()), lift(c.getGreen()), lift(c.getBlue())));
				}
		}
		if (skin::real) {
			// DNA REAL: the silver plate has a fine, even grain, like the cast and painted panel it copies.
			const int x0 = juce::jmax(0, juce::roundToInt(2.39f * kPxPerMm * phys)), x1 = juce::jmin(bd.width, juce::roundToInt(298.25f * kPxPerMm * phys));
			const int y0 = juce::jmax(0, juce::roundToInt(71.55f * kPxPerMm * phys)), y1 = juce::jmin(bd.height, juce::roundToInt(135.37f * kPxPerMm * phys));
			{ // The face is a dark charcoal, not flat black: a fine bead-blasted grain, a faint sheen from the top left, a lit top edge.
				const int fx1 = bd.width, fy1 = juce::jmin(bd.height, juce::roundToInt(69.9f * kPxPerMm * phys));
				juce::Random blast(2303);
				const float edge = 1.4f * phys;
				for (int y = 0; y < fy1; ++y)
					for (int x = 0; x < fx1; ++x) {
						const auto c = bd.getPixelColour(x, y);
						if (c.getBrightness() > 0.14f || c.getSaturation() > 0.5f)
							continue; // only the dark face itself, never the print
						const float u = float(x) / float(fx1), v = float(y) / float(fy1);
						float d = 1.5f * juce::jmax(0.0f, 1.0f - (u * 0.55f + v * 1.1f)); // the sheen
						d += blast.nextFloat() * 2.5f;                                    // the grain
						if (y < edge) d += 14.0f * (1.0f - float(y) / edge);              // the lit top edge
						if (x < edge) d += 14.0f * (1.0f - float(x) / edge);
						if (x > fx1 - 1 - edge) d += 6.0f;
						auto lift = [d](juce::uint8 ch) { return juce::uint8(juce::jlimit(0.0f, 255.0f, float(ch) + d)); };
						bd.setPixelColour(x, y, juce::Colour(lift(c.getRed()), lift(c.getGreen()), lift(c.getBlue())));
					}
			}
			juce::Random grain(1303);
			for (int y = y0; y < y1; ++y)
				for (int x = x0; x < x1; ++x) {
					const auto c = bd.getPixelColour(x, y);
					if (c.getBrightness() < 0.45f || c.getSaturation() > 0.15f)
						continue; // only the silver itself, not the print or the keys
					const float n = (grain.nextFloat() - 0.5f) * 0.2f;
					bd.setPixelColour(x, y, n > 0 ? c.brighter(n) : c.darker(-n));
				}
		}
	}
	g.drawImageTransformed(m_static, juce::AffineTransform::scale(1.0f / m_staticScale));

	{
		// The slide switches: their text and plates are heavy to draw, and change only when a switch is
		// moved, so they live in a cached layer (rebuilt after a switch or the skin changes, and not during a
		// resize, when the last one is simply scaled).
		const juce::String swKey = juce::String(int(juce::roundToInt(paramValue("waveform") * 2.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("velocitydest") * 3.0f))) + "," + juce::String(filterModePosition()) + "," + juce::String(int(juce::roundToInt(paramValue("filterslope") * 2.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("sweepspeed") * 2.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("accentsweepmode") * 2.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("lfodest") * 3.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("lfo2dest") * 3.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("lfo2wave") * 5.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("lfo2mode")))) + "," + juce::String(int(juce::roundToInt(paramValue("lfowave") * 5.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("lfomode")))) + "," + juce::String(int(juce::roundToInt(paramValue("resonancerange")))) + "," + juce::String(int(juce::roundToInt(paramValue("suboctave") * 4.0f))) + "," + juce::String(int(paramValue("subsync") > 0.5f)) + juce::String(int(paramValue("softsync") > 0.5f)) + "," + juce::String(int(paramValue("drone") > 0.5f)) + "," + juce::String(int(paramValue("sid") > 0.5f)) + juce::String(int(paramValue("userwave") > 0.5f)) + "," + juce::String(int(juce::roundToInt(paramValue("filtertype") * 2.0f))) + "," + juce::String(int(paramValue("poly") > 0.5f)) + "," + juce::String(juce::roundToInt(paramValue("voices") * 2.0f)) + "," + juce::String(int(juce::roundToInt(paramValue("timediv") * 5.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("vcaattackdest") * 2.0f))) + "," + juce::String(int(paramValue("drivepost") > 0.5f)) + "," + juce::String(int(TB303Processor::quality())) + "," + juce::String(m_staticScale) + "," + juce::String(lemus::pixel::skinIndex());
		const float layerPhys = m_staticScale; // the switch layer is made at whatever scale the static layer is at (a draft first, then sharp)
		if (!m_swLayer.isValid() || swKey != m_swKey || std::abs(m_swScale - layerPhys) > 0.01f) {
			m_swKey = swKey;
			m_swScale = layerPhys;
			m_swLayer = juce::Image(juce::Image::ARGB, juce::roundToInt(kWidth * layerPhys), juce::roundToInt(kPanelHeight * layerPhys), true);
			juce::Graphics sg(m_swLayer);
			sg.addTransform(juce::AffineTransform::scale(layerPhys * kPxPerMm));
			sg.saveState(); sg.addTransform(juce::AffineTransform::translation(1.0f, 0.0f)); drawWaveformSwitch(sg, juce::roundToInt(paramValue("waveform") * 2.0f)); sg.restoreState();
	        drawVelocityDestinationSwitch(sg, juce::roundToInt(paramValue("velocitydest") * 3.0f));
	        drawFilterModeSwitch(sg, filterModePosition());
	        drawFilterSlopeSwitch(sg, juce::roundToInt(paramValue("filterslope") * 2.0f));
	        drawSweepSpeedSwitch(sg, juce::roundToInt(paramValue("sweepspeed") * 2.0f));
	        drawAccentSweepModeSwitch(sg, juce::roundToInt(paramValue("accentsweepmode") * 2.0f));
	        drawLfoDestinationSwitch(sg, juce::roundToInt(paramValue("lfodest") * 3.0f));
	        drawLfo2DestinationSwitch(sg, juce::roundToInt(paramValue("lfo2dest") * 3.0f)); // at its place in the even row (rowSlot)
	        drawLfo2WaveSwitch(sg, juce::roundToInt(paramValue("lfo2wave") * 5.0f)); // at its place in the even row (rowSlot)
	        drawLfoWaveSwitch(sg, juce::roundToInt(paramValue("lfowave") * 5.0f));
	        drawResonanceRangeSwitch(sg, juce::roundToInt(paramValue("resonancerange")));
	        drawSubOctaveSwitch(sg, juce::roundToInt(paramValue("suboctave") * 4.0f));
	        drawSubSyncSwitch(sg, paramValue("subsync") > 0.5f ? (paramValue("softsync") > 0.5f ? 1 : 2) : 0);
	        drawDroneSwitch(sg, paramValue("drone") > 0.5f);
	        sg.saveState(); sg.addTransform(juce::AffineTransform::translation(-0.9f, 0.0f)); drawSidSwitch(sg, paramValue("sid") > 0.5f); sg.restoreState();
	        drawUserWaveSwitch(sg, paramValue("userwave") > 0.5f);
	        drawFilterTypeSwitch(sg, juce::roundToInt(paramValue("filtertype") * 2.0f));
	        drawVoicesSwitch(sg, paramValue("poly") > 0.5f);
	        drawVoiceCountSwitch(sg, juce::roundToInt(paramValue("voices") * 2.0f), paramValue("poly") > 0.5f);
	        { const int di = juce::roundToInt(paramValue("timediv") * 5.0f); drawTimeDivSwitch(sg, di == 5 ? 0 : di + 1); } // stored index 5 (1/4) is drawn first
	        drawDriveSwitch(sg, paramValue("drivepost") > 0.5f);
	        drawAttackDestSwitch(sg, juce::roundToInt(paramValue("vcaattackdest") * 2.0f)); // at its place in the even row (rowSlot)
	        drawQualitySwitch(sg, TB303Processor::quality());
		}
		g.drawImageTransformed(m_swLayer, juce::AffineTransform::scale(1.0f / m_swScale));
	}
	{
		juce::Graphics::ScopedSaveState s(g);
		g.addTransform(juce::AffineTransform::scale(kPxPerMm));
		drawKeyGaps(g, phys);
		for (size_t i = 0; i < m_knobs.size(); ++i) {
			if (isBarKnob(m_knobs[i])) // the SPREAD knobs live in the bar: drawn after it
				continue;
			const auto faceWas = skin::kKnobFace;
			if (std::strcmp(m_knobs[i].param, "userlevel") == 0)
				skin::kKnobFace = quietKnobFace(); // USER LVL stays in the background
			struct Restore { uint32_t &r; uint32_t v; ~Restore() { r = v; gQuietKnob = false; } } restoreFace{skin::kKnobFace, faceWas};
			gQuietKnob = std::strcmp(m_knobs[i].param, "userlevel") == 0;
			drawKnob(g, m_knobs[i], paramValue(m_knobs[i].param),
			         (m_hover.kind == HitKind::Knob && m_hover.index == int(i)) || (m_drag.kind == HitKind::Knob && m_drag.index == int(i)));
		}
		{ // DLY TIME's label is live: the note value while the delay is synced
			const bool synced = paramValue("delaysync") > 0.5f;
			const juce::String txt = synced ? juce::String(TB303Processor::delayDivName(TB303Processor::delayDivIndex(paramValue("delaytime")))) + " SYNC" : juce::String("DLY TIME");
			drawLegendPath(g, txt, {291.45f - 0.6f, 67.6f, 8.0f, 1.1f}, legendFont(PFont::HelvMedium, 1.15f), synced ? col(skin::kOrange) : col(skin::kText), false);
		}
		for (size_t i = 0; i < m_switches.size(); ++i) {
			auto *p = m_proc.params().getParameter(m_switches[i].param);
			const int n = int(m_switches[i].detentsDeg.size());
			const int pos = p ? juce::roundToInt(p->getValue() * (n - 1)) : 0;
			drawSwitch(g, m_switches[i], pos, m_hover.kind == HitKind::Switch && m_hover.index == int(i));
		}
		for (size_t i = 0; i < m_keys.size(); ++i)
			drawKey(g, m_keys[i], m_held.down(int(i)));
		for (const auto &l : m_leds)
			drawLed(g, l, m_snap.leds[size_t(l.led)]);
	}


	drawPatternGlow(g);
	drawMeter(g);
	drawControlText(g);
	drawBar(g);
	if (!m_service) { // S. SPREAD and U. SPREAD: small knobs in the bar, beside the UNISON pill
		juce::Graphics::ScopedSaveState s(g);
		g.addTransform(juce::AffineTransform::scale(kPxPerMm));
		const auto faceWas = skin::kKnobFace;
		skin::kKnobFace = quietKnobFace();
		gQuietKnob = true;
		for (size_t i = 0; i < m_knobs.size(); ++i)
			if (isBarKnob(m_knobs[i]))
				drawKnob(g, m_knobs[i], paramValue(m_knobs[i].param),
				         (m_hover.kind == HitKind::Knob && m_hover.index == int(i)) || (m_drag.kind == HitKind::Knob && m_drag.index == int(i)));
		skin::kKnobFace = faceWas;
		gQuietKnob = false;
		g.addTransform(juce::AffineTransform::scale(1.0f / kPxPerMm)); // back to pixels for the little labels under them
		namespace px = lemus::pixel;
		for (size_t i = 0; i < m_knobs.size(); ++i)
			if (isBarKnob(m_knobs[i])) {
				const char *name = std::strcmp(m_knobs[i].param, "unispread") == 0 ? "U.SPR" : std::strcmp(m_knobs[i].param, "reverbmix") == 0 ? "R.MIX" : "S.SPR";
				const auto c = centreOf(el(m_knobs[i].element)) * kPxPerMm;
				px::drawText(g, name, juce::roundToInt(c.x) - px::textWidth(name, 1, true) / 2, kPanelHeight + 30, 1, true, px::white);
			}
	}
	drawCritter(g);
	drawTooltip(g);
	if (m_showHelp)
		drawHelp(g);
}

// The fine printed line between each pair of note keys, as on a real 303's plate: from the tips of the keys down to the PATTERN band,
// all alike, a dark line that deepens and opens out at the foot, in the print colour of the other dividers (so it follows every skin).
// Drawn live, not in the cached picture, so every line lands on the same whole screen pixels at whatever size the window is: the
// same width and the same darkness each. `g` is in millimetres; `phys` the screen's pixels per point. It goes under the key caps and LEDs.
void HardwareView::drawKeyGaps(juce::Graphics &g, float phys)
{
	const int ref = findElement("lower_div_down_up");
	if (ref < 0)
		return;
	const auto ink = col(skin::elementColour(el(ref)));
	const float kx0 = 74.31f, pitch = 16.39f, bottom = 119.43f; // the C key's centre, the key spacing, the PATTERN band's top
	const float ds = kPxPerMm * juce::jmax(1.0f, phys);   // screen pixels per millimetre
	const float wPx = juce::jmax(2.0f, std::round(0.5f * ds));     // the same whole number of pixels for every line
	for (int k = 0; k < 7; ++k) {
		const bool behindBlackKey = k != 2 && k != 6;                 // the lines either side of E-F and B-C run free to the top
		const float top = behindBlackKey ? 103.2f : 79.5f;           // the others start where the black keys end
		const float x0 = std::round(((kx0 + pitch * (float(k) + 0.5f)) * ds) - 0.5f * wPx) / ds, w = wPx / ds;
		g.setColour(ink.withAlpha(0.8f));
		g.fillRect(x0, top, w, bottom - 0.7f - top);
		juce::Path foot; // deepens and opens out a little at the foot, running into the band
		foot.startNewSubPath(x0, bottom - 0.7f);
		foot.lineTo(x0 + w, bottom - 0.7f);
		foot.lineTo(x0 + w + 0.2f, bottom + 0.2f);
		foot.lineTo(x0 - 0.2f, bottom + 0.2f);
		foot.closeSubPath();
		g.setColour(ink);
		g.fillPath(foot);
	}
	// The double fine line that closes the keyboard on its right: the first at the edge of the high C key, the second carrying on up
	// from the outline that wraps round the corner of the PATTERN band.
	const float cx[2] = {197.75f, 198.94f}, ctop[2] = {79.5f, 97.0f};
	for (int j = 0; j < 2; ++j) {
		const float wj = juce::jmax(1.0f, std::round(0.3f * ds)); // both as fine as the outline the second continues
		const float x0 = std::round((cx[j] * ds) - 0.5f * wj) / ds;
		g.setColour(ink);
		g.fillRect(x0, ctop[j], wj / ds, bottom - ctop[j] + 0.5f);
	}
}

// A soft coloured halo round RANDOM / WILD / SAFE while one is held, easing out when it is let go.
void HardwareView::drawMeter(juce::Graphics &g)
{
	if (m_service)
		return;
	juce::Graphics::ScopedSaveState s(g);
	g.addTransform(juce::AffineTransform::scale(kPxPerMm));
	// Centred between the panel's left edge and the badge (x 0 to 9.7 mm), under the USER LVL label, down to the badge's foot.
	const float cx = 4.85f, top = 42.0f, bottom = 58.4f, barW = 0.75f, gap = 0.35f;
	const auto level = [](float a) { // -48 dB at the foot, 0 dB (full scale) at the top
		const float db = 20.0f * std::log10(juce::jmax(a, 1e-6f));
		return juce::jlimit(0.0f, 1.0f, (db + 48.0f) / 48.0f);
	};
	juce::ColourGradient grad(juce::Colour(0xff3fbf4a), 0.0f, bottom, juce::Colour(0xffe8402e), 0.0f, top, false);
	grad.addColour(0.75, juce::Colour(0xffe8dc45)); // yellow from about -12 dB
	grad.addColour(0.9, juce::Colour(0xffefb03a));
	for (int ch = 0; ch < 2; ++ch) {
		const float x = cx - gap * 0.5f - barW + float(ch) * (barW + gap);
		const juce::Rectangle<float> track(x, top, barW, bottom - top);
		g.setColour(juce::Colour(0xff111111));
		g.fillRect(track);
		const float h = level(m_meterShown[ch]) * track.getHeight();
		if (h > 0.0f) {
			g.setGradientFill(grad);
			g.fillRect(track.withTop(bottom - h));
		}
		const float rms = m_proc.meterRms(ch);
		if (rms > 1e-5f) { // the RMS: a yellow tick across the bar
			const float y = bottom - level(rms) * track.getHeight();
			g.setColour(juce::Colour(0xff111111));
			g.fillRect(x - 0.12f, y - 0.32f, barW + 0.24f, 0.64f);
			g.setColour(juce::Colour(0xffffe14a));
			g.fillRect(x - 0.12f, y - 0.2f, barW + 0.24f, 0.4f);
		}
	}
}

void HardwareView::drawPatternGlow(juce::Graphics &g)
{
	if (m_service)
		return;
	juce::Graphics::ScopedSaveState s(g);
	g.addTransform(juce::AffineTransform::scale(kPxPerMm));
	const float xs[3] = {kRandomX, kWildX, kSafeX};
	const float ys[3] = {kRandomY, kRandomY, kRandomY};
	const juce::uint32 cols[3] = {0xffff3a30u, 0xffffa020u, 0xff40e070u};
	for (int i = 0; i < 3; ++i) {
		const float a = m_patGlow[i];
		if (a <= 0.0f)
			continue;
		const juce::Colour c(cols[i]);
		const float cy = ys[i], r = 6.2f;
		juce::ColourGradient halo(c.withAlpha(0.60f * a), xs[i], cy, c.withAlpha(0.0f), xs[i] + r, cy, true);
		halo.addColour(0.35, c.withAlpha(0.28f * a));
		g.setGradientFill(halo);
		g.fillEllipse(xs[i] - r, cy - r, 2 * r, 2 * r);
		g.setColour(c.brighter(0.4f).withAlpha(0.55f * a)); // the lens itself lit
		g.fillEllipse(xs[i] - 1.7f, cy + 0.15f - 1.7f, 3.4f, 3.4f);
	}
}

void HardwareView::releaseTextFocus()
{
	if (!juce::JUCEApplicationBase::isStandaloneApp()) {
		setWantsKeyboardFocus(false);
		giveAwayKeyboardFocus();
	}
}

void HardwareView::commitControlText()
{
	if (!m_ctlEditing)
		return;
	m_ctlEditing = false;
	releaseTextFocus();
	const auto name = m_ctlBuffer.trim();
	m_proc.setControlledBy(name); // empty: back to the prompt
	repaint();
}

void HardwareView::drawControlText(juce::Graphics &g)
{
	// Where "COMPUTER CONTROLLED" is printed on a real 303. In the bar's pixel letters, a size under the print's.
	namespace px = lemus::pixel;
	const juce::Rectangle<int> area(juce::roundToInt(kCtlX0 * kPxPerMm), juce::roundToInt(kCtlY0 * kPxPerMm),
	                                juce::roundToInt((kCtlX1 - kCtlX0) * kPxPerMm), juce::roundToInt((kCtlY1 - kCtlY0) * kPxPerMm));
	const bool blink = (juce::Time::getMillisecondCounter() / 500) % 2 == 0;
	const auto name = m_proc.controlledBy();
	juce::String text;
	if (m_ctlEditing)
		text = m_ctlBuffer.isEmpty() ? juce::String("WHO'S CONTROLLING THIS?") : m_ctlBuffer;
	else
		text = name.isEmpty() ? juce::String("WHO'S CONTROLLING THIS?") : name + " CONTROLLED";
	const bool waiting = m_ctlEditing || name.isEmpty(); // the prompt or a name being typed: the dash blinks
	const bool isPrompt = text == "WHO'S CONTROLLING THIS?"; // the prompt is red; what the user types and the finished line are white
	auto ink = isPrompt ? juce::Colour(0xffe8362a) : col(skin::kText);
	if (m_ctlEditing && m_ctlBuffer.isEmpty())
		ink = ink.withAlpha(0.8f);
	const juce::String shown = waiting ? text + (blink ? "_" : " ") : text;
	// The line fits the white rule above it: it starts where the rule starts and, at full length, ends where it ends (the
	// prompt, or a long name, is scaled to fit; a short finished line is centred under the rule at the same size).
	const int w = px::textWidth(shown, 2, false);
	const int y = area.getY() + (area.getHeight() - 14) / 2 + juce::roundToInt(1.0f * kPxPerMm); // sits 1 mm lower, clear of the logo above
	const float cy = float(y) + 7.0f;
	const float ruleX0 = kCtlRuleX0 * kPxPerMm, ruleW = (kCtlRuleX1 - kCtlRuleX0) * kPxPerMm;
	const float promptW = float(px::textWidth(juce::String("WHO'S CONTROLLING THIS?_"), 2, false));
	const float kScale = ruleW / promptW; // the prompt's size: the height of every line
	// typing: the prompt's width at most; a finished line is stretched across the whole rule, end to end (a very short name is
	// not stretched past about twice the prompt's letter width, and is centred instead)
	const float kScaleX = waiting ? juce::jmin(kScale, ruleW / float(w)) : juce::jmin(ruleW / float(w), 1.9f * kScale);
	const float drawnW = float(w) * kScaleX;
	const float left = waiting ? ruleX0 : ruleX0 + 0.5f * (ruleW - drawnW); // typing starts at the rule's start, so the dash stays put
	const float anchorX = left;
	constexpr float kTall = 1.55f; // taller than wide, so it is not skinny beside the logo above (about 1.7 mm more height)
	// A soft glow behind the letters, like a lit clock display: the text drawn into a small cached image and
	// blurred, repainted only when the line (or the blinking dash) changes. SILVERBOX: dark print, no glow.
	if (!skin::silver) {
		const float sc = juce::jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
		constexpr int pad = 16;
		const juce::String key = shown + "|" + juce::String::toHexString(int(ink.getARGB())) + "|" + juce::String(sc) + "|" + juce::String(waiting ? 1 : 0);
		if (key != m_ctlGlowKey || !m_ctlGlowImg.isValid()) {
			m_ctlGlowKey = key;
			juce::Image src(juce::Image::ARGB, juce::roundToInt((area.getWidth() + 2 * pad) * sc), juce::roundToInt((area.getHeight() + 2 * pad) * sc), true);
			{
				juce::Graphics gi(src);
				gi.addTransform(juce::AffineTransform::scale(sc).translated(0, 0).followedBy(juce::AffineTransform()));
				gi.addTransform(juce::AffineTransform::translation(float(pad - area.getX()), float(pad - area.getY())));
				gi.addTransform(juce::AffineTransform::scale(kScaleX, kScale * kTall, anchorX, cy));
				px::drawText(gi, shown, juce::roundToInt(left), y, 2, false, ink);
			}
			juce::Image out(juce::Image::ARGB, src.getWidth(), src.getHeight(), true);
			juce::GlowEffect glow;
			glow.setGlowProperties(4.0f * sc, ink.withAlpha(0.95f));
			juce::Graphics go(out);
			glow.applyEffect(src, go, 1.0f, 1.0f);
			m_ctlGlowImg = out;
		}
		g.drawImageTransformed(m_ctlGlowImg, juce::AffineTransform::scale(1.0f / sc).translated(float(area.getX() - pad), float(area.getY() - pad)));
	}
	juce::Graphics::ScopedSaveState state(g);
	g.addTransform(juce::AffineTransform::scale(kScaleX, kScale * kTall, anchorX, cy));
	px::drawText(g, shown, juce::roundToInt(left), y, 2, false, ink);
}

// ====================================================================== interaction

HardwareView::Hit HardwareView::hitTest(juce::Point<float> p) const
{
	if (p.y >= kPanelHeight) {
		const int i = m_bar.hit(p);
		if (i == lemus::panel::Bar::kHelp)
			return {HitKind::BarHelp, int(BarItem::Help)};
		if (i == m_barSync)
			return {HitKind::BarSync, int(BarItem::Sync)};
		if (i == m_barMods)
			return {HitKind::BarMods, int(BarItem::Mods)};
		if (!m_service && patchPillRect().toFloat().contains(p))
			return {HitKind::BarPatch, 0};
		if (!m_service && selectPillRect().toFloat().contains(p))
			return {HitKind::BarSelect, 0};
		if (!m_service && midiPillRect().toFloat().contains(p))
			return {HitKind::BarMidi, 0};
		if (!m_service && declickPillRect().toFloat().contains(p))
			return {HitKind::BarDeclick, 0};
		if (!m_service && unisonPillRect().toFloat().contains(p))
			return {HitKind::BarUnison, 0};
		if (!m_service && smoothPillRect().toFloat().contains(p))
			return {HitKind::BarSmooth, 0};
		if (!m_service) { // the bar's knobs (S.SPR, U.SPR, R.MIX) sit in the bar, beside the UNISON pill
			const auto mm = toMm(p);
			for (size_t i = 0; i < m_knobs.size(); ++i) {
				if (!isBarKnob(m_knobs[i]))
					continue;
				const Element &e = el(m_knobs[i].element);
				if (centreOf(e).getDistanceFrom(mm) < (e.x1 - e.x0) * 0.5f + 0.5f)
					return {HitKind::Knob, int(i)};
			}
		}
		return {};
	}
	if (m_service)
		return hitTestService(p);
	const auto mm = toMm(p);
	if (juce::Rectangle<float>(kCtlX0, kCtlY0, kCtlX1 - kCtlX0, kCtlY1 - kCtlY0).contains(mm))
		return {HitKind::ControlText, 0};
	if (juce::Rectangle<float>(61.0f, 0.0f, 13.0f, 7.4f).contains(mm))
		return {HitKind::VoiceCount, 0};
	if (juce::Rectangle<float>(32.0f, 64.0f, 23.0f, 6.0f).contains(mm))
		return {HitKind::TimeDiv, 0};
	if (juce::Rectangle<float>(250.5f, 64.8f, 21.0f, 5.2f).contains(mm))
		return {HitKind::DriveSwitch, 0};
	if (mm.getDistanceFrom({kRandomX, kRandomY}) < 3.0f)
		return {HitKind::Random, 0};
	if (mm.getDistanceFrom({kWildX, kRandomY}) < 2.6f)
		return {HitKind::RandomWild, 0};
	if (mm.getDistanceFrom({kSafeX, kRandomY}) < 2.6f)
		return {HitKind::RandomSafe, 0};
    if (rowSlot(juce::Rectangle<float>(229.4f, 33.0f, 13.5f, 5.0f)).contains(mm))
        return {HitKind::Lfo2Destination, 0};
    if (rowSlot(juce::Rectangle<float>(246.55f, 33.0f, 15.6f, 5.0f)).contains(mm))
        return {HitKind::Lfo2Wave, 0};
    if (rowSlot(juce::Rectangle<float>(174.8f, 33.0f, 13.5f, 5.0f)).contains(mm))
        return {HitKind::VelocityDestination, 0};
    if (rowSlot(juce::Rectangle<float>(83.8f, 33.0f, 16.0f, 5.0f)).contains(mm))
        return {HitKind::FilterMode, 0};
    if (rowSlot(juce::Rectangle<float>(102.0f, 33.0f, 13.5f, 5.0f)).contains(mm))
        return {HitKind::FilterSlope, 0};
    if (rowSlot(juce::Rectangle<float>(65.6f, 33.0f, 13.5f, 5.0f)).contains(mm))
        return {HitKind::SubOctave, 0};
    if (rowSlot(juce::Rectangle<float>(284.0f, 33.0f, 13.5f, 5.0f)).contains(mm))
        return {HitKind::Drone, 0};
    if (juce::Rectangle<float>(61.0f, 15.8f, 13.0f, 9.0f).contains(mm))
        return {HitKind::FilterType, 0};
    if (juce::Rectangle<float>(61.0f, 7.4f, 13.0f, 8.2f).contains(mm))
        return {HitKind::Voices, 0};
    if (rowSlot(juce::Rectangle<float>(265.3f, 28.4f, 14.5f, 9.0f)).contains(mm))
        return {HitKind::AttackDest, 0};
    if (rowSlot(juce::Rectangle<float>(29.2f, 33.0f, 13.5f, 5.0f)).contains(mm))
        return {HitKind::Quality, 0};
    if (rowSlot(juce::Rectangle<float>(47.4f, 33.0f, 13.5f, 5.0f)).contains(mm))
        return {HitKind::SubSync, 0};
    if (rowSlot(juce::Rectangle<float>(120.2f, 33.0f, 13.5f, 5.0f)).contains(mm))
        return {HitKind::ResonanceRange, 0};
    if (rowSlot(juce::Rectangle<float>(138.4f, 33.0f, 13.5f, 5.0f)).contains(mm))
        return {HitKind::SweepSpeed, 0};
	for (size_t i = 0; i < m_knobs.size(); ++i) {
		const Element &e = el(m_knobs[i].element);
		if (centreOf(e).getDistanceFrom(mm) < (e.x1 - e.x0) * 0.5f + 0.5f)
			return {HitKind::Knob, int(i)};
	}
	for (size_t i = 0; i < m_switches.size(); ++i) {
		const Element &e = el(m_switches[i].element);
		if (centreOf(e).getDistanceFrom(mm) < (e.x1 - e.x0) * 0.5f + 1.0f)
			return {HitKind::Switch, int(i)};
	}
	for (size_t i = 0; i < m_keys.size(); ++i)
		if (boxOf(el(m_keys[i].element)).expanded(0.6f).contains(mm))
			return {HitKind::Key, int(i)};

    if (rowSlot(juce::Rectangle<float>(156.6f, 33.0f, 13.5f, 5.0f)).contains(mm))        return {HitKind::AccentSweepMode, 0};
    if (rowSlot(juce::Rectangle<float>(193.0f, 33.0f, 13.5f, 5.0f)).contains(mm))        return {HitKind::LfoDestination, 0};
    if (rowSlot(juce::Rectangle<float>(210.15f, 27.0f, 15.6f, 11.0f)).contains(mm))
        return {HitKind::LfoWave, 0};

    if (juce::Rectangle<float>(44.1f, 0.0f, 14.0f, 8.0f).contains(mm))
        return {HitKind::Sid, 0};
    if (rowSlot(juce::Rectangle<float>(9.7f, 33.0f, 13.5f, 5.0f)).contains(mm))
        return {HitKind::UserWave, 0};
    if (juce::Rectangle<float>(26.5f, 0.0f, 19.0f, 8.0f).contains(mm))
        return {HitKind::Waveform, 0};

    return {};
}

void HardwareView::mouseMove(const juce::MouseEvent &e)
{
    const Hit h = hitTest(e.position);
    if (h.kind != m_hover.kind || h.index != m_hover.index) {
        m_hover = h;
        setMouseCursor(h.kind == HitKind::None ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
        repaint();
    }
}

void HardwareView::mouseExit(const juce::MouseEvent &)
{
	m_hover = {};
	repaint();
}

void HardwareView::mouseDown(const juce::MouseEvent &e)
{
	if (juce::JUCEApplicationBase::isStandaloneApp())
		grabKeyboardFocus();
	if (m_showHelp) { // a click turns to the next page; on the last page it closes
		if (m_helpPage < 4)
			++m_helpPage;
		else {
			m_showHelp = false;
			m_helpPage = 0;
		}
		repaint();
		return;
	}
	m_drag = hitTest(e.position);
	m_dragStart = e.position;
	if (m_ctlEditing && m_drag.kind != HitKind::ControlText)
		commitControlText(); // a click elsewhere finishes the line
	switch (m_drag.kind) {
	case HitKind::ControlText:
		if (!m_ctlEditing) {
			m_ctlEditing = true;
			m_ctlBuffer = m_proc.controlledBy();
			m_ctlFresh = m_ctlBuffer.isNotEmpty(); // the old name starts out selected: the first letter typed replaces it, BACKSPACE edits it
		}
		setWantsKeyboardFocus(true); // typing a name needs the keys, in a DAW too. Asked for on EVERY click, so a line left
		grabKeyboardFocus();         // open when the keys were lost (the host took them) can be clicked and typed into again
		repaint();
		break;
	case HitKind::Knob: {
		// SHIFT-click toggles tempo sync on the DELAY TIME and the two LFO RATE knobs (there are no sync switches for them)
		const char *kp = m_knobs[size_t(m_drag.index)].param;
		const char *syncParam = std::strcmp(kp, "delaytime") == 0 ? "delaysync" : std::strcmp(kp, "lforate") == 0 ? "lfomode" : std::strcmp(kp, "lfo2rate") == 0 ? "lfo2mode" : nullptr;
		if (syncParam != nullptr && (e.mods.isShiftDown() || e.mods.isRightButtonDown() || e.mods.isAltDown())) { // SHIFT, right-click or ALT: some hosts swallow one of them
			setParamValue(syncParam, paramValue(syncParam) > 0.5f ? 0.0f : 1.0f);
			m_drag = {};
			repaint();
			break;
		}
		m_dragStartValue = paramValue(m_knobs[size_t(m_drag.index)].param);
		if (auto *p = m_proc.params().getParameter(m_knobs[size_t(m_drag.index)].param))
			p->beginChangeGesture();
		break;
	}
	case HitKind::Switch: {
		auto *p = m_proc.params().getParameter(m_switches[size_t(m_drag.index)].param);
		m_dragStartValue = p ? p->getValue() : 0;
		break;
	}
	case HitKind::Key: {
		// A right-click (ctrl-click on a Mac) latches it, so steps that need two keys at once, such
		// as TAP with ACCENT, work with the mouse alone. RUN/STOP acts on the press: it doesn't latch.
		if (!m_held.mouseDown(m_drag.index, e.mods, m_keys[size_t(m_drag.index)].key >= 0))
			m_drag = {};
		break;
	}
        case HitKind::Waveform:

            setParamValue("waveform", float((juce::roundToInt(paramValue("waveform") * 2.0f) + 1) % 3) / 2.0f);
            // SUB plays only the sub oscillator, so with SUB LEVEL at 0 the switch would give silence: bring the level up to
            // where SUB is as loud as SAW and SQR (measured: 0.70). A level already above that is left alone. Leaving SUB puts
            // the level back if it is still the value this set, so SAW and SQR do not pick up a sub underneath.
            {
                const int now = juce::roundToInt(paramValue("waveform") * 2.0f);
                const float lvl = paramValue("sublevel");
                if (now == 1 && lvl < 0.70f) {
                    m_subLevelBefore = lvl;
                    setParamValue("sublevel", 0.70f);
                } else if (now != 1 && m_subLevelBefore >= 0.0f && std::abs(lvl - 0.70f) < 0.005f) {
                    setParamValue("sublevel", m_subLevelBefore);
                    m_subLevelBefore = -1.0f;
                } else if (now != 1) {
                    m_subLevelBefore = -1.0f;
                }
            }

            break;

        case HitKind::SweepSpeed:
            break;

        case HitKind::AccentSweepMode:
        case HitKind::LfoDestination:
        case HitKind::Lfo2Destination:
        case HitKind::Lfo2Wave:
        case HitKind::Lfo2Mode:
        case HitKind::LfoWave:
        case HitKind::LfoMode:
        case HitKind::VelocityDestination:
        case HitKind::FilterMode:
        case HitKind::FilterSlope:
        case HitKind::ResonanceRange:
        case HitKind::SubOctave:
        case HitKind::SubSync:
        case HitKind::Quality:
        case HitKind::Drone:
        case HitKind::Sid:
        case HitKind::UserWave:
        case HitKind::FilterType:
        case HitKind::Voices:
        case HitKind::VoiceCount:
        case HitKind::TimeDiv:
        case HitKind::DriveSwitch:
        case HitKind::AttackDest:
            break;

	case HitKind::BarDeclick:
		setParamValue("declick", paramValue("declick") > 0.5f ? 0.0f : 1.0f);
		break;
	case HitKind::BarMidi: { // REVERB: the next type (right-click or shift-click: the one before)
		const int cur = juce::roundToInt(paramValue("reverb") * 4.0f);
		const int next = (cur + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 4 : 1)) % 5;
		setParamValue("reverb", float(next) / 4.0f);
		break;
	}
	case HitKind::BarSmooth:
		setParamValue("smooth", paramValue("smooth") > 0.5f ? 0.0f : 1.0f);
		break;
	case HitKind::BarUnison:
		setParamValue("unisonon", paramValue("unisonon") > 0.5f ? 0.0f : 1.0f);
		break;
	case HitKind::BarSelect:
		m_randomMsg = m_proc.pressSelect();
		m_randomUntil = juce::Time::getMillisecondCounter() + 4000;
		break;
	case HitKind::BarPatch:
	case HitKind::PatchRandom:
		m_randomMsg = m_proc.pressPatch();
		m_randomUntil = juce::Time::getMillisecondCounter() + 4000;
		break;
	case HitKind::RandomWild:
	case HitKind::RandomSafe:
	case HitKind::Random:
		m_randomMsg = (e.mods.isShiftDown() || e.mods.isRightButtonDown() || e.mods.isCtrlDown()) ? m_proc.undoRandom()
		              : m_proc.randomizePattern(m_drag.kind == HitKind::RandomWild ? 1 : m_drag.kind == HitKind::RandomSafe ? 2 : 0);
		m_randomUntil = juce::Time::getMillisecondCounter() + 4000;
		break;
	case HitKind::BarSync:
		setParamValue("sync", paramValue("sync") > 0.5f ? 0.0f : 1.0f);
		break;
	case HitKind::BarService:
		setService(!m_service);
		break;
	case HitKind::BarMods:
		setModsOpen(!m_modsOpen);
		break;
	case HitKind::Trimmer:
	case HitKind::TrimSlider:
		// On the board or its control: picking it lights it up and sets the instruments on it.
		if (m_drag.index != m_trim)
			setServiceTrim(m_drag.index);
		if (auto *p = m_proc.params().getParameter(pickId(m_drag.index)))
			p->beginChangeGesture();
		// A click only picks it; a drag turns it from where it is, never jumping to the mouse.
		m_dragStartValue = paramValue(pickId(m_drag.index));
		break;
	case HitKind::TrimRow:
		setServiceTrim(m_drag.index);
		break;
	case HitKind::BarHelp:
		m_showHelp = !m_showHelp;
		m_helpPage = 0;
		break;
	default:
		break;
	}
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	if (m_drag.kind == HitKind::Knob) {
		const bool subFine = std::strcmp(m_knobs[size_t(m_drag.index)].param, "subfinetune") == 0;
		const float sens = e.mods.isShiftDown() && !subFine ? 0.0008f : 0.004f;
		const float dy = (m_dragStart.y - e.position.y) + (e.position.x - m_dragStart.x) * 0.3f;
		float value = m_dragStartValue + dy * sens;
		if (subFine && e.mods.isShiftDown()) // SUB FINE + shift: whole semitones
			value = subFineSemitone(juce::jlimit(0.0f, 1.0f, value), paramValue("subsync") > 0.5f);
		setParamValue(m_knobs[size_t(m_drag.index)].param, snapCentred(m_knobs[size_t(m_drag.index)].param, value, e.mods.isShiftDown()));
	} else if (m_drag.kind == HitKind::Switch) {
		const auto &s = m_switches[size_t(m_drag.index)];
		const auto c = m_service ? servicePos(s.element) : centreOf(el(s.element)) * kPxPerMm;
		const float deg = juce::radiansToDegrees(std::atan2(e.position.x - c.x, -(e.position.y - c.y)));
		int best = 0;
		for (size_t i = 0; i < s.detentsDeg.size(); ++i)
			if (std::abs(s.detentsDeg[i] - deg) < std::abs(s.detentsDeg[size_t(best)] - deg))
				best = int(i);
		setParamValue(s.param, float(best) / float(s.detentsDeg.size() - 1));
	} else if (m_drag.kind == HitKind::Trimmer) {
		// A trimmer turns a long way for a short drag on the board: shift for a screwdriver's touch.
		const float sens = e.mods.isShiftDown() ? 0.0002f : 0.002f;
		const float dy = (m_dragStart.y - e.position.y) + (e.position.x - m_dragStart.x) * 0.3f;
		setParamValue(TB303Processor::kTrimIds[m_drag.index], m_dragStartValue + dy * sens);
	} else if (m_drag.kind == HitKind::TrimSlider) {
		// Along the control's track; shift a tenth as far.
		const float dx = (e.position.x - m_dragStart.x) / trimTrack(m_drag.index).getWidth();
		setParamValue(pickId(m_drag.index), m_dragStartValue + dx * (e.mods.isShiftDown() ? 0.1f : 1.0f));
	}
	repaint();
}

void HardwareView::mouseUp(const juce::MouseEvent &e)
{
	if (m_drag.kind == HitKind::Key) {
		m_held.mouseUp(m_drag.index);
	} else if (m_drag.kind == HitKind::Knob) {
		if (auto *p = m_proc.params().getParameter(m_knobs[size_t(m_drag.index)].param))
			p->endChangeGesture();
	} else if (m_drag.kind == HitKind::Trimmer || m_drag.kind == HitKind::TrimSlider) {
		if (auto *p = m_proc.params().getParameter(pickId(m_drag.index)))
			p->endChangeGesture();
	} else if (m_drag.kind == HitKind::Switch && e.getDistanceFromDragStart() < 4) {
		// Click without dragging steps to the next position (wrapping).
		const auto &s = m_switches[size_t(m_drag.index)];
		const int n = int(s.detentsDeg.size());
		const int pos = juce::roundToInt(m_dragStartValue * (n - 1));
		setParamValue(s.param, float((pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? n - 1 : 1)) % n) / float(n - 1));
    } else if (m_drag.kind == HitKind::SweepSpeed && e.getDistanceFromDragStart() < 4) {
        const int pos = juce::roundToInt(paramValue("sweepspeed") * 2.0f);
        const int next = (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 2 : 1)) % 3;
        setParamValue("sweepspeed", float(next) / 2.0f);
    } else if (m_drag.kind == HitKind::FilterMode && e.getDistanceFromDragStart() < 4) {
        const int pos = filterModePosition();
        const int next = (pos + (e.mods.isRightButtonDown() ||
            e.mods.isShiftDown() ? 3 : 1)) % 4;
        // positions 0-2 are LP / BP / SEM, position 3 is the 12 dB high-pass (its own switch, so old presets stay valid)
        setParamValue("filterhp", next == 3 ? 1.0f : 0.0f);
        setParamValue("filtermode", next == 3 ? 0.0f : float(next) / 2.0f);
    } else if (m_drag.kind == HitKind::VelocityDestination &&
               e.getDistanceFromDragStart() < 4) {
        const int pos = std::clamp(
            juce::roundToInt(paramValue("velocitydest") * 3.0f), 0, 3);
        const int next = (pos + (e.mods.isRightButtonDown() ||
            e.mods.isShiftDown() ? 3 : 1)) % 4;
        setParamValue("velocitydest", float(next) / 3.0f);
    } else if (m_drag.kind == HitKind::FilterSlope && e.getDistanceFromDragStart() < 4) {
        const int pos = juce::roundToInt(paramValue("filterslope") * 2.0f);
        const int next = (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 2 : 1)) % 3;
        setParamValue("filterslope", float(next) / 2.0f);
    } else if (m_drag.kind == HitKind::AccentSweepMode && e.getDistanceFromDragStart() < 4) {
        const int pos = juce::roundToInt(paramValue("accentsweepmode") * 2.0f);
        const int next = (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 2 : 1)) % 3;
        setParamValue("accentsweepmode", float(next) / 2.0f);
    } else if (m_drag.kind == HitKind::LfoDestination && e.getDistanceFromDragStart() < 4) {
        const int pos = juce::roundToInt(paramValue("lfodest") * 3.0f);
        const int next = (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 3 : 1)) % 4;
        setParamValue("lfodest", float(next) / 3.0f);
    } else if (m_drag.kind == HitKind::Lfo2Destination && e.getDistanceFromDragStart() < 4) {
        const int pos = juce::roundToInt(paramValue("lfo2dest") * 3.0f);
        const int next = (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 3 : 1)) % 4;
        setParamValue("lfo2dest", float(next) / 3.0f);
    } else if (m_drag.kind == HitKind::Lfo2Wave && e.getDistanceFromDragStart() < 4) {
        const int pos = juce::roundToInt(paramValue("lfo2wave") * 5.0f);
        const int next = (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 5 : 1)) % 6;
        setParamValue("lfo2wave", float(next) / 5.0f);
    } else if (m_drag.kind == HitKind::Lfo2Mode && e.getDistanceFromDragStart() < 4) {
        setParamValue("lfo2mode", juce::roundToInt(paramValue("lfo2mode")) == 0 ? 1.0f : 0.0f);
    } else if (m_drag.kind == HitKind::LfoWave && e.getDistanceFromDragStart() < 4) {
        const int pos = juce::roundToInt(paramValue("lfowave") * 5.0f);
        const int next = (pos + (e.mods.isRightButtonDown() ||
            e.mods.isShiftDown() ? 5 : 1)) % 6;
        setParamValue("lfowave", float(next) / 5.0f);
    } else if (m_drag.kind == HitKind::LfoMode && e.getDistanceFromDragStart() < 4) {
        const int pos = juce::roundToInt(paramValue("lfomode"));
        setParamValue("lfomode", pos == 0 ? 1.0f : 0.0f);
    } else if (m_drag.kind == HitKind::ResonanceRange && e.getDistanceFromDragStart() < 4) {
            const int pos = juce::roundToInt(paramValue("resonancerange"));
            const int next = pos == 0 ? 1 : 0;
            setParamValue("resonancerange", float(next));
    } else if (m_drag.kind == HitKind::SubOctave && e.getDistanceFromDragStart() < 4) {
        const int pos = juce::roundToInt(paramValue("suboctave") * 4.0f);
        const int next = (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 4 : 1)) % 5;
        setParamValue("suboctave", float(next) / 4.0f);
    } else if (m_drag.kind == HitKind::AttackDest && e.getDistanceFromDragStart() < 4) {
        const int pos = std::clamp(juce::roundToInt(paramValue("vcaattackdest") * 2.0f), 0, 2);
        const int next = (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 2 : 1)) % 3;
        setParamValue("vcaattackdest", float(next) / 2.0f);
    } else if (m_drag.kind == HitKind::VoiceCount && e.getDistanceFromDragStart() < 4) {
        const int pos = std::clamp(juce::roundToInt(paramValue("voices") * 2.0f), 0, 2);
        const int next = (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 2 : 1)) % 3;
        setParamValue("voices", float(next) / 2.0f);
    } else if (m_drag.kind == HitKind::TimeDiv && e.getDistanceFromDragStart() < 4) {
        const int di = std::clamp(juce::roundToInt(paramValue("timediv") * 5.0f), 0, 5);
        const int pos = di == 5 ? 0 : di + 1; // the panel order is 1/4, 1/2, 2/3, 1, 3/2, 2; the stored index has 1/4 last
        const int next = (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 5 : 1)) % 6;
        setParamValue("timediv", float(next == 0 ? 5 : next - 1) / 5.0f);
    } else if (m_drag.kind == HitKind::DriveSwitch && e.getDistanceFromDragStart() < 4) {
        setParamValue("drivepost", paramValue("drivepost") > 0.5f ? 0.0f : 1.0f);
    } else if (m_drag.kind == HitKind::Voices && e.getDistanceFromDragStart() < 4) {
        setParamValue("poly", paramValue("poly") > 0.5f ? 0.0f : 1.0f);
    } else if (m_drag.kind == HitKind::FilterType && e.getDistanceFromDragStart() < 4) {
        const int pos = std::clamp(juce::roundToInt(paramValue("filtertype") * 2.0f), 0, 2);
        const int next = (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 2 : 1)) % 3;
        setParamValue("filtertype", float(next) / 2.0f);
    } else if (m_drag.kind == HitKind::Drone && e.getDistanceFromDragStart() < 4) {
        setParamValue("drone", paramValue("drone") > 0.5f ? 0.0f : 1.0f);
    } else if (m_drag.kind == HitKind::Sid && e.getDistanceFromDragStart() < 4) {
        setParamValue("sid", paramValue("sid") > 0.5f ? 0.0f : 1.0f);
    } else if (m_drag.kind == HitKind::UserWave && e.getDistanceFromDragStart() < 4) {
        setParamValue("userwave", paramValue("userwave") > 0.5f ? 0.0f : 1.0f);
    } else if (m_drag.kind == HitKind::Quality && e.getDistanceFromDragStart() < 4) {
        const int pos = TB303Processor::quality();
        const int next = (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 3 : 1)) % 4;
        TB303Processor::setQuality(next);
    } else if (m_drag.kind == HitKind::SubSync && e.getDistanceFromDragStart() < 4) {
        const int pos = paramValue("subsync") > 0.5f ? (paramValue("softsync") > 0.5f ? 1 : 2) : 0;
        const int next = (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 2 : 1)) % 3; // OFF -> SOFT -> HARD
        setParamValue("subsync", next > 0 ? 1.0f : 0.0f);
        setParamValue("softsync", next == 1 ? 1.0f : 0.0f);
    }

	m_drag = {};
	repaint();
}

void HardwareView::mouseDoubleClick(const juce::MouseEvent &e)
{
	const Hit h = hitTest(e.position);
	if (h.kind == HitKind::Knob)
		if (auto *p = m_proc.params().getParameter(m_knobs[size_t(h.index)].param))
			p->setValueNotifyingHost(p->getDefaultValue());
	if (h.kind == HitKind::Trimmer || h.kind == HitKind::TrimSlider)
		resetTrim(h.index);
}

void HardwareView::mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
	const Hit h = hitTest(e.position);
	if (h.kind == HitKind::Knob) {
		const char *id = m_knobs[size_t(h.index)].param;
		setParamValue(id, paramValue(id) + w.deltaY * (e.mods.isShiftDown() ? 0.02f : 0.08f));
	} else if (h.kind == HitKind::Switch) {
		const auto &s = m_switches[size_t(h.index)];
		const int n = int(s.detentsDeg.size());
		const int pos = juce::roundToInt(paramValue(s.param) * (n - 1)) + (w.deltaY > 0 ? 1 : -1);
		setParamValue(s.param, float(juce::jlimit(0, n - 1, pos)) / float(n - 1));
	} else if (h.kind == HitKind::Trimmer || h.kind == HitKind::TrimRow || h.kind == HitKind::TrimSlider) {
		nudgeTrim(h.index, w.deltaY * (e.mods.isShiftDown() ? 0.001f : 0.01f));
	}
}

namespace {
// Computer keyboard -> panel key index (the order keys were added in the constructor).
int keyIndexForChar(juce::juce_wchar c)
{
	switch (juce::CharacterFunctions::toLowerCase(c)) {
	case 'a': return 0;   // C
	case 'w': return 1;   // C#
	case 's': return 2;   // D
	case 'e': return 3;   // D#
	case 'd': return 4;   // E
	case 'f': return 5;   // F
	case 't': return 6;   // F#
	case 'g': return 7;   // G
	case 'y': return 8;   // G#
	case 'h': return 9;   // A
	case 'u': return 10;  // A#
	case 'j': return 11;  // B
	case 'k': return 12;  // C'
	case 'z': return 13;  // DOWN
	case 'x': return 14;  // UP
	case 'c': return 15;  // ACCENT
	case 'v': return 16;  // SLIDE
	case 'i': return 17;  // FUNCTION
	case 'q': return 18;  // PITCH MODE
	case 'r': return 19;  // TIME MODE
	case ',': return 21;  // BACK
	default: return -1;
	}
}
} // namespace

bool HardwareView::keyPressed(const juce::KeyPress &k)
{
	if (m_ctlEditing) { // typing the "controlled by" line: every key is text until Enter or Escape
		if (k == juce::KeyPress::returnKey) {
			commitControlText();
		} else if (k == juce::KeyPress::escapeKey) {
			m_ctlEditing = false;
			releaseTextFocus();
			repaint();
		} else if (k == juce::KeyPress::backspaceKey) {
			m_ctlFresh = false;
			m_ctlBuffer = m_ctlBuffer.dropLastCharacters(1);
			repaint();
		} else {
			const auto ch = juce::CharacterFunctions::toUpperCase(k.getTextCharacter());
			if (ch >= 32 && ch < 127 && !k.getModifiers().isCommandDown() && !k.getModifiers().isCtrlDown() && (m_ctlFresh || m_ctlBuffer.length() < 12)) {
				if (m_ctlFresh)
					m_ctlBuffer.clear(); // typing over the old name
				m_ctlFresh = false;
				m_ctlBuffer += juce::String::charToString(ch);
				repaint();
			}
		}
		return true;
	}
	if (!juce::JUCEApplicationBase::isStandaloneApp())
		return false; // in a DAW: not ours, so the DAW's computer MIDI keyboard and shortcuts keep working
	const auto c = lemus::panel::usKey(k);
	switch (lemus::panel::commonKey(k)) {
	case lemus::panel::Common::Help:
		m_showHelp = !m_showHelp;
		m_helpPage = 0;
		repaint();
		return true;
	case lemus::panel::Common::Escape:
		m_showHelp = false;
		m_helpPage = 0;
		m_held.releaseAll(true);
		repaint();
		return true;
	case lemus::panel::Common::None:
		break;
	}
	if (m_service) {
		// Up/down pick a trimmer or the part, left/right turn it (shift: a tenth as far).
		const int code = k.getKeyCode();
		if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey) {
			setServiceTrim((m_trim + (code == juce::KeyPress::upKey ? kPart : 1)) % (kPart + 1));
			return true;
		}
		if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey) {
			nudgeTrim(m_trim, (code == juce::KeyPress::rightKey ? 1.0f : -1.0f) * (k.getModifiers().isShiftDown() ? 0.0002f : 0.002f));
			return true;
		}
	}
	if (c >= '1' && c <= '7') {
		setParamValue(TB303Processor::kTrackId, float(c - '1') / 6.0f);
		return true;
	}
	for (int f = 0; f < 4; ++f)
		if (k.getKeyCode() == juce::KeyPress::F1Key + f) {
			setParamValue(TB303Processor::kModeId, float(f) / 3.0f);
			return true;
		}
	int idx = keyIndexForChar(c);
	if (lemus::panel::isClear(k))
		idx = 20; // PATTERN CLEAR
	else if (k.getKeyCode() == juce::KeyPress::returnKey)
		idx = 22; // TAP
	else if (lemus::panel::spaceIsOurs(k))
		idx = 23; // RUN/STOP
	if (idx < 0)
		return false;
	m_held.keyDown(k.getKeyCode(), idx);
	return true;
}

bool HardwareView::keyStateChanged(bool)
{
	return m_held.keysChanged();
}

void HardwareView::focusLost(FocusChangeType)
{
	if (m_ctlEditing) // the keys went elsewhere (the host, another window): keep what was typed and close the line, so the next click starts clean
		commitControlText();
	m_held.focusLost();
}
