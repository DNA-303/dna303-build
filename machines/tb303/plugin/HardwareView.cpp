#include "HardwareView.h"
#include "Fonts.h"
#include "PanelData.h"
#include "Skin.h"
#include "Japanese.h"
#include "BrandArt.h"
#include "../core/lfo_divisions.h"
#include "host/PixelUi.h"
#include "DnaMark.h"
#include "DnaArt.h"
#include "DrawerWave.h"
#include "Dna303Mark.h"
#include "GelArt.h"
#include "DnaLogo.h"

#include <cmath>
#include <functional>
#include <map>
#include <string_view>
#include <utility>

using tb303::Machine;
using namespace panel;

namespace {
constexpr float kPi = juce::MathConstants<float>::pi;
const lemus::panel::Mono kMono = [](float size, int weight) { return fonts::mono(size, fonts::Weight(weight)); };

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
static void drawKnobGloss(juce::Graphics &g, float cx, float cy, float r, float angle, float v, float width)
{
	const float centre = juce::degreesToRadians(52.0f) + angle * 0.45f;
	const float span = juce::degreesToRadians(34.0f);
	juce::Path arc;
	arc.addCentredArc(cx, cy, r * 0.86f, r * 0.86f, 0.0f, centre - span, centre + span, true);
	g.setColour(juce::Colour(skin::invertArt ? 0xff000000u : 0xffe6e6e6u).withAlpha((skin::invertArt ? 0.07f : 0.24f) + (skin::invertArt ? 0.10f : 0.26f) * juce::jlimit(0.0f, 1.0f, v)));
	g.strokePath(arc, juce::PathStrokeType(width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}


// The same picture with its colours inverted (alpha kept), for the inverted skin: white-on-clear
// artwork becomes black, the orange alien badge blue. Cached per source picture; UI thread only.
const juce::Image &skinned(const juce::Image &src)
{
	if (!skin::inverted || !src.isValid())
		return src;
	// Light skin: colours inverted (alpha kept). Dark skins: only the orange (the alien badge) is
	// re-coloured to the skin's accent, keeping its lightness: the complement of the accent (opposite on the colour wheel), so the badge
	// and the knob dots pair up.
	static std::map<std::pair<const void *, uint32_t>, juce::Image> cache;
	const auto key = std::make_pair(static_cast<const void *>(src.getPixelData().get()), skin::kOrange);
	auto it = cache.find(key);
	if (it != cache.end() && it->second.getWidth() == src.getWidth() && it->second.getHeight() == src.getHeight())
		return it->second;
	juce::Image out = src.convertedToFormat(juce::Image::ARGB).createCopy();
	const juce::Colour accent(skin::kOrange);
	float ah, as, ab;
	accent.getHSB(ah, as, ab);
	ah = std::fmod(ah + 0.5f, 1.0f);
	if (skin::japanese) // NIHON: a green badge against the vermilion dots
		ah = 0.36f;
	juce::Image::BitmapData bd(out, juce::Image::BitmapData::readWrite);
	for (int y = 0; y < bd.height; ++y)
		for (int x = 0; x < bd.width; ++x) {
			const auto c = bd.getPixelColour(x, y); // un-premultiplied
			if (skin::invertArt) {
				bd.setPixelColour(x, y, juce::Colour(juce::uint8(255 - c.getRed()), juce::uint8(255 - c.getGreen()),
				                                     juce::uint8(255 - c.getBlue()), c.getAlpha()));
			} else if (c.getSaturation() > 0.45f && c.getHue() > 0.03f && c.getHue() < 0.13f) {
				bd.setPixelColour(x, y, juce::Colour::fromHSV(ah, juce::jmax(as, 0.6f), c.getBrightness() * juce::jmax(ab, 0.9f), c.getFloatAlpha()));
			}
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

void drawSlideSlot(juce::Graphics &g, const juce::Rectangle<float> &slot)
{
	g.setColour(col(skin::kCase));
	g.fillRoundedRectangle(slot, 0.5f);
	g.setColour(col(skin::kText));
	g.drawRoundedRectangle(slot.reduced(0.35f), 0.4f, 0.25f);
}

void drawSlideHandle(juce::Graphics &g, const juce::Rectangle<float> &slot, int position, int count)
{
	const float x = slideDetentCentre(slot, position, count);
	const juce::Rectangle<float> handle(x - 0.5f * kSlideHandleW, slot.getY() + 0.25f,
	                                    kSlideHandleW, slot.getHeight() - 0.5f);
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
class TB303ModsPanel final : public juce::Component {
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
        juce::MemoryInputStream waveIn(drawer_wave::kPng, size_t(drawer_wave::kPngSize), false);
        const auto wave = juce::PNGImageFormat().decodeImage(waveIn);
        if (wave.isValid())
            m_wave = wave.convertedToFormat(juce::Image::ARGB);
    }

    void paint(juce::Graphics &g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        // Same surface as the front panel: black with white print, a dark seam at the top and
        // flat black controls with a white keyline. No blue-grey pop-up chrome.
        g.setColour(juce::Colour(skin::kCase));
        g.fillRect(bounds);
        if (skin::gel)
            gel::gelPlate(g, bounds, gel::babyBlue());
        g.setColour(juce::Colour(skin::kSeamDark));
        g.fillRect(0.0f, 0.0f, bounds.getWidth(), 2.0f);

        const float W = bounds.getWidth();
        // A very faint waveform texture from the grey rule under the alien's shoulders (y 150) down
        // to the bottom of the drawer, behind everything else.
        if (m_wave.isValid()) {
            g.setOpacity(skin::invertArt ? 0.05f : 0.10f);
            g.drawImage(skinned(m_wave), 0, 151, int(W), int(bounds.getHeight()) - 151, 0, 0, m_wave.getWidth(), m_wave.getHeight());
            g.setOpacity(1.0f);
        }
        // The helix mark in the top-left corner, then DNA in the same pixel letters as the preset
        // menu and the bottom bar (host/PixelUi.h).
        constexpr int kMark = 50, kMarkX = 14, kMarkY = 3, kTextX = kMarkX + kMark + 14;
        if (m_bust.isValid()) // the alien bust, at the right of the first row
            g.drawImage(skinned(m_bust), 1018, 61, 78, 88, 0, 0, m_bust.getWidth(), m_bust.getHeight());
        if (m_mark.isValid())
            g.drawImage(skinned(m_mark), kMarkX, kMarkY, kMark, kMark, 0, 0, m_mark.getWidth(), m_mark.getHeight());
        lemus::pixel::drawText(g, "DNA", kTextX, 8, 3, true, juce::Colour(skin::kText));
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 11.0f, juce::Font::plain)));
        g.setColour(juce::Colour(0xff9a9a9a));
        g.drawText(tr("EXTENDED VOICE CONTROLS"), kTextX + 1, 39, 420, 15, juce::Justification::centredLeft);

        drawButton(g, closeBounds(), "CLOSE", false, false);

        // Fine rules: one under the header, one under the option row, and vertical rules
        // between the control and modulation groups instead of relying on empty space.
        g.setColour(juce::Colour(skin::invertArt ? 0xffc4c4c4 : 0xff3f3f3f));
        g.fillRect(28.0f, 56.0f, W - 56.0f, 1.0f);
        g.fillRect(28.0f, 150.0f, W - 56.0f, 1.0f);
        g.fillRect(705.0f, 66.0f, 1.0f, 84.0f);
        g.fillRect(900.0f, 66.0f, 1.0f, 84.0f);

        drawChoice(g, 0, choiceBounds(0), "LFO MODE", {"FREE", "SYNC"});
        drawChoice(g, 1, choiceBounds(1), "LFO DESTINATION", {"VCF", "VCO", "VCA", "SUB"});
        drawChoice(g, 2, choiceBounds(2), "SUB OCTAVE", {"-2", "-1", "0", "+1", "+2"});
        drawChoice(g, 3, choiceBounds(3), "LFO 2 DESTINATION", {"VCF", "VCO", "VCA", "SUB"});
        drawChoice(g, 4, choiceBounds(4), "LFO 2 MODE", {"FREE", "SYNC"});
        drawToggle(g, toggleBounds(), "SUB SYNC", "subsync");

        drawSections(g);

        for (size_t i = 0; i < kDials.size(); ++i)
            drawDial(g, int(i));
        if (m_hoverDial >= 0) {
            const auto tip = dialTip(kDials[size_t(m_hoverDial)].id);
            if (tip.isNotEmpty())
                lemus::panel::drawTooltip(g, tip, {dialX(m_hoverDial), dialY(m_hoverDial) + 46.0f}, getLocalBounds().toFloat(), kMono);
        }
    }

    void mouseMove(const juce::MouseEvent &e) override
    {
        const int d = dialAt(e.position);
        if (d != m_hoverDial) {
            m_hoverDial = d;
            repaint();
        }
    }
    void mouseExit(const juce::MouseEvent &) override
    {
        if (m_hoverDial != -1) {
            m_hoverDial = -1;
            repaint();
        }
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        const auto p = e.position;
        if (closeBounds().contains(p)) {
            if (m_close) m_close();
            return;
        }
        if (toggleBounds().contains(p)) {
            toggle("subsync");
            repaint();
            return;
        }
        for (int i = 0; i < 5; ++i) {
            if (choiceBounds(i).contains(p)) {
                cycleChoice(i, e.mods.isRightButtonDown() || e.mods.isShiftDown() ? -1 : 1);
                repaint();
                return;
            }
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
        setValue(kDials[size_t(m_dragDial)].id, m_dragStartValue + delta);
        repaint();
    }

    void mouseUp(const juce::MouseEvent &) override
    {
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
    struct Dial { const char *id; const char *label; int row, col; };
    // Every small knob on the face (20) plus the hardware trimmers (7), on a 10-column grid that
    // follows the face's own grouping: row 0 OSC + VCF, row 1 LFO + ENV + AMP, row 2 TRIM.
    static constexpr std::array<Dial, 32> kDials {{
        {"subwavemorph", "SUB WAVE", 0, 0}, {"sublevel", "SUB LEVEL", 0, 1}, {"subfinetune", "SUB FINE", 0, 2},
        {"fmwavemorph", "FM WAVE", 0, 3}, {"keytrack", "KEY TRACK", 0, 4},
        {"filterfm", "FILTER FM", 0, 5}, {"feedback", "FEEDBACK", 0, 6}, {"overdrive", "OVERDRIVE", 0, 7},
        {"mutate", "MUTATE", 0, 8}, {"accentdecay", "ACCENT DECAY", 0, 9},
        {"lforate", "LFO RATE", 1, 0}, {"lfodepth", "LFO DEPTH", 1, 1},
        {"auxattack", "AUX ATTACK", 1, 2}, {"auxdecay", "AUX DECAY", 1, 3}, {"auxfilter", "AUX FILTER", 1, 4}, {"auxvca", "AUX VCA", 1, 5},
        {"softattack", "SOFT ATTACK", 1, 6}, {"vcarelease", "VCA RELEASE", 1, 7}, {"velocitydepth", "VELOCITY", 1, 8}, {"slidetime", "SLIDE TIME", 1, 9},
        {"tm1", "TM1 TEMPO", 2, 0}, {"tm2", "TM2 INT", 2, 1}, {"tm3", "TM3 FREQ", 2, 2}, {"tm4", "TM4 TUNE", 2, 3},
        {"tm5", "TM5 WIDTH", 2, 4}, {"tm6", "TM6 CV OUT", 2, 5}, {"fullcutoff", "VR3 CUT OFF", 2, 6}, {"pitchenv", "PITCH ENV", 2, 7},
        {"lfo2rate", "LFO2 RATE", 2, 8}, {"lfo2depth", "LFO2 DEPTH", 2, 9},
        {"vcaattack", "VCA ATTACK", 3, 0}, {"vcfattack", "VCF ATTACK", 3, 1}
    }};
    static constexpr float kGridX = 28.0f, kPitchX = 114.0f, kRowY = 214.0f, kPitchY = 96.0f;

    TB303Processor &m_proc;
    CloseCallback m_close;
    int m_dragDial = -1;
    int m_hoverDial = -1; // the knob under the mouse: its hover text is drawn
    juce::Point<float> m_dragStart;
    float m_dragStartValue = 0.0f;

    juce::Rectangle<float> closeBounds() const { return {getWidth() - 120.0f, 14.0f, 92.0f, 30.0f}; }
    juce::Rectangle<float> choiceBounds(int i) const { static const float xs[5] = {28.0f, 196.0f, 728.0f, 532.0f, 364.0f}; // LFO MODE, LFO DEST, SUB OCTAVE, LFO 2 DEST, LFO 2 MODE
        return {xs[i], 66.0f, 150.0f, 84.0f}; }
    juce::Rectangle<float> toggleBounds() const { return {924.0f, 66.0f, 90.0f, 84.0f}; }
    static float dialX(int i) { return kGridX + kPitchX * (0.5f + float(kDials[size_t(i)].col)); }
    static float dialY(int i) { return kRowY + kPitchY * float(kDials[size_t(i)].row); }
    juce::Rectangle<float> dialCell(int i) const { return {dialX(i) - kPitchX * 0.5f, dialY(i) - 50.0f, kPitchX, kPitchY}; }
    juce::Point<float> dialCentre(int i) const { return {dialX(i), dialY(i)}; }

    // A fine orange bracket over a group of columns, the group's name set into it: the path the
    // knobs below it act on.
    void drawBracket(juce::Graphics &g, int row, int col0, int cols, const juce::String &titleIn)
    {
        const juce::String title = tr(titleIn);
        const float x0 = kGridX + kPitchX * float(col0) + 5.0f, x1 = kGridX + kPitchX * float(col0 + cols) - 5.0f;
        const float y = kRowY + kPitchY * float(row) - 62.0f + 9.0f;
        const auto orange = juce::Colour(skin::kOrange);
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

    void drawSections(juce::Graphics &g)
    {
        drawBracket(g, 0, 0, 5, "OSC  OSCILLATOR PATH");
        drawBracket(g, 0, 5, 5, "VCF  FILTER PATH");
        drawBracket(g, 1, 0, 2, "LFO  MODULATION");
        drawBracket(g, 1, 2, 4, "ENV  AUX ENVELOPE");
        drawBracket(g, 1, 6, 4, "AMP  AMPLIFIER PATH");
        drawBracket(g, 2, 0, 7, "TRIM  HARDWARE CALIBRATION");
        drawBracket(g, 2, 7, 1, "PITCH ENV");
        drawBracket(g, 2, 8, 2, "LFO 2  MODULATION");
        drawBracket(g, 3, 0, 2, "ATTACK  PAD SWEEPS");
        g.setColour(juce::Colour(0xff9a9a9a));
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 11.0f, juce::Font::plain)));
        g.drawFittedText("Double-click any knob to return it to its factory setting. The trimmers act as the "
                         "board's six trimmers did.",
                         juce::Rectangle<int>(430, 14, 600, 36),
                         juce::Justification::topLeft, 2);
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
        g.setColour(active ? juce::Colour(skin::kCase) : juce::Colour(skin::invertArt ? skin::kText : 0xffffffffu)); // print on the knob-coloured face
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 12.0f, juce::Font::bold)));
        g.drawText(tr(text), r, juce::Justification::centred);
    }

    void drawChoice(juce::Graphics &g, int index, juce::Rectangle<float> r,
                    const juce::String &label, const juce::StringArray &items)
    {
        g.setColour(juce::Colour(skin::kText));
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 11.0f, juce::Font::bold)));
        g.drawText(tr(label), r.removeFromTop(18.0f), juce::Justification::centredLeft);
        const char *id = index == 0 ? "lfomode" : index == 1 ? "lfodest" : index == 3 ? "lfo2dest" : index == 4 ? "lfo2mode" : "suboctave";
        auto *parameter = m_proc.params().getParameter(id);
        const int count = items.size();
        const int pos = parameter ? juce::jlimit(0, count - 1, juce::roundToInt(parameter->getValue() * float(count - 1))) : 0;
        const juce::Rectangle<float> box(r.getX(), r.getY() + 22.0f, r.getWidth(), 36.0f);
        drawButton(g, box, tr(items[pos]), false, false);
        g.setColour(juce::Colour(skin::invertArt ? skin::kText : 0xffffffffu));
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
            g.setColour(juce::Colour(skin::invertArt ? skin::kText : 0xffffffffu));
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
        g.drawText(tr(kDials[size_t(i)].label), c.x - 57.0f, c.y - 45.0f, 114.0f, 16.0f, juce::Justification::centred);

        // Fine printed scale and a square zero marker, as on the panel's flat knobs.
        for (int k = 0; k <= 10; ++k) {
            if (k == 5) continue;
            const float a = juce::degreesToRadians(-150.0f + 30.0f * k);
            const float r0 = 21.0f, r1 = 23.5f;
            g.drawLine(c.x + r0 * std::sin(a), c.y - r0 * std::cos(a),
                       c.x + r1 * std::sin(a), c.y - r1 * std::cos(a), 1.0f);
        }
        g.fillRect(c.x - 1.5f, c.y - 26.0f, 3.0f, 3.0f);

        const float angle = juce::degreesToRadians(-150.0f + 300.0f * value);
        if (skin::gel) {
            gel::gelDisc(g, c.x, c.y, 18.0f, gel::babyBlue(), 1.0f);
        } else {
            g.setColour(juce::Colour(skin::kKnobFace));
            g.fillEllipse(c.x - 18.0f, c.y - 18.0f, 36.0f, 36.0f);
            g.setColour(juce::Colour(skin::kText));
            g.drawEllipse(c.x - 18.0f, c.y - 18.0f, 36.0f, 36.0f, 1.0f);
        }
        {
            if (!skin::gel)
                drawKnobGloss(g, c.x, c.y, 18.0f, angle, value, 1.4f);
            // Position shown by one small orange dot, set in from the rim.
            const float dr = 2.6f, dd = 12.6f;
            g.setColour(skin::gel ? juce::Colours::white : juce::Colour(skin::kOrange));
            g.fillEllipse(c.x + dd * std::sin(angle) - dr, c.y - dd * std::cos(angle) - dr, 2 * dr, 2 * dr);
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
        g.setColour(juce::Colour(skin::invertArt ? 0xff4a4a4a : 0xffc8c8c8));
        g.setFont(juce::Font(juce::FontOptions(uiFamily(), 10.5f, juce::Font::plain)));
        g.drawText(valueText, c.x - 57.0f, c.y + 24.0f, 114.0f, 14.0f, juce::Justification::centred);
    }

    // What each knob does, shown while the mouse is over it.
    static juce::String dialTip(const char *id)
    {
        static const std::map<std::string, const char *> tips{
            {"subwavemorph", "SUB WAVE: morphs the sub oscillator's shape, from a plain square toward a rounder tone"},
            {"sublevel", "SUB LEVEL: how much of the sub oscillator is mixed in with the main one"},
            {"subfinetune", "SUB FINE: detunes the sub oscillator in cents, centre is in tune"},
            {"fmwavemorph", "FM WAVE: the shape of the wave that frequency-modulates the filter (see FILTER FM)"},
            {"keytrack", "KEY TRACK: the filter cutoff follows the note you play, so high notes are brighter"},
            {"filterfm", "FILTER FM: how much the oscillator wobbles the filter cutoff at audio rate"},
            {"feedback", "FEEDBACK: feeds the output back into the filter for a harder, more resonant acid bite"},
            {"overdrive", "OVERDRIVE: pushes the signal into soft clipping for grit"},
            {"mutate", "MUTATE: slowly drifts cutoff, resonance and ENV MOD at random for living, shifting sounds"},
            {"accentdecay", "ACCENT DECAY: how long an accented note's extra filter sweep takes to fade"},
            {"lforate", "LFO RATE: speed of the first LFO. In SYNC mode it counts note values of the host tempo"},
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
            {"pitchenv", "PITCH ENV: how much each note's envelope bends its pitch, up (right) or down (left)"},
            {"lfo2rate", "LFO2 RATE: speed of the second LFO"},
            {"lfo2depth", "LFO2 DEPTH: how far the second LFO moves its destination"},
            {"vcaattack", "VCA ATTACK: the volume rises over this time instead of starting at once, for pads"},
            {"vcfattack", "VCF ATTACK: the filter opens over this time instead of at once, for sweeping pads"},
        };
        const auto it = tips.find(id);
        return it == tips.end() ? juce::String() : juce::String(it->second);
    }

    int dialAt(juce::Point<float> p) const
    {
        for (int i = 0; i < int(kDials.size()); ++i)
            if (dialCell(i).contains(p))
                return i;
        return -1;
    }

    void setValue(const char *id, float value)
    {
        if (auto *parameter = m_proc.params().getParameter(id))
            parameter->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, value));
    }

    void cycleChoice(int index, int direction)
    {
        const char *id = index == 0 ? "lfomode" : index == 1 ? "lfodest" : index == 3 ? "lfo2dest" : index == 4 ? "lfo2mode" : "suboctave";
        const int count = index == 0 || index == 4 ? 2 : (index == 1 || index == 3) ? 4 : 5;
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
	setWantsKeyboardFocus(true);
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
    knob("knob_vcaattack", "vcaattack");
    knob("knob_vcfattack", "vcfattack");
    knob("knob_lfo2rate", "lfo2rate");
    knob("knob_lfo2depth", "lfo2depth");
    knob("knob_overdrive", "overdrive");
    knob("knob_fmwavemorph", "fmwavemorph");
	knob("knob_mutate", "mutate");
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
            return "LFO2 RATE  " + juce::String(tb303::lfo::divisions[size_t(std::clamp(int(std::lround(rate * 15.0)), 0, 15))].label);
        return "LFO2 RATE  " + juce::String(0.07 * std::pow(20000.0 / 0.07, rate), 2) + " Hz";
    }

    if (std::strcmp(id, "lforate") == 0) {
        const double rate = std::clamp(double(paramValue("lforate")), 0.0, 1.0);

        if (paramValue("lfomode") >= 0.5f) {
            const int division = std::clamp(
                int(std::lround(rate * 15.0)), 0, 15);
            return "LFO RATE  " +
                juce::String(tb303::lfo::divisions[size_t(division)].label);
        }

        constexpr double minHz = 0.07;
        constexpr double maxHz = 20000.0;
        const double hz = minHz * std::pow(maxHz / minHz, rate);
        return "LFO RATE  " + juce::String(hz, 2) + " Hz";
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
			const auto &img = id == "logo_dna" ? m_dnaLogo : id == "logo_tb303" ? m_dna303 : m_badge;
			if (img.isValid())
				g.drawImageTransformed(skinned(img), juce::AffineTransform::scale(box.getWidth() / float(img.getWidth()), box.getHeight() / float(img.getHeight()))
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
		gel::gelPlate(g, {2.39f, 71.55f, 295.86f, 63.82f}, gel::babyBlue());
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

	// Print, in layer order.
	for (PType t : {PType::Fill, PType::Outline, PType::Line, PType::LabelBox, PType::OutlineBox, PType::Text, PType::Symbol, PType::Logo})
		for (int i = 0; i < kElementCount; ++i)
			if (el(i).type == t)
				drawElement(g, i);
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
            std::strcmp(k.param, "fmwavemorph") == 0 ||
            std::strcmp(k.param, "vcarelease") == 0 ||
            std::strcmp(k.param, "mutate") == 0 ||
            std::strcmp(k.param, "lforate") == 0 ||

            std::strcmp(k.param, "lfodepth") == 0 ||
        std::strcmp(k.param, "velocitydepth") == 0 ||
        std::strcmp(k.param, "auxattack") == 0 ||
        std::strcmp(k.param, "auxdecay") == 0 ||
        std::strcmp(k.param, "auxfilter") == 0 ||
        std::strcmp(k.param, "auxvca") == 0 ||
        std::strcmp(k.param, "pitchenv") == 0 ||
        std::strcmp(k.param, "vcaattack") == 0 ||
        std::strcmp(k.param, "vcfattack") == 0 ||
        std::strcmp(k.param, "lfo2rate") == 0 ||
        std::strcmp(k.param, "lfo2depth") == 0;
		g.setColour(col(skin::kText));
        if (large && std::strcmp(k.param, "volume") != 0 && std::strcmp(k.param, "tempo") != 0) {
            for (int i = 0; i <= 20; ++i) {
                const float a = juce::degreesToRadians(-150.0f + 15.0f * i);
                const bool longTick = i % 2 == 0;
                const float r0 = 12.8f, r1 = longTick ? 14.83f : 13.72f;
                juce::Line<float> l(c.x + r0 * std::sin(a), c.y - r0 * std::cos(a), c.x + r1 * std::sin(a), c.y - r1 * std::cos(a));
                g.drawLine(l, 0.45f);
            }
        } else if (!large && !accentDecayKnob) {
			for (int i = 0; i <= 10; ++i) {
				if (i == 5)
					continue; // the square marker
				const float a = juce::degreesToRadians(-150.0f + 30.0f * i);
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
		g.setColour(juce::Colours::black.withAlpha(0.55f));
		g.fillEllipse(c.x - 1.75f, c.y - 1.75f, 3.5f, 3.5f);
	}
}

// ====================================================================== live parts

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
        std::strcmp(k.param, "fmwavemorph") == 0 ||
        std::strcmp(k.param, "vcarelease") == 0 ||
        std::strcmp(k.param, "mutate") == 0 ||
        std::strcmp(k.param, "lforate") == 0 ||

        std::strcmp(k.param, "lfodepth") == 0 ||
        std::strcmp(k.param, "velocitydepth") == 0 ||
        std::strcmp(k.param, "auxattack") == 0 ||
        std::strcmp(k.param, "auxdecay") == 0 ||
        std::strcmp(k.param, "auxfilter") == 0 ||
        std::strcmp(k.param, "auxvca") == 0 ||
        std::strcmp(k.param, "pitchenv") == 0 ||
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
	const bool mainSix = large && (std::strcmp(k.param, "tuning") == 0 || std::strcmp(k.param, "cutoff") == 0 || std::strcmp(k.param, "resonance") == 0 ||
	                               std::strcmp(k.param, "envmod") == 0 || std::strcmp(k.param, "decay") == 0 || std::strcmp(k.param, "accent") == 0);
	if (mainSix) {
		if (auto *prm = m_proc.params().getParameter(k.param)) {
			const float t = juce::jmin(1.0f, std::abs(v - prm->getDefaultValue()) / 0.05f); // eases in, no jump
			rim = rim.interpolatedWith(juce::Colour::fromHSV(0.83f * v, 0.9f, 1.0f, 1.0f), t);
		}
	}
	// Printed scale: white ticks around the six tone knobs, and a fine ring around TEMPO.
	g.setColour(rim);
	if (large && std::strcmp(k.param, "volume") != 0 && std::strcmp(k.param, "tempo") != 0) {
		for (int i = 0; i <= 20; ++i) {
			const float a = juce::degreesToRadians(-150.0f + 15.0f * i);
			const bool longTick = i % 2 == 0;
			const float r0 = mainSix ? 12.8f : 12.7f, r1 = mainSix ? (longTick ? 14.83f : 13.72f) : (longTick ? 13.3f : 13.05f);
			juce::Line<float> l(c.x + r0 * std::sin(a), c.y - r0 * std::cos(a), c.x + r1 * std::sin(a), c.y - r1 * std::cos(a));
			g.drawLine(l, mainSix ? 0.7f : 0.4f);
		}
	} else if (!large && !accentDecayKnob) {
		for (int i = 0; i <= 10; ++i) {
			if (i == 5)
				continue; // the square marker
			const float a = juce::degreesToRadians(-150.0f + 30.0f * i);
			const float r0 = 8.66f, r1 = 10.41f;
			juce::Line<float> l(c.x + r0 * std::sin(a), c.y - r0 * std::cos(a), c.x + r1 * std::sin(a), c.y - r1 * std::cos(a));
			g.drawLine(l, 0.4f);
		}
	}

	// Flat black disc with a white keyline: the poster-cut silhouette of the knob.
	if (skin::gel) {
		gel::gelDisc(g, c.x, c.y, rDisc, gel::babyBlue(), 0.3f);
	} else {
		g.setColour(col(skin::kKnobFace));
		g.fillEllipse(c.x - rDisc, c.y - rDisc, 2 * rDisc, 2 * rDisc);
		g.setColour(rim);
		g.drawEllipse(c.x - rDisc, c.y - rDisc, 2 * rDisc, 2 * rDisc, mainSix ? 0.55f : 0.4f);
		drawKnobGloss(g, c.x, c.y, rDisc, angle, v, juce::jmax(0.3f, rDisc * 0.06f));
	}
	// Position shown by one small orange dot, set in from the rim.
	{
		const float dr = rDisc * (large ? 0.125f : 0.17f);
		const float dd = rDisc * 0.68f;
		g.setColour(skin::gel ? juce::Colours::white : col(skin::kOrange));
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
	if (skin::gel) {
		gel::gelDisc(g, c.x, c.y, rBase, gel::babyBlue(), 0.3f);
	} else {
		g.setColour(col(skin::kKnobFace));
		g.fillEllipse(c.x - rBase, c.y - rBase, 2 * rBase, 2 * rBase);
		g.setColour(col(skin::kText));
		g.drawEllipse(c.x - rBase, c.y - rBase, 2 * rBase, 2 * rBase, 0.4f);
		drawKnobGloss(g, c.x, c.y, rBase, angle, 0.5f, juce::jmax(0.25f, rBase * 0.045f));
	}
	{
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
	if (skin::gel) { // white, with a soft glitter
		gel::glitterCap(g, cap, 0.45f, 0.3f, down);
		g.setColour(juce::Colour(0xff7fb0dc).withAlpha(down ? 0.6f : 0.9f));
		g.drawRoundedRectangle(cap.reduced(0.1f), 0.4f, 0.22f);
		return;
	}
	g.setColour(col(down ? skin::kKeyCapFaceLo : skin::kKeyCapFace));
	g.fillRoundedRectangle(cap, 0.45f);
	g.setColour(down ? edge.withAlpha(0.55f) : edge);
	g.drawRoundedRectangle(cap.reduced(0.14f), 0.4f, 0.25f);
	// The small highlight: one thin light line down the right of the cap, a little dimmer while pressed.
	{
		const float hx = cap.getRight() - juce::jmax(0.9f, cap.getWidth() * 0.14f);
		g.setColour(juce::Colour(0xffd2d2d2).withAlpha(down ? 0.35f : 0.8f));
		g.fillRect(hx, cap.getY() + cap.getHeight() * 0.08f, cap.getWidth() > 6.0f ? 0.3f : 0.24f, cap.getHeight() * 0.72f);
	}
}

void HardwareView::drawRandomButton(juce::Graphics &g)
{
	// A small red button with the same thin light highlight as the keys.
	const bool hover = m_hover.kind == HitKind::Random, pressed = m_drag.kind == HitKind::Random;
	const float r = 2.3f, cx = kRandomX, cy = kRandomY + (pressed ? 0.15f : 0.0f);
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
	g.setColour(juce::Colour(0xff6a6a6a));
	g.fillEllipse(cx - r - 0.3f, cy - r - 0.3f, 2 * (r + 0.3f), 2 * (r + 0.3f));
	const juce::Colour c(colour);
	g.setColour(pressed ? c.darker(0.35f) : hover ? c.brighter(0.25f) : c);
	g.fillEllipse(cx - r, cy - r, 2 * r, 2 * r);
	juce::Path hl;
	hl.addCentredArc(cx, cy, r * 0.68f, r * 0.68f, 0.0f, 0.35f, 1.25f, true);
	g.setColour(juce::Colours::white.withAlpha(pressed ? 0.3f : 0.7f));
	g.strokePath(hl, juce::PathStrokeType(0.24f));
	if (label.isNotEmpty())
		drawLegendPath(g, label, {labelX - 4.2f, (cyIn >= 0.0f ? cyIn + 3.4f : 65.9f), 8.4f, 1.1f}, legendFont(PFont::HelvMedium, 1.485f), col(skin::kText), false);
}

void HardwareView::drawLed(juce::Graphics &g, const Led &l, float level)
{
	const Element &e = el(l.element);
	const auto c = centreOf(e);
	const float r = 1.5f;
	level = juce::jlimit(0.0f, 1.0f, level);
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
	const juce::Rectangle<float> slot(28.5f, 0.4f, 14.0f, 3.0f);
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
	const juce::Rectangle<float> slot(138.4f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 3);
	drawSlideDetents(g, slot, {"F", "N", "S"}, kSlideDetentCap, col(skin::kText));
	drawSlideName(g, slot, "ACCENT SWEEP");
}

void HardwareView::drawVelocityDestinationSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot(174.8f, 34.0f, 13.5f, 3.0f);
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
	const juce::Rectangle<float> slot(83.8f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 3);
	drawSlideDetents(g, slot, {"LP", "BP", "SEM"}, kSlideDetentCap, col(skin::kText));
	drawSlideName(g, slot, "FILTER MODE");
}

void HardwareView::drawFilterSlopeSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot(102.0f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 3);
	drawSlideDetents(g, slot, {"12", "24", "48"}, kSlideDetentCap, col(skin::kText));
	drawSlideName(g, slot, "FILTER SLOPE");
}

void HardwareView::drawAccentSweepModeSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot(156.6f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 3);
	drawSlideDetents(g, slot, {"OFF", "HI", "NORM"}, 1.4f, col(skin::kText));
	drawSlideName(g, slot, "ACC MODE");
}

