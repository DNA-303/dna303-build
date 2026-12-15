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
inline bool gel = false; // COTTON CANDY: mylar top, baby-blue gel plate and knobs, glitter keys, angels (GelArt.h)
inline bool darkBands = false; // light skin with black bands/label boxes (white text on them)
inline bool japanese = false; // the NIHON skin: Japanese lettering (Japanese.h)
inline bool invertArt = false; // ... and its panel is light, so the white-on-clear artwork is drawn black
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

inline bool onSubpanel(const panel::Element &e) { return 0.5f * (e.y0 + e.y1) > kSubpanelTopMm; }

inline uint32_t elementColour(const panel::Element &e)
{
	using panel::PType;
	const uint32_t c = e.colour;
	if (onSubpanel(e) && e.type != PType::Case && e.type != PType::Region) {
		// On the grey plate the printed key field is the plate itself, the bands go fully
		// black and the print is plain black or white.
		if (c == panel::c_key_white) return kSubpanel;
		if (darkPlate && c == panel::c_print_black) // bands stay black; black print becomes the light ink
			return (e.type == PType::Fill || e.type == PType::LabelBox) ? 0xff000000u : kPlateInk;
		if (c == panel::c_print_black) return 0xff000000;
		if (c == panel::c_print_white) return 0xffffffff;
		if (c == panel::c_print_orange) return kOrange;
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
		if (c == panel::c_print_orange) return kOrange;
		return (printBlack || printWhite) ? kText : c;
	default:
		return c;
	}
}

// A label box's own text: white on its band, as it was.
inline uint32_t textColour(const panel::Element &e)
{
	if (onSubpanel(e)) {
		if (e.textColour == panel::c_print_black) return darkPlate ? kPlateInk : 0xff000000;
		if (e.textColour == panel::c_print_white) return 0xffffffff;
		return e.textColour;
	}
	if (darkBands && e.type == panel::PType::LabelBox && e.textColour == panel::c_print_white) return 0xffffffff;
	return e.textColour == panel::c_print_white || e.textColour == panel::c_print_black ? kText : e.textColour;
}

} // namespace skin
