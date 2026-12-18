// A small 1-bit "display" look for the TB-303's two bars: black backing, white pixel letters,
// outlined boxes, dotted rules. The letters are drawn from the table below (a 5x7 bitmap font made
// for this project), so there is no font file to bundle or license. Header only, like
// host/PanelFrame.h: the host's editor and a machine's own editor both include it.
//
// Everything is drawn in whole "units" (a unit is `unit` screen pixels, 2 for the bars), so the
// edges stay crisp. Text is upper case only; anything the table doesn't have draws as "?".
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdint>

namespace lemus::pixel {

// The skins. One choice for every plugin window, kept in a small file in the user's settings; the
// MENU's SKINS list sets it, and the panel and drawer follow it as they repaint. "black" is the
// background, "white" the print and "warn" the accent in every skin.
struct SkinDef {
	const char *name;
	uint32_t panel, ink, accent, plate;
	bool jp = false; // Japanese lettering (the NIHON skin)
	uint32_t band = 0; // 0: the bands and label boxes take the panel colour; else their own (dark) colour
	// plate: the keyboard / sequencer half (black print and keys on it)
};
inline constexpr SkinDef kSkins[] = {
    {"DNA BLACK", 0xff000000, 0xffffffff, 0xffff8c1a, 0xffb0b0b0}, // the original: black, white print, orange
    // The others are built from one hue each: the panel a very dark shade of it, the print a pale tint
    // of it (never pure white), the accent opposite or next to it on the colour wheel, and a light plate.
    {"GRAPHITE", 0xff2a2826, 0xfff1ece4, 0xfff08a24, 0xffdcd9d3},  // warm charcoal, ivory print, orange, off-white plate
    {"MIDNIGHT", 0xff0c1426, 0xffdde7f6, 0xfff2b441, 0xffb9c4d9},  // deep blue, icy print, amber, pale steel plate
    {"BONE", 0xff0a0807, 0xffe9dfc8, 0xffff6a2b, 0xffd9ceb4},      // near-black, cream print, vermilion, bone plate
    {"COBALT", 0xff070d1c, 0xffe6eefc, 0xff4a90ff, 0xffadbbd1},    // blue-black, cool white print, cobalt, blue-grey plate
    {"ACID", 0xff000000, 0xffe4f2e0, 0xff7dff2e, 0xff2f3033},      // pure black top, pale green-white print, neon green, grey plate round a white keybed
    {"COTTON CANDY", 0xffd2a2b4, 0xff24222a, 0xff9e1226, 0xff6f9ccb, false, 0xff1f1c22}, // dusty rose panel, near-black print, bow red accent, baby-blue gel plate, black bands
    {"NIHON", 0xff0b0908, 0xfff4ede0, 0xfff0482a, 0xffe6dcc6, true}, // sumi-ink black, washi-white print, vermilion accents, washi plate; Japanese lettering
    {"WHERE'S WALDO?", 0xff16224f, 0xffeaf1ff, 0xffffb02e, 0xff1b2550, false, 0xff0d1330}, // a blue night, pale print, lamp-amber accents, a grey plate
    {"FAUXNET", 0xffd9dadc, 0xff26344a, 0xffc4492a, 0xfffcfbf6, false, 0xff26344a}, // light grey bar, deep slate print, terracotta-red accent, terracotta plate (blue's opposite)
    {"DNA REAL", 0xff000000, 0xffffffff, 0xffff8c1a, 0xffa3a4a7}, // DNA BLACK with photographic knobs, LEDs and switch caps, a grained silver plate (RealArt.h)
    {"MC-202", 0xff757779, 0xffffffff, 0xff8fc1ea, 0xffc4c8ca, false, 0xff3f4144}, // a mid-grey micro-composer: grey face and plate, white print, amber slider stripes, dark heading bands, pale-blue buttons
    {"MONO 79", 0xff1b1715, 0xfff3ead6, 0xffd9a233, 0xffe9e1cd}, // an invented late-seventies mono synth: warm black-brown, cream print and rules, mustard, silver knobs, ivory plate
    {"POLY 82", 0xff0c0c0d, 0xfff6f1e7, 0xffff7a59, 0xffd5dad9, false, 0xffefebe2}, // an invented early-eighties poly: black face, white number boxes, coral legends, pale grey-green plate
    {"SILVERBOX", 0xff232b3a, 0xffeceae4, 0xffd2512a, 0xffeeebe4, false, 0xff232b3a}, // the silver case: brushed aluminium, black print and bands, orange numbers, photo knobs
    {"PLEXI", 0xff07160f, 0xffeef5ef, 0xffff8c1a, 0xffa3a4a7}, // a clear plexiglass lid over a 303-style board (PlexiArt.h), DNA REAL's knobs and plate
    {"POP SHOP", 0xff3ea354, 0xff141414, 0xffee7364, 0xfff6dc45, false, 0xffee7364}, // flat print-shop poster: green bars (the face is cobalt, set in HardwareView), black keylines, coral bands, yellow plate, yellow / pink knobs
    {"808", 0xff161616, 0xffece8dc, 0xfff06a26, 0xffa9aaa7, false, 0xffe9e2c6}, // an early-eighties rhythm machine: charcoal face, cream print, orange legends, cream tabs, grey lower plate, red-orange-yellow-white keys
};
inline constexpr int kSkinCount = int(sizeof(kSkins) / sizeof(kSkins[0]));

inline juce::File skinFile()
{
	return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
	    .getChildFile("Lemus").getChildFile("dna303-skin.txt");
}
inline int &skinIndexRef()
{
	static int index = [] {
		const auto f = skinFile();
		if (!f.existsAsFile())
			return 0;
		const auto t = f.loadFileAsString().trim();
		return t.containsOnly("0123456789") && t.getIntValue() < kSkinCount ? t.getIntValue() : 0;
	}();
	return index;
}
inline int skinIndex() { return skinIndexRef(); }
// INVERT ALL SKINS: one switch in the MENU's SKINS list swaps every skin's panel and print colours
// (a dark skin becomes light, a light one dark). The painted LHASA scene keeps its own colours.
inline bool &flipRef()
{
	static bool on = [] {
		const auto f = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Lemus").getChildFile("dna303-skin-flip.txt");
		return f.existsAsFile() && f.loadFileAsString().trim() == "1";
	}();
	return on;
}
inline bool flipped() { return flipRef() && skinIndexRef() != 9 && skinIndexRef() != 8; } // LHASA and WALDO are picture skins, so they stay as drawn
inline bool inverted() { return skinIndexRef() != 0 || flipped(); } // any skin but the original, or the original flipped
inline uint32_t skinPanel(const SkinDef &d) { return flipped() ? d.ink : d.panel; }
inline uint32_t skinInk(const SkinDef &d) { return flipped() ? d.panel : d.ink; }

inline juce::Colour skinHover(const SkinDef &d)
{
	return juce::Colour(skinPanel(d)).interpolatedWith(juce::Colour(skinInk(d)), 0.14f);
}
inline const SkinDef &savedSkin() { return kSkins[skinIndexRef()]; }
inline juce::Colour black{skinPanel(savedSkin())};
inline juce::Colour white{skinInk(savedSkin())};
inline juce::Colour grey{0xff8c8c8c};
inline juce::Colour hover{skinIndex() == 0 && !flipped() ? juce::Colour(0xff2a2a2a) : skinHover(savedSkin())};
inline juce::Colour warn{savedSkin().accent};
inline juce::Colour plate{savedSkin().plate};

inline void applySkin(int i)
{
	const auto &d = kSkins[i];
	black = juce::Colour(skinPanel(d));
	white = juce::Colour(skinInk(d));
	warn = juce::Colour(d.accent);
	plate = juce::Colour(d.plate);
	hover = i == 0 && !flipped() ? juce::Colour(0xff2a2a2a) : skinHover(d);
}
// Picks a skin and remembers it. Interface thread only.
inline void setSkin(int i)
{
	i = i < 0 ? 0 : i >= kSkinCount ? kSkinCount - 1 : i;
	skinIndexRef() = i;
	applySkin(i);
	const auto f = skinFile();
	f.getParentDirectory().createDirectory();
	f.replaceWithText(juce::String(i));
}

// Turns INVERT ALL SKINS on or off and remembers it. Interface thread only.
inline void setFlip(bool on)
{
	flipRef() = on;
	applySkin(skinIndexRef());
	const auto f = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Lemus").getChildFile("dna303-skin-flip.txt");
	f.getParentDirectory().createDirectory();
	f.replaceWithText(on ? "1" : "0");
}

namespace detail {

struct Glyph {
	juce::juce_wchar c;
	uint8_t r[7];
};

// 5 columns wide, 7 rows tall; bit 4 is the left-most column.
inline const Glyph *table(int &count)
{
	static const Glyph t[] = {
	    {'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}}, {'B', {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}},
	    {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}}, {'D', {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E}},
	    {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}}, {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
	    {'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}}, {'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
	    {'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}}, {'J', {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}},
	    {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}}, {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
	    {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}}, {'N', {0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11}},
	    {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}}, {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
	    {'Q', {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}}, {'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
	    {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}}, {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
	    {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}}, {'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
	    {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A}}, {'X', {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}},
	    {'Y', {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}}, {'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
	    {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}}, {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
	    {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}}, {'3', {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}},
	    {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}}, {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
	    {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}}, {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
	    {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}}, {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
	    {' ', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}}, {'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}},
	    {':', {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}}, {'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}},
	    {'?', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04}}, {'!', {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04}},
	    {',', {0x00, 0x00, 0x00, 0x00, 0x0C, 0x04, 0x08}}, {'\'', {0x0C, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00}},
	    {'"', {0x0A, 0x0A, 0x00, 0x00, 0x00, 0x00, 0x00}}, {'(', {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}},
	    {')', {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08}}, {'/', {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10}},
	    {'\\', {0x10, 0x10, 0x08, 0x04, 0x02, 0x01, 0x01}}, {'+', {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}},
	    {'=', {0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00}}, {'%', {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03}},
	    {'&', {0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D}}, {'#', {0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A}},
	    {'*', {0x00, 0x04, 0x15, 0x0E, 0x15, 0x04, 0x00}}, {'_', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F}},
	    {';', {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x04, 0x08}}, {'<', {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02}},
	    {'>', {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08}}, {'^', {0x04, 0x0E, 0x15, 0x04, 0x04, 0x04, 0x04}},
	    {'{', {0x04, 0x04, 0x04, 0x04, 0x15, 0x0E, 0x04}}, {'|', {0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
	    {'[', {0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E}}, {']', {0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E}},
	    {'~', {0x00, 0x00, 0x0D, 0x12, 0x00, 0x00, 0x00}},
	};
	count = int(sizeof(t) / sizeof(t[0]));
	return t;
}

// Upper case, with the few non-ASCII marks the bars' wording uses mapped onto glyphs of the table:
// the four arrows (< > ^ and { for down) and the middle dot (a bar).
inline juce::juce_wchar normalise(juce::juce_wchar c)
{
	switch (c) {
	case 0x2190: return '<';
	case 0x2192: return '>';
	case 0x2191: return '^';
	case 0x2193: return '{';
	case 0x00B7: return '|';
	case 0x2013:
	case 0x2014: return '-';
	case 0x2026: return '.';
	case 0x00A0: return ' ';
	default: break;
	}
	return juce::CharacterFunctions::toUpperCase(c);
}

inline const uint8_t *rowsFor(juce::juce_wchar c)
{
	int n = 0;
	const auto *t = table(n);
	const auto want = normalise(c);
	const uint8_t *unknown = nullptr;
	for (int i = 0; i < n; ++i) {
		if (t[i].c == want)
			return t[i].r;
		if (t[i].c == '?')
			unknown = t[i].r;
	}
	return unknown;
}

} // namespace detail

// A letter's advance: 6 units regular (5 wide + 1 gap), 7 bold (the strokes doubled in width).
inline int advance(bool bold) { return bold ? 7 : 6; }

inline int textWidth(const juce::String &s, int unit, bool bold)
{
	return s.isEmpty() ? 0 : (s.length() * advance(bold) - 1) * unit;
}

// `s`, or as much of it as fits `width` with two dots after it: for names that must all be the same size.
inline juce::String cutToFit(const juce::String &s, int width, int unit, bool bold)
{
	if (textWidth(s, unit, bold) <= width)
		return s;
	auto t = s;
	while (t.isNotEmpty() && textWidth(t + "..", unit, bold) > width)
		t = t.dropLastCharacters(1);
	return t.trimEnd() + "..";
}

// Draws `s` with its top-left at (x, y).
inline void drawText(juce::Graphics &g, const juce::String &s, int x, int y, int unit, bool bold, juce::Colour c)
{
	juce::RectangleList<int> rects;
	const int width = bold ? 6 : 5;
	int cx = x;
	for (auto ch : s) {
		if (const auto *rows = detail::rowsFor(ch)) {
			for (int r = 0; r < 7; ++r) {
				unsigned v = rows[r];
				if (bold)
					v = (v << 1) | v;
				int k = 0;
				while (k < width) {
					if (v & (1u << (width - 1 - k))) {
						const int start = k;
						while (k < width && (v & (1u << (width - 1 - k))))
							++k;
						rects.addWithoutMerging(juce::Rectangle<int>(cx + start * unit, y + r * unit, (k - start) * unit, unit));
					} else {
						++k;
					}
				}
			}
		}
		cx += advance(bold) * unit;
	}
	g.setColour(c);
	g.fillRectList(rects);
}

// Draws `s` in `area`, vertically centred: at `maxUnit`, or the largest smaller unit that fits, and
// clipped to the area if even one pixel per unit doesn't.
inline void drawFit(juce::Graphics &g, const juce::String &s, juce::Rectangle<int> area, int maxUnit, bool bold, juce::Colour c,
                    bool centre = false)
{
	int unit = maxUnit;
	while (unit > 1 && textWidth(s, unit, bold) > area.getWidth())
		--unit;
	juce::Graphics::ScopedSaveState state(g);
	g.reduceClipRegion(area);
	const int w = textWidth(s, unit, bold);
	const int x = centre ? area.getX() + (area.getWidth() - w) / 2 : area.getX();
	drawText(g, s, x, area.getY() + (area.getHeight() - 7 * unit) / 2, unit, bold, c);
}

// A box with a `unit`-thick outline.
inline void drawBox(juce::Graphics &g, juce::Rectangle<int> r, int unit, juce::Colour fill, juce::Colour line)
{
	g.setColour(line);
	g.fillRect(r);
	g.setColour(fill);
	g.fillRect(r.reduced(unit));
}

// A dotted rule: a dot every other unit.
inline void drawDots(juce::Graphics &g, int x, int y, int width, int unit, juce::Colour c)
{
	juce::RectangleList<int> rects;
	for (int xx = x; xx < x + width; xx += 2 * unit)
		rects.addWithoutMerging(juce::Rectangle<int>(xx, y, unit, unit));
	g.setColour(c);
	g.fillRectList(rects);
}

enum class Icon { Left, Right, Down, Save, Grid, Tick };

inline int iconWidth(Icon i)
{
	switch (i) {
	case Icon::Left:
	case Icon::Right: return 3;
	case Icon::Down: return 5;
	case Icon::Tick: return 5;
	default: return 7;
	}
}

inline int iconHeight(Icon i)
{
	switch (i) {
	case Icon::Left:
	case Icon::Right: return 5;
	case Icon::Down: return 3;
	case Icon::Tick: return 4;
	default: return 7;
	}
}

// An icon centred in `area`.
inline void drawIcon(juce::Graphics &g, Icon icon, juce::Rectangle<int> area, int unit, juce::Colour c)
{
	static const char *const left[] = {"..#", ".##", "###", ".##", "..#"};
	static const char *const right[] = {"#..", "##.", "###", "##.", "#.."};
	static const char *const down[] = {"#####", ".###.", "..#.."};
	static const char *const tick[] = {"....#", "...#.", "#.#..", ".#..."};
	static const char *const save[] = {"#######", "#.###.#", "#.###.#", "#######", "#.....#", "#.....#", "#######"};
	static const char *const grid[] = {"###.###", "#.#.#.#", "###.###", ".......", "###.###", "#.#.#.#", "###.###"};
	const char *const *rows = left;
	switch (icon) {
	case Icon::Left: rows = left; break;
	case Icon::Right: rows = right; break;
	case Icon::Down: rows = down; break;
	case Icon::Tick: rows = tick; break;
	case Icon::Save: rows = save; break;
	case Icon::Grid: rows = grid; break;
	}
	const int w = iconWidth(icon), h = iconHeight(icon);
	const int x0 = area.getX() + (area.getWidth() - w * unit) / 2, y0 = area.getY() + (area.getHeight() - h * unit) / 2;
	juce::RectangleList<int> rects;
	for (int r = 0; r < h; ++r)
		for (int k = 0; k < w; ++k)
			if (rows[r][k] == '#')
				rects.addWithoutMerging(juce::Rectangle<int>(x0 + k * unit, y0 + r * unit, unit, unit));
	g.setColour(c);
	g.fillRectList(rects);
}

} // namespace lemus::pixel