void HardwareView::drawResonanceRangeSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot(120.2f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 2);
	drawSlideDetents(g, slot, {"NORM", "EXT"}, 1.45f, col(skin::kText));
	drawSlideName(g, slot, "RESONANCE");
}

void HardwareView::drawLfoDestinationSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot(193.0f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 4);
	drawSlideDetents(g, slot, {"VCF", "VCO", "VCA", "SUB"}, 1.35f, col(skin::kText));
	drawSlideName(g, slot, "LFO DEST");
}

void HardwareView::drawLfo2DestinationSwitch(juce::Graphics &g, int position)
{
	// LFO 2's selectors: a column left of the track rotary, the same kind of switch as LFO 1's.
	const juce::Rectangle<float> slot(247.6f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 4);
	drawSlideDetents(g, slot, {"VCF", "VCO", "VCA", "SUB"}, 1.35f, col(skin::kText));
	drawSlideName(g, slot, "LFO2 DEST");
}

void HardwareView::drawLfo2WaveSwitch(juce::Graphics &g, int position)
{
	position = juce::jlimit(0, 5, position);
	const juce::Rectangle<float> slot(265.8f, 34.0f, 13.5f, 3.0f);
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
	const juce::Rectangle<float> slot(284.0f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 2);
	drawSlideDetents(g, slot, {"FREE", "SYNC"}, 1.45f, col(skin::kText));
	drawLegendPath(g, "LFO2 MODE", {slot.getX() - 0.5f, slot.getY() - 3.35f, slot.getWidth() + 1.0f, 2.6f}, legendFont(PFont::HelvMedium, kSlideNameCap), col(skin::kText), true);
}

