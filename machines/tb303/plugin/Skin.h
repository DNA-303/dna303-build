#pragma once

// Black skin: the panel's layout is unchanged, only the colours are. Everything the view draws goes
// through col(); elements (PanelData.h) pick theirs here by role, because the panel's one "print black"
// is both text and filled bands, and they can't both turn white.
#include "PanelData.h"
#include <cstdint>

namespace skin {

inline uint32_t kCase = 0xff000000;      // top case
inline uint32_t kRim = 0xff000000;       // step between them
inline uint32_t kSeamDark = 0xff3a3a3a;  // thin dark-grey rule between the tone strip and the panel
inline uint32_t kSeamHilite = 0xff000000;
inline uint32_t kText = 0xffffffff;      // legends
inline uint32_t kLine = 0xffffffff;      // keylines and outlines
inline uint32_t kBand = 0xff000000;      // bands and label boxes (were black print)
inline uint32_t kKeyArea = 0xffb0b0b0;   // printed white-key areas
inline uint32_t kWellHi = 0xff000000;    // knob wells disappear on the black panel
inline uint32_t kWellLo = 0xff000000;
inline uint32_t kOrange = 0xfffc8c18;    // orange legends

// Stealth controls: black knobs and black key caps on the black panel, so their silhouettes read
// only from the faint edge light and the white pointer.
inline uint32_t kKnobFace = 0xff0d0d0d; // white in the light skin
constexpr uint32_t kKnobFaceHi = 0xff222222;
constexpr uint32_t kKnobFaceLo = 0xff050505;
constexpr uint32_t kKnobKnurlHi = 0xff242424;
constexpr uint32_t kKnobKnurlLo = 0xff000000;
inline uint32_t kKeyCapFace = 0xff0c0c0c;
inline uint32_t kKeyCapFaceLo = 0xff050505;
constexpr uint32_t kKeyCapEdge = 0xff2a2a2a;
constexpr uint32_t kKeyCapShadow = 0xff000000;

// The keyboard / sequencer plate is a flat grey, with black print and black keys.
inline uint32_t kSubpanel = 0xffb0b0b0;
inline bool darkPlate = false; // an alternative dark skin: the keyboard plate is dark, its print and buttons light
inline uint32_t kPlateEdge = 0xff686868;
constexpr float kSubpanelTopMm = 70.0f;
// The restyle is flat and posterised: no satin sheen or paint grain on the surfaces.
constexpr bool kFlat = true;
// The inverted skin: a white panel with black print and outlines, black knobs, and every orange
// legend and knob dot in its inverse, blue. The colours above are variables for that; the plate
// under the keys keeps its grey and black print in both skins.
inline bool inverted = false;  // an alternative skin is on
inline uint32_t kPlateInk = 0xffffffff; // print on a dark keyboard plate
inline bool acid = false; // ACID: a dark green top and a black keyboard plate with neon keys
inline bool waldo = false; // WHERE'S WALDO?: a crowd of acid-house smileys on the face, a comic-book plate (WaldoArt.h)
inline bool real = false;   // DNA REAL: DNA BLACK with photographic knobs, LEDs, switch caps and a grained silver plate (RealArt.h)
inline bool ghibli = false; // LHASA: a painted sky with little Lhasa Apsos, a terracotta plate (GhibliArt.h)
inline bool mc202 = false; // MC-202: grey face and plate, white print on both, white and black keys, pale-blue buttons
inline bool gel = false; // COTTON CANDY: mylar top, baby-blue gel plate and knobs, glitter keys, angels (GelArt.h)
inline bool darkBands = false; // light skin with black bands/label boxes (white text on them)
inline bool japanese = false; // the NIHON skin: Japanese lettering (Japanese.h)
inline bool invertArt = false;
// MONO 79 (1) and POLY 82 (2): knob dots and section marks coloured by what they do, as the synths of those years printed them:
// role 0 the oscillator, 1 the filter, 2 the amp and envelopes, 3 modulation and effects. 0: one accent colour for all.
inline int variety = 0;
inline bool monoKnobs = false;
inline bool junoKnobs = false; // POLY 82: the user's dark knobs, their lines coloured by role
inline bool tr808 = false; // 808: orange caps, a silver big dial, black selectors, step keys in red / orange / yellow / white runs (Tr808Art.h)
inline bool pop = false; // POP SHOP: flat poster colours, everything outlined in black, no gloss or shadow
inline bool silver = false; // SILVERBOX: silver caps, whiter key fields, no dark rings round the knobs // MONO 79: the photographic knobs (Mono79Knobs.h)
inline uint32_t roleColour(int role, bool onKnob = false)
{
	static const uint32_t mono79[4] = {0xffd9a233, 0xffe8692c, 0xfff3ead6, 0xff8fb9cc}; // mustard, orange, cream, sky
	static const uint32_t mono79Knob[4] = {0xffc4850f, 0xffe0561e, 0xff8e2414, 0xff2f74a8}; // deeper, to read on its silver knobs
	if (variety == 1 && onKnob)
		return mono79Knob[role & 3];
	static const uint32_t poly82[4] = {0xfff2c21a, 0xffef7a1e, 0xffeeeae0, 0xff3c8fe6}; // the Juno-6: yellow, orange, white, blue
	return (variety == 1 ? mono79 : poly82)[role & 3];
}
inline int headerRole(const char *id) // the panel's small orange section names
{
	const juce::String s(id);
	if (!s.startsWith("mod_header_")) return -1;
	return s.endsWith("osc") ? 0 : s.endsWith("vcf") ? 1 : (s.endsWith("env") || s.endsWith("amp") || s.endsWith("atk")) ? 2 : 3;
} // ... and its panel is light, so the white-on-clear artwork is drawn black
inline void apply(bool alt, uint32_t panel = 0xff000000, uint32_t ink = 0xffffffff, uint32_t accent = 0xfffc8c18, uint32_t plate = 0xffb0b0b0, uint32_t band = 0)
{
	inverted = alt;
	if (!alt) { panel = 0xff000000; ink = 0xffffffff; accent = 0xfffc8c18; }
	const float lum = 0.3f * ((panel >> 16) & 255) + 0.59f * ((panel >> 8) & 255) + 0.11f * (panel & 255);
	invertArt = alt && lum > 128.0f;
	kCase = kRim = kSeamHilite = kBand = kWellHi = kWellLo = panel;
	if (alt && band != 0) kBand = band;
	darkBands = alt && band != 0;
	kText = kLine = ink;
	kSeamDark = invertArt ? 0xff000000 : 0xff3a3a3a;
	kPlateInk = 0xfff3e9ec;
	darkPlate = false; // the keyboard plate is light in every skin (its own tint), black print, black keys
	kSubpanel = alt ? plate : 0xffb0b0b0;
	kKeyCapFace = 0xff0c0c0c; kKeyCapFaceLo = 0xff050505; kPlateEdge = 0xff686868;
	kKeyArea = kSubpanel;
	kKnobFace = invertArt ? 0xfffbfbfd : 0xff0d0d0d;
	kOrange = accent;
}

// MC-202: the five boxed areas round PATTERN CLEAR, RUN/STOP, FUNCTION, BACK and WRITE/NEXT / TAP are a light grey, with dark print.
struct LightBox { float x0, y0, x1, y1; };
inline constexpr LightBox kLightBoxes[5] = {{6.46f, 75.27f, 35.14f, 97.15f}, {6.46f, 97.99f, 35.14f, 131.95f}, {36.11f, 97.99f, 64.88f, 131.95f},
                                            {264.64f, 75.27f, 293.28f, 97.05f}, {264.64f, 97.94f, 293.28f, 131.94f}};
constexpr uint32_t kLightBoxFill = 0xffc4c8ca;
inline bool inLightBox(const panel::Element &e)
{
	const float cx = 0.5f * (e.x0 + e.x1), cy = 0.5f * (e.y0 + e.y1);
	for (const auto &b : kLightBoxes)
		if (cx >= b.x0 && cx <= b.x1 && cy >= b.y0 && cy <= b.y1)
			return true;
	return false;
}
// MC-202: the black bands round the top of the keys (the note names, round the corner, through DOWN / UP / ACCENT / SLIDE) and the PITCH MODE block.
inline bool inBlackBand(const panel::Element &e)
{
	const float cx = 0.5f * (e.x0 + e.x1), cy = 0.5f * (e.y0 + e.y1);
	return (cx >= 36.2f && cx <= 201.0f && cy >= 75.2f && cy <= 79.5f) || (cx >= 36.2f && cx <= 65.0f && cy >= 75.2f && cy <= 97.3f) ||
	       (cx >= 197.8f && cx <= 263.7f && cy >= 90.9f && cy <= 97.3f) || (cx >= 197.8f && cx <= 201.0f && cy >= 75.2f && cy <= 97.3f);
}
inline bool onSubpanel(const panel::Element &e) { return 0.5f * (e.y0 + e.y1) > kSubpanelTopMm; }

inline uint32_t elementColour(const panel::Element &e)
{
	using panel::PType;
	const uint32_t c = e.colour;
	if (onSubpanel(e) && e.type != PType::Case && e.type != PType::Region) {
		// On the grey plate the printed key field is the plate itself, the bands go fully
		// black and the print is plain black or white.
		if (c == panel::c_key_white && silver) return 0xfff6f4ef; // SILVERBOX: the key fields a shade whiter than the plate
		if (c == panel::c_key_white && tr808) return 0xffc6c7c3; // 808: the lighter grey key strips
		if (c == panel::c_key_white && pop) return 0xfff4f3ee; // POP SHOP: a white keybed on the yellow plate
		if (c == panel::c_key_white) return waldo ? 0xffe9dfc2 : acid ? 0xfff1f5ee : mc202 ? 0xfff4f6f7 : kSubpanel; // WALDO: a white keyboard on the dark plate
		if (mc202 && c == panel::c_print_black && e.type == PType::LabelBox && !inLightBox(e)) return 0xff56585b; // MC-202: label tags are a darker tone of the plate, not black
		if (mc202 && c == panel::c_print_black && inLightBox(e)) // dark print on the light boxes
			return (e.type == PType::Fill || e.type == PType::LabelBox) ? 0xff000000u : 0xff1e1e20u;
		if (darkPlate && c == panel::c_print_black) // bands stay black; black print becomes the light ink
			return (e.type == PType::Fill || e.type == PType::LabelBox) ? 0xff000000u : kPlateInk;
		if (c == panel::c_print_black && silver && e.type == PType::LabelBox && e.y0 > 126.0f) return 0xff2d3850; // SILVERBOX: the small boxes on the bright plate read darker than the bands, so they are a shade bluer to look the same
		if (c == panel::c_print_black && silver && (e.type == PType::Fill || e.type == PType::LabelBox)) return 0xff232b3a; // SILVERBOX: the bands round the keys, a dark blue slate (sampled from the unit)
		if (c == panel::c_print_black) return 0xff000000;
		if (c == panel::c_print_white) return mc202 && e.type != PType::LabelBox && e.type != PType::Fill && !inBlackBand(e) && !(e.y0 > 79.5f && e.y1 < 104.5f && e.x0 > 76.0f && e.x1 < 170.0f) ? 0xff1e1e20u : 0xffffffffu; // MC-202: print on the light plate is dark
		if (c == panel::c_print_orange) return mc202 ? (e.y0 > 118.5f && e.y1 < 126.5f && e.x0 > 52.0f && e.x1 < 199.0f ? 0xffffffffu : 0xff3c3e41u) : kOrange; // MC-202: white on the black PATTERN band
		return c;
	}
	const bool printBlack = c == panel::c_print_black, printWhite = c == panel::c_print_white;
	switch (e.type) {
        case PType::Case:
        case PType::Region:
            if (c == panel::c_subpanel_silver) return kSubpanel;
            if (c == panel::c_case_front_rim) return kRim;
            if (c == panel::c_case_silver) return kCase;
            return c;
	case PType::Fill:
		return c == panel::c_key_white ? kKeyArea : (printBlack ? kBand : c);
	case PType::LabelBox:
		return printBlack ? kBand : c;
	case PType::Line:
		if (c == panel::c_seam_dark) return kSeamDark;
		return (printBlack || printWhite) ? kLine : c;
	case PType::Outline:
	case PType::OutlineBox:
		return printBlack ? kLine : c;
	case PType::Text:
	case PType::Symbol:
	case PType::Logo:
		if (c == panel::c_print_orange && variety != 0 && headerRole(e.id) >= 0) return roleColour(headerRole(e.id));
		if (c == panel::c_print_orange) return mc202 ? 0xffe8941cu : kOrange; // MC-202: the small labels are orange
		if (waldo && (printBlack || printWhite) && e.type == PType::Text) return 0xffff5a4cu; // WALDO: the panel's labels in bright red
		return (printBlack || printWhite) ? kText : c;
	default:
		return c;
	}
}

// A label box's own text: white on its band, as it was.
inline uint32_t textColour(const panel::Element &e)
{
	if (onSubpanel(e)) {
		if (e.textColour == panel::c_print_black) return mc202 && inLightBox(e) ? 0xff1e1e20u : darkPlate ? kPlateInk : 0xff000000;
		if (e.textColour == panel::c_print_white) return 0xffffffff;
		return e.textColour;
	}
	if (darkBands && e.type == panel::PType::LabelBox && e.textColour == panel::c_print_white) return (variety == 2 || pop || tr808) ? 0xff141414u : 0xffffffffu; // (808: black on its cream tabs) // POLY 82: black on its white boxes
	return e.textColour == panel::c_print_white || e.textColour == panel::c_print_black ? kText : e.textColour;
}

} // namespace skin