void HardwareView::drawLfoWaveSwitch(juce::Graphics &g, int position)
{
	position = juce::jlimit(0, 5, position);
	const juce::Rectangle<float> slot(211.2f, 34.0f, 13.5f, 3.0f);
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
	const juce::Rectangle<float> slot(229.4f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 2);
	drawSlideDetents(g, slot, {"FREE", "SYNC"}, 1.45f, col(skin::kText));
	drawSlideName(g, slot, "LFO MODE");
}

void HardwareView::drawSubOctaveSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot(65.6f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 5);
	drawSlideDetents(g, slot, {"-2", "-1", "0", "+1", "+2"}, 1.35f, col(skin::kText));
	drawSlideName(g, slot, "SUB OCT");
}

void HardwareView::drawDroneSwitch(juce::Graphics &g, bool on)
{
	const juce::Rectangle<float> slot(9.7f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, on ? 1 : 0, 2);
	drawSlideDetents(g, slot, {"OFF", "ON"}, 1.35f, col(skin::kText), on ? 1 : -1, col(skin::kOrange));
	drawSlideName(g, slot, "DRONE");
}

// FILTER TYPE: 303 (the original diode ladder), OTA or MOG. It sits in the corner where the white
// divider beside the main oscillator section meets the line above the switch row, on a red plate
// that stays obvious on every skin.
void HardwareView::drawFilterTypeSwitch(juce::Graphics &g, int position)
{
	const juce::Colour red(0xffff3b2a);
	g.saveState();
	g.addTransform(juce::AffineTransform::translation(-17.75f, -32.85f).scaled(0.84f).translated(67.5f, 20.3f));
	const juce::Rectangle<float> slot(11.0f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 3);
	drawSlideDetents(g, slot, {"303", "OTA", "MOG"}, 1.45f, col(skin::kText), position, red);
	drawSlideName(g, slot, "FILTER", col(skin::kOrange));
	g.restoreState();
}

// VOICES: MONO (the one 303 voice) or POLY (four voices from MIDI). Just above the FILTER switch.
void HardwareView::drawVoicesSwitch(juce::Graphics &g, bool poly)
{
	const juce::Colour red(0xffff3b2a);
	g.saveState();
	g.addTransform(juce::AffineTransform::translation(-17.75f, -32.85f).scaled(0.84f).translated(67.5f, 11.9f));
	const juce::Rectangle<float> slot(11.0f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, poly ? 1 : 0, 2);
	drawSlideDetents(g, slot, {"MONO", "POLY"}, 1.45f, col(skin::kText), poly ? 1 : 0, red);
	drawSlideName(g, slot, "VOICES", col(skin::kOrange));
	g.restoreState();
}

// VOICE COUNT: how many of POLY's four voices are dealt notes (2, 3 or 4). Above the MONO/POLY switch.
void HardwareView::drawVoiceCountSwitch(juce::Graphics &g, int count, bool poly)
{
	const juce::Colour red(0xffff3b2a);
	g.saveState();
	g.addTransform(juce::AffineTransform::translation(-17.75f, -32.85f).scaled(0.84f).translated(67.5f, 3.9f));
	const juce::Rectangle<float> slot(11.0f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, count, 3);
	drawSlideDetents(g, slot, {"2", "3", "4"}, 1.45f, col(skin::kText), count, poly ? red : col(skin::kOrange));
	drawSlideName(g, slot, "COUNT", col(skin::kOrange));
	g.restoreState();
}

// TIME DIV: the pattern generator's speed against the tempo (knob or host): 1/2, 2/3, 1, 3/2, 2. Under
// the tempo knob's SLOW mark.
void HardwareView::drawTimeDivSwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot(29.4f, 65.0f, 18.0f, 2.2f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 5);
	static const char *const kLabels[5] = {"1/2", "2/3", "1", "3/2", "2"};
	for (int i = 0; i < 5; ++i) {
		const float cx = slideDetentCentre(slot, i, 5);
		drawLegendPath(g, kLabels[i], {cx - 1.8f, slot.getBottom() + 0.75f, 3.6f, 1.5f},
		               legendFont(PFont::HelvMedium, 1.3f), i == position ? col(skin::kOrange) : col(skin::kText), false);
	}
	drawLegendPath(g, "DIV", {slot.getRight() + 1.0f, slot.getY() + 0.1f, 6.0f, 2.0f},
	               legendFont(PFont::HelvMedium, 1.45f), col(skin::kText), true);
}

// ATK DEST: where VCA ATK works - the VCA, the filter's envelope depth, or both. Under LFO2 MODE.
void HardwareView::drawAttackDestSwitch(juce::Graphics &g, int position)
{
	g.saveState();
	g.addTransform(juce::AffineTransform::translation(0.0f, 9.6f));
	const juce::Rectangle<float> slot(284.0f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 3);
	drawSlideDetents(g, slot, {"VCA", "VCF", "BOTH"}, 1.45f, col(skin::kText));
	drawSlideName(g, slot, "ATK DEST");
	g.restoreState();
}

void HardwareView::drawQualitySwitch(juce::Graphics &g, int position)
{
	const juce::Rectangle<float> slot(29.2f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, position, 4);
	drawSlideDetents(g, slot, {"E", "N", "H", "B"}, 1.45f, col(skin::kText));
	drawSlideName(g, slot, "QUALITY");
}

void HardwareView::drawSubSyncSwitch(juce::Graphics &g, bool enabled)
{
	const juce::Rectangle<float> slot(47.4f, 34.0f, 13.5f, 3.0f);
	drawSlideSlot(g, slot);
	drawSlideHandle(g, slot, enabled ? 1 : 0, 2);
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
		px::drawBox(g, r, 2, down || hov ? green : px::black, green);
		px::drawFit(g, "RANDOM PATCH", r, 2, true, down || hov ? px::black : green, true);
		const auto mr = midiPillRect();
		const bool mh = m_hover.kind == HitKind::BarMidi, md = m_drag.kind == HitKind::BarMidi;
		px::drawBox(g, mr, 2, md || mh ? px::white : px::black, px::white);
		px::drawFit(g, "EXPORT MIDI", mr, 2, true, md || mh ? px::black : px::white, true);
	}

	// Status: clock source, tempo, what the voice is doing.
	juce::String status;
	status << (m_snap.synced ? "HOST " : m_snap.running ? "RUN  " : "STOP ") << juce::String(m_snap.bpm, 1) << " BPM";
	const auto &l = m_snap.lines;
	static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	status << (l.gate ? "  GATE" : "      ") << (l.accent ? "  ACC" : "     ")
	       << (l.slide && l.gate ? "  SLIDE" : "       ");
	(void)names;
	if (!m_proc.romLoaded())
		status = lp::voiceModeStatus("CPU ROM", false) + (l.gate ? "  GATE" : "      ") +
		         (l.accent ? "  ACC" : "     ") + (l.slide && l.gate ? "  SLIDE" : "       ");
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
		juce::StringArray lit;
		if (l.gate)
			lit.add("GATE");
		if (l.accent)
			lit.add("ACC");
		if (l.slide && l.gate)
			lit.add("SLIDE");
		const int tw = px::textWidth(tempo, 2, false);
		px::drawText(g, tempo, st.getX(), st.getCentreY() - 7, 2, false, px::white);
		const int scopeX = scopeBarX(), roomEnd = (m_service ? scopeX : midiPillRect().getX()) - 12;
		const int restX = st.getX() + tw + 14;
		const juce::String rest = lit.joinIntoString("  ");
		if (rest.isNotEmpty())
			px::drawFit(g, rest, {restX, st.getY(), juce::jmax(0, roomEnd - restX), st.getHeight()}, 2, false, px::white);
		drawBarScope(g, scopeX);
		return;
	}
	{ // any other message gets the bar up to the scope, which stays put at the right
		auto area = m_bar.status().toNearestInt();
		const int scopeX = scopeBarX();
		area.setWidth(juce::jmax(0, (m_service ? scopeX : midiPillRect().getX()) - 12 - area.getX()));
		px::drawFit(g, status, area, 2, false, held.isEmpty() || m_service ? px::white : lp::col::accent);
		drawBarScope(g, scopeX);
	}
}

// The green RANDOM PATCH pill: same box as the other pills, just left of the scope.
juce::Rectangle<int> HardwareView::patchPillRect() const
{
	namespace px = lemus::pixel;
	const auto help = m_bar.help().toNearestInt();
	const int w = px::textWidth("RANDOM PATCH", 2, true) + 24;
	return {scopeBarX() - 12 - w, help.getY(), w, help.getHeight()};
}

juce::Rectangle<int> HardwareView::midiPillRect() const
{
	namespace px = lemus::pixel;
	const auto patch = patchPillRect();
	const int w = px::textWidth("EXPORT MIDI", 2, true) + 24;
	return {patch.getX() - 10 - w, patch.getY(), w, patch.getHeight()};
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

void HardwareView::drawHelp(juce::Graphics &g)
{
	lemus::panel::drawHelp(g, {0, 0, float(kWidth), float(kPanelHeight)}, "TB-303",
	                       lemus::panel::byPlace({
	                           "A W S E D F T G Y H U J K   note keys C C# D D# E F F# G G# A A# B C (patterns 1-8)",
	                           "Z X C V                     DOWN  UP  ACCENT  SLIDE   (note / tie / rest in TIME MODE)",
	                           "Q                           PITCH MODE",
	                           "R                           TIME MODE",
	                           "I                           FUNCTION (BAR)",
	                           "Backspace, Delete           PATTERN CLEAR (D.C. / BAR RESET)",
	                           ",                           BACK",
	                           "Return                      WRITE/NEXT  (TAP)",
	                           "Space                       RUN/STOP",
	                           "1-7                         TRACK / PATT.GROUP switch",
	                           "F1 F2 F3 F4                 MODE: track write, track play, pattern play, pattern write",
	                           "",
	                           "FUNCTION won't end PITCH MODE while TAP is down. For TAP + ACCENT/SLIDE, latch TAP and click them.",
	                           "MIDI notes play the voice directly: velocity >= 100 accents, overlapping notes slide (the same pitch too),",
	                           "and with the sustain pedal down every note slides: an accented slide into the same note.",
	                           "SYNC: HOST runs the sequencer from the DAW transport (DIN sync: run + 24 ppqn clock).",
	                           "SERVICE: the panel off. Pick a trimmer or part on the right (up/down), turn it there or on the board (left/right).",
	                           "PARTS in SERVICE: VR3, CUT OFF's pot law: how high full CUT OFF reaches, 1.2 to 3 kHz (double-click: 2.3 kHz, as it ships).",
	                           "Programming follows the original manual: PATTERN WRITE, pick A/B and 1-8, hold the",
	                           "pattern key + PATTERN CLEAR, PITCH MODE to enter notes, TIME MODE for note/tie/rest.",
	                       }),
	                       kMono);
}

// The QUALITY switch's hover text: what each setting does, the current one marked.
void HardwareView::drawQualityTip(juce::Graphics &g)
{
	static const char *const lines[4] = {
		"ECO     Light on CPU, about 30% less than NORMAL. Tone within about 1 dB.",
		"NORMAL  The reference sound. Balanced CPU use for everyday playing.",
		"HIGH    Cleanest sync, FM and bright filters. About 60% more CPU.",
		"BOUNCE  Plays like NORMAL, switches to HIGH while your DAW bounces or exports.",
	};
	const int cur = TB303Processor::quality();
	const auto font = kMono(12.0f, 1);
	g.setFont(font);
	float w = 0;
	for (const char *l : lines) {
		juce::GlyphArrangement ga;
		ga.addLineOfText(font, juce::String("> ") + l, 0, 0);
		w = std::max(w, ga.getBoundingBox(0, -1, true).getWidth());
	}
	w += 20;
	const float lineH = 18.0f, h = lineH * 5 + 14;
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
		at = {268.0f * kPxPerMm, 48.0f * kPxPerMm};
	} else if (h.kind == HitKind::VoiceCount) {
		text = "COUNT: how many voices POLY uses, 2, 3 or 4. Fewer voices use less CPU (a new note takes over the oldest one)";
		at = {60.0f * kPxPerMm, 9.0f * kPxPerMm};
	} else if (h.kind == HitKind::TimeDiv) {
		text = "DIV: the pattern runs at this multiple of the tempo, knob or host. 1/2 = half time, 2 = double time, 2/3 and 3/2 = triplet and dotted feels";
		at = {30.0f * kPxPerMm, 60.0f * kPxPerMm};
	} else if (h.kind == HitKind::Voices) {
		text = "VOICES: MONO = one 303 voice. POLY = four voices from MIDI (the sequencer still plays the first voice)";
		at = {60.0f * kPxPerMm, 16.0f * kPxPerMm};
	} else if (h.kind == HitKind::FilterType) {
		text = "FILTER: 303 = the original diode ladder. OTA = four-pole OTA ladder. MOG = Moog transistor ladder. Low-pass only; BP and SEM stay as they are";
		at = {60.0f * kPxPerMm, 26.5f * kPxPerMm};
	} else if (h.kind == HitKind::Drone) {
		text = "DRONE: holds the last note you played (C2 at first) sounding until you switch it off";
		at = {18.0f * kPxPerMm, 39.5f * kPxPerMm};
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
		at = {35.2f * kPxPerMm, 10 * kPxPerMm};
	} else if (h.kind == HitKind::BarSync || h.kind == HitKind::BarService || h.kind == HitKind::BarMods || h.kind == HitKind::BarHelp) {
		if (!m_showHelp)
			lemus::panel::drawBarTip(g, m_bar,
			                         h.kind == HitKind::BarSync      ? m_barSync
			                         : h.kind == HitKind::BarMods ? m_barMods
			                                                         : lemus::panel::Bar::kHelp,
			                         getLocalBounds().toFloat(), kMono);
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
	lemus::panel::drawTooltip(g, text, at, getLocalBounds().toFloat(), kMono);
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
		drawTooltip(g);
		if (m_showHelp)
			drawHelp(g);
		return;
	}
	if (skin::kCase != lemus::pixel::black.getARGB() || skin::kText != lemus::pixel::white.getARGB() || skin::kOrange != lemus::pixel::warn.getARGB() || skin::kSubpanel != (skin::inverted ? lemus::pixel::plate.getARGB() : 0xffb0b0b0u) || skin::japanese != lemus::pixel::kSkins[lemus::pixel::skinIndex()].jp) {
		skin::japanese = lemus::pixel::kSkins[lemus::pixel::skinIndex()].jp; // the MENU's skin toggle changed
		skin::apply(lemus::pixel::inverted(), lemus::pixel::black.getARGB(), lemus::pixel::white.getARGB(), lemus::pixel::warn.getARGB(), lemus::pixel::plate.getARGB(), lemus::pixel::kSkins[lemus::pixel::skinIndex()].band);
		skin::gel = lemus::pixel::skinIndex() == 6;
		if (skin::gel)
			skin::kKnobFace = gel::babyBlue().getARGB();
		m_staticScale = 0;
	}
	const float phys = juce::jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
	if (redrawCache(m_static, m_staticScale, phys)) {
		m_staticScale = phys;
		m_static = juce::Image(juce::Image::RGB, juce::roundToInt(kWidth * phys), juce::roundToInt(kPanelHeight * phys), true);
		juce::Graphics sg(m_static);
		sg.addTransform(juce::AffineTransform::scale(phys * kPxPerMm));
		renderStatic(sg);
		// Paint grain: faint per-pixel noise on the silver surfaces (not on the print).
		juce::Image::BitmapData bd(m_static, juce::Image::BitmapData::readWrite);
		juce::Random rng(303);
		if constexpr (!skin::kFlat)
		for (int y = 0; y < bd.height; ++y)
			for (int x = 0; x < bd.width; ++x) {
				auto c = bd.getPixelColour(x, y);
				if (c.getBrightness() < 0.55f || c.getSaturation() > 0.12f)
					continue;
				const float n = (rng.nextFloat() - 0.5f) * 0.035f;
				bd.setPixelColour(x, y, n > 0 ? c.brighter(n) : c.darker(-n));
			}
	}
	g.drawImageTransformed(m_static, juce::AffineTransform::scale(1.0f / m_staticScale));

	{
		// The slide switches: their text and plates are heavy to draw, and change only when a switch is
		// moved, so they live in a cached layer (rebuilt after a switch or the skin changes, and not during a
		// resize, when the last one is simply scaled).
		const juce::String swKey = juce::String(int(juce::roundToInt(paramValue("waveform") * 2.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("velocitydest") * 3.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("filtermode") * 2.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("filterslope") * 2.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("sweepspeed") * 2.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("accentsweepmode") * 2.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("lfodest") * 3.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("lfo2dest") * 3.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("lfo2wave") * 5.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("lfo2mode")))) + "," + juce::String(int(juce::roundToInt(paramValue("lfowave") * 5.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("lfomode")))) + "," + juce::String(int(juce::roundToInt(paramValue("resonancerange")))) + "," + juce::String(int(juce::roundToInt(paramValue("suboctave") * 4.0f))) + "," + juce::String(int(paramValue("subsync") > 0.5f)) + "," + juce::String(int(paramValue("drone") > 0.5f)) + "," + juce::String(int(juce::roundToInt(paramValue("filtertype") * 2.0f))) + "," + juce::String(int(paramValue("poly") > 0.5f)) + "," + juce::String(juce::roundToInt(paramValue("voices") * 2.0f)) + "," + juce::String(int(juce::roundToInt(paramValue("timediv") * 4.0f))) + "," + juce::String(int(juce::roundToInt(paramValue("vcaattackdest") * 2.0f))) + "," + juce::String(int(TB303Processor::quality())) + "," + juce::String(m_staticScale);
		if (!m_swLayer.isValid() || swKey != m_swKey || redrawCache(m_swLayer, m_swScale, phys)) {
			m_swKey = swKey;
			m_swScale = phys;
			m_swLayer = juce::Image(juce::Image::ARGB, juce::roundToInt(kWidth * phys), juce::roundToInt(kPanelHeight * phys), true);
			juce::Graphics sg(m_swLayer);
			sg.addTransform(juce::AffineTransform::scale(phys * kPxPerMm));
			drawWaveformSwitch(sg, juce::roundToInt(paramValue("waveform") * 2.0f));
	        drawVelocityDestinationSwitch(sg, juce::roundToInt(paramValue("velocitydest") * 3.0f));
	        drawFilterModeSwitch(sg, juce::roundToInt(paramValue("filtermode") * 2.0f));
	        drawFilterSlopeSwitch(sg, juce::roundToInt(paramValue("filterslope") * 2.0f));
	        drawSweepSpeedSwitch(sg, juce::roundToInt(paramValue("sweepspeed") * 2.0f));
	        drawAccentSweepModeSwitch(sg, juce::roundToInt(paramValue("accentsweepmode") * 2.0f));
	        drawLfoDestinationSwitch(sg, juce::roundToInt(paramValue("lfodest") * 3.0f));
	        drawLfo2DestinationSwitch(sg, juce::roundToInt(paramValue("lfo2dest") * 3.0f));
	        drawLfo2WaveSwitch(sg, juce::roundToInt(paramValue("lfo2wave") * 5.0f));
	        drawLfo2ModeSwitch(sg, juce::roundToInt(paramValue("lfo2mode")));
	        drawLfoWaveSwitch(sg, juce::roundToInt(paramValue("lfowave") * 5.0f));
			drawLfoModeSwitch(sg, juce::roundToInt(paramValue("lfomode")));
	        drawResonanceRangeSwitch(sg, juce::roundToInt(paramValue("resonancerange")));
	        drawSubOctaveSwitch(sg, juce::roundToInt(paramValue("suboctave") * 4.0f));
	        drawSubSyncSwitch(sg, paramValue("subsync") > 0.5f);
	        drawDroneSwitch(sg, paramValue("drone") > 0.5f);
	        drawFilterTypeSwitch(sg, juce::roundToInt(paramValue("filtertype") * 2.0f));
	        drawVoicesSwitch(sg, paramValue("poly") > 0.5f);
	        drawVoiceCountSwitch(sg, juce::roundToInt(paramValue("voices") * 2.0f), paramValue("poly") > 0.5f);
	        drawTimeDivSwitch(sg, juce::roundToInt(paramValue("timediv") * 4.0f));
	        drawAttackDestSwitch(sg, juce::roundToInt(paramValue("vcaattackdest") * 2.0f));
	        drawQualitySwitch(sg, TB303Processor::quality());
		}
		g.drawImageTransformed(m_swLayer, juce::AffineTransform::scale(1.0f / m_swScale));
	}
	{
		juce::Graphics::ScopedSaveState s(g);
		g.addTransform(juce::AffineTransform::scale(kPxPerMm));
		for (size_t i = 0; i < m_knobs.size(); ++i)
			drawKnob(g, m_knobs[i], paramValue(m_knobs[i].param),
			         (m_hover.kind == HitKind::Knob && m_hover.index == int(i)) || (m_drag.kind == HitKind::Knob && m_drag.index == int(i)));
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
	drawControlText(g);
	drawBar(g);
	drawTooltip(g);
	if (m_showHelp)
		drawHelp(g);
}

// A soft coloured halo round RANDOM / WILD / SAFE while one is held, easing out when it is let go.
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

void HardwareView::commitControlText()
{
	if (!m_ctlEditing)
		return;
	m_ctlEditing = false;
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
	// drawn at unit 2 and scaled a little, about its anchor
	constexpr float kScale = 0.95f;
	const int w = px::textWidth(shown, 2, false);
	const int y = area.getY() + (area.getHeight() - 14) / 2;
	const float cy = float(y) + 7.0f;
	const int ruleCentre = juce::roundToInt(kCtlRuleCentreX * kPxPerMm); // the white rule above
	// A soft glow behind the letters, like a lit clock display: the text drawn into a small cached image and
	// blurred, repainted only when the line (or the blinking dash) changes.
	{
		const float sc = juce::jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
		constexpr int pad = 10;
		const juce::String key = shown + "|" + juce::String::toHexString(int(ink.getARGB())) + "|" + juce::String(sc) + "|" + juce::String(waiting ? 1 : 0);
		if (key != m_ctlGlowKey || !m_ctlGlowImg.isValid()) {
			m_ctlGlowKey = key;
			juce::Image src(juce::Image::ARGB, juce::roundToInt((area.getWidth() + 2 * pad) * sc), juce::roundToInt((area.getHeight() + 2 * pad) * sc), true);
			{
				juce::Graphics gi(src);
				gi.addTransform(juce::AffineTransform::scale(sc).translated(0, 0).followedBy(juce::AffineTransform()));
				gi.addTransform(juce::AffineTransform::translation(float(pad - area.getX()), float(pad - area.getY())));
				if (waiting) {
					const int promptW = px::textWidth(juce::String("WHO'S CONTROLLING THIS?_"), 2, false);
					const int left = ruleCentre - promptW / 2;
					gi.addTransform(juce::AffineTransform::scale(kScale, kScale, float(ruleCentre), cy));
					px::drawText(gi, shown, left, y, 2, false, ink);
				} else {
					const int right = juce::roundToInt(kCtlEndX * kPxPerMm);
					gi.addTransform(juce::AffineTransform::scale(kScale, kScale, float(right), cy));
					px::drawText(gi, shown, right - w, y, 2, false, ink);
				}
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
	if (waiting) { // the prompt is centred under the rule; typing starts where it starts, so the dash stays put
		const int promptW = px::textWidth(juce::String("WHO'S CONTROLLING THIS?_"), 2, false);
		const int left = ruleCentre - promptW / 2;
		g.addTransform(juce::AffineTransform::scale(kScale, kScale, float(ruleCentre), cy));
		px::drawText(g, shown, left, y, 2, false, ink);
	} else { // a finished line: its end in line with the end of the "3" in dna.303
		const int right = juce::roundToInt(kCtlEndX * kPxPerMm);
		g.addTransform(juce::AffineTransform::scale(kScale, kScale, float(right), cy));
		px::drawText(g, shown, right - w, y, 2, false, ink);
	}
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
		if (!m_service && midiPillRect().toFloat().contains(p))
			return {HitKind::BarMidi, 0};
		return {};
	}
	if (m_service)
		return hitTestService(p);
	const auto mm = toMm(p);
	if (juce::Rectangle<float>(kCtlX0, kCtlY0, kCtlX1 - kCtlX0, kCtlY1 - kCtlY0).contains(mm))
		return {HitKind::ControlText, 0};
	if (juce::Rectangle<float>(61.0f, 0.0f, 13.0f, 7.4f).contains(mm))
		return {HitKind::VoiceCount, 0};
	if (juce::Rectangle<float>(28.5f, 64.8f, 28.0f, 5.2f).contains(mm))
		return {HitKind::TimeDiv, 0};
	if (mm.getDistanceFrom({kRandomX, kRandomY}) < 3.0f)
		return {HitKind::Random, 0};
	if (mm.getDistanceFrom({kWildX, kRandomY}) < 2.6f)
		return {HitKind::RandomWild, 0};
	if (mm.getDistanceFrom({kSafeX, kRandomY}) < 2.6f)
		return {HitKind::RandomSafe, 0};
    if (juce::Rectangle<float>(247.6f, 33.0f, 13.5f, 5.0f).contains(mm))
        return {HitKind::Lfo2Destination, 0};
    if (juce::Rectangle<float>(265.8f, 33.0f, 13.5f, 5.0f).contains(mm))
        return {HitKind::Lfo2Wave, 0};
    if (juce::Rectangle<float>(284.0f, 33.0f, 13.5f, 5.0f).contains(mm))
        return {HitKind::Lfo2Mode, 0};
    if (juce::Rectangle<float>(174.8f, 33.0f, 13.5f, 5.0f).contains(mm))
        return {HitKind::VelocityDestination, 0};
    if (juce::Rectangle<float>(83.8f, 33.0f, 13.5f, 5.0f).contains(mm))
        return {HitKind::FilterMode, 0};
    if (juce::Rectangle<float>(102.0f, 33.0f, 13.5f, 5.0f).contains(mm))
        return {HitKind::FilterSlope, 0};
    if (juce::Rectangle<float>(65.6f, 33.0f, 13.5f, 5.0f).contains(mm))
        return {HitKind::SubOctave, 0};
    if (juce::Rectangle<float>(9.7f, 33.0f, 13.5f, 5.0f).contains(mm))
        return {HitKind::Drone, 0};
    if (juce::Rectangle<float>(61.0f, 15.8f, 13.0f, 9.0f).contains(mm))
        return {HitKind::FilterType, 0};
    if (juce::Rectangle<float>(61.0f, 7.4f, 13.0f, 8.2f).contains(mm))
        return {HitKind::Voices, 0};
    if (juce::Rectangle<float>(283.5f, 38.0f, 14.5f, 9.0f).contains(mm))
        return {HitKind::AttackDest, 0};
    if (juce::Rectangle<float>(29.2f, 33.0f, 13.5f, 5.0f).contains(mm))
        return {HitKind::Quality, 0};
    if (juce::Rectangle<float>(47.4f, 33.0f, 13.5f, 5.0f).contains(mm))
        return {HitKind::SubSync, 0};
    if (juce::Rectangle<float>(120.2f, 33.0f, 13.5f, 5.0f).contains(mm))
        return {HitKind::ResonanceRange, 0};
    if (juce::Rectangle<float>(138.4f, 33.0f, 13.5f, 5.0f).contains(mm))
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

    if (juce::Rectangle<float>(156.6f, 33.0f, 13.5f, 5.0f).contains(mm))        return {HitKind::AccentSweepMode, 0};
    if (juce::Rectangle<float>(193.0f, 33.0f, 13.5f, 5.0f).contains(mm))        return {HitKind::LfoDestination, 0};
    if (juce::Rectangle<float>(211.2f, 27.0f, 13.5f, 11.0f).contains(mm))
        return {HitKind::LfoWave, 0};
    if (juce::Rectangle<float>(229.4f, 28.5f, 13.5f, 10.0f).contains(mm))
        return {HitKind::LfoMode, 0};

    if (juce::Rectangle<float>(26.0f, 0.0f, 19.0f, 8.0f).contains(mm))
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
	grabKeyboardFocus();
	if (m_showHelp) {
		m_showHelp = false;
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
		}
		repaint();
		break;
	case HitKind::Knob:
		m_dragStartValue = paramValue(m_knobs[size_t(m_drag.index)].param);
		if (auto *p = m_proc.params().getParameter(m_knobs[size_t(m_drag.index)].param))
			p->beginChangeGesture();
		break;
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
        case HitKind::FilterType:
        case HitKind::Voices:
        case HitKind::VoiceCount:
        case HitKind::TimeDiv:
        case HitKind::AttackDest:
            break;

	case HitKind::BarMidi:
		exportMidi();
		break;
	case HitKind::BarPatch:
	case HitKind::PatchRandom:
		m_randomMsg = m_proc.randomizePatch();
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
		break;
	default:
		break;
	}
	repaint();
}

void HardwareView::mouseDrag(const juce::MouseEvent &e)
{
	if (m_drag.kind == HitKind::Knob) {
		const float sens = e.mods.isShiftDown() ? 0.0008f : 0.004f;
		const float dy = (m_dragStart.y - e.position.y) + (e.position.x - m_dragStart.x) * 0.3f;
		setParamValue(m_knobs[size_t(m_drag.index)].param, m_dragStartValue + dy * sens);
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
        const int pos = std::clamp(
            juce::roundToInt(paramValue("filtermode") * 2.0f), 0, 2);
        const int next = (pos + (e.mods.isRightButtonDown() ||
            e.mods.isShiftDown() ? 2 : 1)) % 3;
        setParamValue("filtermode", float(next) / 2.0f);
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
        const int pos = std::clamp(juce::roundToInt(paramValue("timediv") * 4.0f), 0, 4);
        const int next = (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 4 : 1)) % 5;
        setParamValue("timediv", float(next) / 4.0f);
    } else if (m_drag.kind == HitKind::Voices && e.getDistanceFromDragStart() < 4) {
        setParamValue("poly", paramValue("poly") > 0.5f ? 0.0f : 1.0f);
    } else if (m_drag.kind == HitKind::FilterType && e.getDistanceFromDragStart() < 4) {
        const int pos = std::clamp(juce::roundToInt(paramValue("filtertype") * 2.0f), 0, 2);
        const int next = (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 2 : 1)) % 3;
        setParamValue("filtertype", float(next) / 2.0f);
    } else if (m_drag.kind == HitKind::Drone && e.getDistanceFromDragStart() < 4) {
        setParamValue("drone", paramValue("drone") > 0.5f ? 0.0f : 1.0f);
    } else if (m_drag.kind == HitKind::Quality && e.getDistanceFromDragStart() < 4) {
        const int pos = TB303Processor::quality();
        const int next = (pos + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? 3 : 1)) % 4;
        TB303Processor::setQuality(next);
    } else if (m_drag.kind == HitKind::SubSync && e.getDistanceFromDragStart() < 4) {
        setParamValue("subsync", paramValue("subsync") > 0.5f ? 0.0f : 1.0f);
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
			repaint();
		} else if (k == juce::KeyPress::backspaceKey) {
			m_ctlBuffer = m_ctlBuffer.dropLastCharacters(1);
			repaint();
		} else {
			const auto ch = juce::CharacterFunctions::toUpperCase(k.getTextCharacter());
			if (ch >= 32 && ch < 127 && !k.getModifiers().isCommandDown() && !k.getModifiers().isCtrlDown() && m_ctlBuffer.length() < 8) {
				m_ctlBuffer += juce::String::charToString(ch);
				repaint();
			}
		}
		return true;
	}
	const auto c = lemus::panel::usKey(k);
	switch (lemus::panel::commonKey(k)) {
	case lemus::panel::Common::Help:
		m_showHelp = !m_showHelp;
		repaint();
		return true;
	case lemus::panel::Common::Escape:
		m_showHelp = false;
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
	m_held.focusLost();
}
