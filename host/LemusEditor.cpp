#include <map>
#include "LemusEditor.h"
#include "Artwork.h"
#include "DnaAboutArt.h"
#include "PixelUi.h"
#include "Style.h"
#include "Updates.h"
#include "KeyPlace.h"
#include "PanelFrame.h"

#include <algorithm>

namespace {

using lemus::style::mono;
namespace col = lemus::style::colours;

// What the plugin calls itself on screen (the plugin's registered name is unchanged).
const juce::String kProductName = "DNA-303";

const juce::String kAuthorNote =
    "Thank you to lemusdev.org for creating the foundation that made this build possible.\n\n"
    "My source code and presets are available through the link below, in my Dropbox. Updates and new presets will be posted there too.\n\n"
    "The goal is to optimize and expand the DNA-303, so take this build and mold it into whatever you like, with respect.\n\n"
    "If you like this plugin and would like to support future projects, a link to a financial outlet will be added in the future.\n\n"
    "Thank you for your interest in my plugin. Have fun! :)";
const juce::String kDisclaimer = "Machine names identify the original equipment and are trademarks of their owners. "
                                 "DNA-303 is not affiliated with or endorsed by them.";

constexpr int kRowHeight = 32;
constexpr int kDetailWidth = 330;
constexpr int kHeaderHeight = 64;
constexpr int kFooterHeight = 80;
constexpr int kYearWidth = 56, kStatusWidth = 170, kColumnGap = 12;

juce::String utf8(const char *s)
{
	return juce::String(juce::CharPointer_UTF8(s));
}

juce::String sizeText(size_t bytes)
{
	return bytes >= 1024 ? juce::String(bytes / 1024) + " KB" : juce::String(bytes) + " bytes";
}

// The year a machine came out, from the end of its description: "... (1981)".
juce::String yearOf(const lemus::MachineInfo &m)
{
	const auto d = m.description.trim();
	if (d.endsWithChar(')') && d.length() >= 6) {
		const auto y = d.substring(d.length() - 5, d.length() - 1);
		if (y.containsOnly("0123456789"))
			return y;
	}
	return {};
}

// Wrapped text: laid out at a width, drawn from the top of an area; returns its height.
juce::TextLayout layoutOf(const juce::String &text, const juce::Font &font, juce::Colour colour, float width)
{
	juce::AttributedString s;
	s.append(text, font, colour);
	juce::TextLayout l;
	l.createLayout(s, width);
	return l;
}

// A folder with the home folder as ~, so the part that matters fits.
// A pre-release plugin's stage, from its lemus_plugin(... STAGE ...): "beta" after its name in the
// bar and after its version in About, as the website shows it next to the download.
#ifndef LEMUS_STAGE
#define LEMUS_STAGE ""
#endif

juce::String shortPath(const juce::File &f)
{
	const auto home = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getFullPathName();
	const auto path = f.getFullPathName();
	return path.startsWith(home + juce::File::getSeparatorString()) ? "~" + path.substring(home.length()) : path;
}

// Makes `folder` the machine's ROM folder. The old one keeps the user's files, but not the blank
// artwork pack Lemus wrote there that nobody filled in: it'd look like the pack in use.
void changeRomFolder(const lemus::MachineInfo &machine, const juce::File &folder)
{
	const auto old = lemus::romfolder::location(machine.id);
	lemus::romfolder::setLocation(machine.id, folder);
	if (old != folder)
		lemus::romfolder::removeBlankArtwork(old, machine.artwork);
}

float drawWrapped(juce::Graphics &g, const juce::String &text, const juce::Font &font, juce::Colour colour, juce::Rectangle<float> area)
{
	const auto l = layoutOf(text, font, colour, area.getWidth());
	l.draw(g, area.withHeight(l.getHeight()));
	return l.getHeight();
}

// JUCE's own widgets (the search field, check boxes, call-out boxes) in the Lemus look.
class LemusLook final : public juce::LookAndFeel_V4 {
public:
	LemusLook()
	{
		lemus::style::colours::applyPixelSkin();
		setColour(juce::TextEditor::backgroundColourId, col::well);
		setColour(juce::TextEditor::textColourId, col::ink);
		setColour(juce::TextEditor::highlightColourId, col::selection);
		setColour(juce::TextEditor::highlightedTextColourId, col::ink);
		setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
		setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
		setColour(juce::CaretComponent::caretColourId, col::accent);
		setColour(juce::ScrollBar::thumbColourId, col::well);
		setColour(juce::ToggleButton::textColourId, col::inkSoft);
		setColour(juce::ToggleButton::tickColourId, col::accent);
		setColour(juce::ToggleButton::tickDisabledColourId, col::muted);
		setColour(juce::HyperlinkButton::textColourId, col::accent);
		setColour(juce::Label::textColourId, col::ink);
	}

	juce::Typeface::Ptr getTypefaceForFont(const juce::Font &f) override { return mono(f.getHeight(), f.isBold()).getTypefacePtr(); }

	// Square, black, with the same 2 px white border as the plugin's own menus.
	void drawCallOutBoxBackground(juce::CallOutBox &, juce::Graphics &g, const juce::Path &path, juce::Image &) override
	{
		const auto r = path.getBounds().getSmallestIntegerContainer();
		lemus::pixel::drawBox(g, r, 2, lemus::pixel::black, lemus::pixel::white);
	}
	int getCallOutBoxBorderSize(const juce::CallOutBox &) override { return 2; }

	void fillTextEditorBackground(juce::Graphics &g, int w, int h, juce::TextEditor &) override
	{
		g.setColour(col::well);
		g.fillRect(juce::Rectangle<float>(0, 0, float(w), float(h)));
	}
	void drawTextEditorOutline(juce::Graphics &, int, int, juce::TextEditor &) override {}
};

// A square pixel-style button: black with a 2 px edge, in the bar's pixel letters. Plain is grey
// (white on hover), Primary is a filled orange block, Outline takes a colour for its edge and letters.
class Pill final : public juce::Button {
public:
	enum class Kind { Plain, Primary, Outline };

	explicit Pill(const juce::String &text, Kind kind = Kind::Plain, juce::Colour tint = col::accent, float size = 12.0f)
		: Button(text), m_kind(kind), m_tint(tint), m_size(size)
	{
		setMouseCursor(juce::MouseCursor::PointingHandCursor);
	}

	int idealWidth() const { return lemus::pixel::textWidth(getButtonText(), 2, m_kind == Kind::Primary) + 28; }
	void setStyle(Kind kind, juce::Colour tint)
	{
		m_kind = kind;
		m_tint = tint;
		repaint();
	}

	void paintButton(juce::Graphics &g, bool over, bool down) override
	{
		namespace px = lemus::pixel;
		const bool on = isEnabled();
		juce::Colour fill = px::black, edge, text;
		if (m_kind == Kind::Primary && on) {
			fill = down ? m_tint.darker(0.25f) : over ? m_tint.brighter(0.15f) : m_tint;
			edge = fill;
			text = px::black;
		} else if (m_kind == Kind::Outline) {
			fill = (over || down) && on ? px::hover : px::black;
			edge = on ? m_tint : px::grey;
			text = edge;
		} else {
			fill = (over || down) && on ? px::hover : px::black;
			edge = on ? (over || down ? px::white : px::grey) : juce::Colour(0xff4a4a4a);
			text = on ? px::white : px::grey;
		}
		px::drawBox(g, getLocalBounds(), 2, fill, edge);
		px::drawFit(g, getButtonText(), getLocalBounds().reduced(6, 0), 2, m_kind == Kind::Primary, text, true);
	}

private:
	Kind m_kind;
	juce::Colour m_tint;
	float m_size;
};

// A check box with its label, in the Lemus look.
class Check final : public juce::Button {
public:
	explicit Check(const juce::String &text) : Button(text)
	{
		setClickingTogglesState(true);
		setMouseCursor(juce::MouseCursor::PointingHandCursor);
	}

	void paintButton(juce::Graphics &g, bool over, bool) override
	{
		namespace px = lemus::pixel;
		const auto box = getLocalBounds().removeFromLeft(getHeight()).withSizeKeepingCentre(16, 16);
		px::drawBox(g, box, 2, getToggleState() ? px::warn : over ? px::hover : px::black, getToggleState() ? px::warn : px::white);
		g.setColour(col::inkSoft);
		g.setFont(mono(12.5f));
		g.drawText(getButtonText(), getLocalBounds().withTrimmedLeft(getHeight() + 4), juce::Justification::centredLeft, true);
	}
};

// A machine in the picker, with what the ROM folder has for it.
struct Entry {
	const lemus::MachineInfo *info = nullptr;
	std::vector<lemus::RomSpec> missing; // its ROMs the folder doesn't have, optional ones included
	bool artwork = false;                 // its artwork pack is there

	bool loadable() const { return !LemusProcessor::anyRequired(missing); }
	bool found(const lemus::RomSpec &r) const
	{
		return std::none_of(missing.begin(), missing.end(), [&](const lemus::RomSpec &m) { return m.name == r.name; });
	}
	const lemus::RomSpec *firstRequired() const
	{
		for (const auto &r : missing)
			if (!r.optional)
				return &r;
		return nullptr;
	}
	juce::String status() const
	{
		if (!loadable())
			return "[ ] needs ROM";
		for (const auto &r : missing)
			if (r.optional)
				return "[~] " + (r.mode.isNotEmpty() ? r.mode.toLowerCase() : "without " + r.name);
		return utf8("[\xe2\x9c\x93] ready");
	}
	juce::Colour statusColour() const { return !loadable() ? col::muted : missing.empty() ? col::ok : col::warn; }
};

// The picker's table columns in a row's area: name, year, ROM status.
struct Columns {
	juce::Rectangle<int> name, year, status;
};

Columns columnsIn(juce::Rectangle<int> row)
{
	Columns c;
	c.status = row.removeFromRight(kStatusWidth);
	row.removeFromRight(kColumnGap);
	c.year = row.removeFromRight(kYearWidth);
	row.removeFromRight(kColumnGap);
	c.name = row;
	return c;
}

// The rows of the picker's table (in a viewport): click selects, double-click loads.
class MachineList final : public juce::Component {
public:
	std::function<void(int)> onSelect;
	std::function<void()> onLoad;

	void setEntries(std::vector<const Entry *> entries, int selected)
	{
		m_entries = std::move(entries);
		m_selected = selected;
		setSize(getWidth(), juce::jmax(1, int(m_entries.size())) * kRowHeight);
		repaint();
	}

	void select(int i)
	{
		m_selected = i;
		repaint();
		auto *view = findParentComponentOfClass<juce::Viewport>();
		if (i >= 0 && view != nullptr) {
			const auto r = rowBounds(i);
			const int top = view->getViewPositionY();
			if (r.getY() < top)
				view->setViewPosition(0, r.getY());
			else if (r.getBottom() > top + view->getViewHeight())
				view->setViewPosition(0, r.getBottom() - view->getViewHeight());
		}
	}

	void paint(juce::Graphics &g) override
	{
		if (m_entries.empty()) {
			g.setColour(col::muted);
			g.setFont(mono(14.0f));
			g.drawText("No machine matches.", getLocalBounds().withTrimmedLeft(20), juce::Justification::centredLeft, false);
			return;
		}
		for (int i = 0; i < int(m_entries.size()); ++i) {
			const auto &e = *m_entries[size_t(i)];
			const auto r = rowBounds(i);
			if (i == m_selected || i == m_hover) {
				g.setColour(i == m_selected ? col::selection : col::ink.withAlpha(0.06f));
				g.fillRoundedRectangle(r.toFloat(), 6.0f);
			}
			const auto c = columnsIn(r.reduced(12, 0));
			const bool on = e.loadable();
			g.setFont(mono(14.0f, i == m_selected));
			g.setColour(on ? col::ink : col::inkSoft);
			g.drawText(e.info->name, c.name, juce::Justification::centredLeft, true);
			g.setFont(mono(14.0f));
			g.setColour(on ? col::inkSoft : col::muted);
			g.drawText(yearOf(*e.info), c.year, juce::Justification::centredLeft, false);
			g.setColour(e.statusColour());
			g.drawText(e.status(), c.status, juce::Justification::centredLeft, true);
		}
	}

	void mouseDown(const juce::MouseEvent &e) override
	{
		const int i = rowAt(e.y);
		if (i >= 0 && onSelect)
			onSelect(i);
	}
	void mouseDoubleClick(const juce::MouseEvent &e) override
	{
		if (rowAt(e.y) >= 0 && onLoad)
			onLoad();
	}
	void mouseMove(const juce::MouseEvent &e) override { setHover(rowAt(e.y)); }
	void mouseExit(const juce::MouseEvent &) override { setHover(-1); }

private:
	juce::Rectangle<int> rowBounds(int i) const { return {8, i * kRowHeight, getWidth() - 16, kRowHeight}; }
	int rowAt(int y) const
	{
		const int i = y / kRowHeight;
		return y >= 0 && i < int(m_entries.size()) ? i : -1;
	}
	void setHover(int i)
	{
		if (i != m_hover) {
			m_hover = i;
			repaint();
		}
	}

	std::vector<const Entry *> m_entries;
	int m_selected = -1, m_hover = -1;
};

// The search field: typing filters, the arrow keys move through the list, Return loads.
class SearchField final : public juce::TextEditor {
public:
	std::function<void(int)> onArrow;
	bool keyPressed(const juce::KeyPress &key) override
	{
		if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey) {
			if (onArrow)
				onArrow(key == juce::KeyPress::upKey ? -1 : 1);
			return true;
		}
		return TextEditor::keyPressed(key);
	}
};

// The About box: the host and machine, its licence, the machine's notes, the disclaimer, links to
// the website and the source, and the update-check switch.
// MENU > SOUND TIPS: plain starting points for pads, percussion and finding a timbre.
class TipsBox final : public juce::Component {
public:
	explicit TipsBox(const juce::String &text = tipsText())
	{
		setLookAndFeel(&m_look.get());
		// Same look as the ROM and About pages: a bold heading, the text under it in the softer ink.
		const auto lines = juce::StringArray::fromLines(text);
		bool afterHeading = false;
		for (const auto &l : lines) {
			if (l.isEmpty()) {
				if (!m_blocks.empty() && !m_blocks.back().heading)
					m_blocks.back().gap = 14;
				continue;
			}
			const bool heading = l == l.toUpperCase() && !l.startsWithChar('-') && !l.containsChar('.') && !juce::CharacterFunctions::isDigit(l[0]);
			if (heading || !afterHeading || m_blocks.empty() || m_blocks.back().heading) {
				m_blocks.push_back({l, heading, heading ? 6 : 0});
			} else {
				m_blocks.back().text += "\n" + l;
			}
			afterHeading = !heading;
			if (heading)
				afterHeading = false;
		}
		float y = kPad;
		for (const auto &bl : m_blocks)
			y += layoutOf(bl.text, bl.heading ? mono(15.0f, true) : mono(13.0f), bl.heading ? col::ink : col::inkSoft, float(kWidth)).getHeight() + float(bl.gap);
		setSize(kWidth + 2 * kPad, int(std::ceil(y)) + kPad);
	}
	~TipsBox() override { setLookAndFeel(nullptr); }
	void paint(juce::Graphics &g) override
	{
		float y = kPad;
		for (const auto &bl : m_blocks)
			y += drawWrapped(g, bl.text, bl.heading ? mono(15.0f, true) : mono(13.0f), bl.heading ? col::ink : col::inkSoft, {float(kPad), y, float(kWidth), 2000.0f}) + float(bl.gap);
	}

private:
public:
	static juce::String historyText()
	{
		return juce::String(
		    "A SHORT HISTORY OF ACID\n"
		    "How a small bass machine from Japan became the sound of a movement.\n\n"
		    "MADE IN JAPAN\n"
		    "The TB-303 Bass Line was built by Roland in Japan and released in 1981. Tadao Kikumoto, who later also designed the TR-909 drum machine, designed it. Roland sold it as a computerised bass machine: a small box to play bass lines for musicians without a bass player, at about 395 US dollars.\n"
		    "Inside, it has a single oscillator that makes a sawtooth or square wave, a 24 dB per octave low-pass filter shaped by an envelope generator, and a built-in sequencer for programming the notes. It was discontinued in 1984.\n"
		    "It did not do what Roland intended. Its sound was too unlike a real bass guitar, so bass players did not want it, and the American version had no English manual, which made programming hard. Cheap second-hand units soon reached young electronic musicians, who heard in that unrealistic, resonant squelch exactly what they were looking for.\n"
		    "Roland has since returned to the design with the TB-3 Touch Bassline (2014) and the miniature TB-03 (2017), and other makers have built their own versions. Behringer's TD-3 appeared in 2019.\n\n"
		    "CHICAGO, 1985-1988\n"
		    "Acid house grew out of Chicago house in the mid-1980s. Phuture (Nathan DJ Pierre Jones, Earl Spanky Smith Jr. and Herbert Herb J Jackson) is credited with the first use of the TB-303 in house music. Their 12-minute track Acid Tracks was played by DJ Ron Hardy at the Music Box and released on Trax Records in 1987. Turning the filter knobs live made the sound sweep and squeal over a steady drum machine beat. By 1988 Chicago house sales had fallen sharply.\n\n"
		    "THE UK, 1987-1990\n"
		    "Acid house crossed to Britain in 1987. Shoom opened in London in November 1987 (Danny and Jenny Rampling) and Trip followed in June 1988 (Nicky Holloway). Clubs such as Future, Spectrum and The Haçienda in Manchester helped it grow. From the summer of 1988 into 1989 it became the Second Summer of Love: weekly gatherings that spread from London to towns such as Blackburn and Nottingham, with the squelching 303 bass and loud, repetitive beats at the centre. Acid tracks reached the UK charts, among them Stakker Humanoid in November 1988.\n"
		    "The tabloids turned against the scene from late 1988. The Entertainments (Increased Penalties) Act of early 1990 raised the fine for an unlicensed party from 2,000 to 20,000 pounds and allowed prison terms. About 8,000 people attended the Freedom to Party rally in Trafalgar Square on 27 January 1990.\n\n"
		    "GERMANY, 1988 ONWARD\n"
		    "Acid house reached Germany in 1988. In Berlin the first UFO party was held that year in an apartment basement under a strobe light, organised by Dimitri Hegemann and Achim Kohlberger, who also ran Fischbüro and Radio Mars. In Frankfurt, Omen opened as a high-tech disco. Imports came through shops such as Hard Wax in Kreuzberg.\n"
		    "Acid mixed with industrial and house elements into a harder techno-house. After reunification, East and West Berlin met at the new raves. Tresor opened in March 1991 in a former bank vault and became the symbol of Berlin techno, with clubs such as Planet, Walfisch, Bunker and Elektro following.\n\n"
		    "WHY IT STILL MATTERS\n"
		    "The TB-303 sound runs through house, techno, trance, breakbeat and today's electronic music. Many producers still build a track around one squelching, sliding bass line.\n\n"
		    "");
	}
	static juce::String tipsText()
	{
		return juce::String(
		    "SOUND TIPS\n"
		    "Starting points for common sounds. Every control named here is on the panel, or in the MODS drawer where it says so. Treat the settings as a first move, then adjust by ear.\n\n"
		    "FIND A TIMBRE FAST (DRONE + RANDOM PATCH)\n"
		    "1. Switch DRONE on and hold a note, or play one. The voice keeps sounding without the key.\n"
		    "2. Press RANDOM PATCH repeatedly. Each press loads a new sound while the note keeps playing, so you audition timbres without stopping.\n"
		    "3. REGULAR is the balanced setting, SAFE stays conservative, WILD goes to the extremes.\n"
		    "4. When one sounds right, switch DRONE off and shape it with the knobs: CUT OFF, RESONANCE, ENV MOD, DECAY and the rest.\n"
		    "5. Save it as a preset from the preset field.\n\n"
		    "CLASSIC ACID BASS\n"
		    "- WAVEFORM: SAW is bright and harsh, SQR is hollower and rounder. Try both before touching the filter.\n"
		    "- RESONANCE around two thirds up gives the squelch. Higher rings or whistles.\n"
		    "- Start with CUT OFF low, then shape the movement with ENV MOD and DECAY. The bouncing filter sweep on each note is the sound.\n"
		    "- ACCENT raises the volume and the filter depth on accented notes. Chained accents build up and ramp.\n"
		    "- SLIDE glides one note into the next. Slide into a note an octave up or down for the typical acid bends.\n"
		    "- Distortion, then a little delay (and a touch of reverb in your DAW) finishes it. DIST has its own curves: TUBE, TRANSISTOR, ASYM and FOLD.\n"
		    "- Keep the pattern simple. Add only one or two flourishes, such as a tie, a slide or an octave jump.\n\n"
		    "SHAPING ANY SOUND\n"
		    "- Thicken a sound by adding the sub oscillator an octave down (SUB LEVEL, SUB OCTAVE).\n"
		    "- Lengthen the release (REL) to turn a short stab into a longer lead. Lengthen both attack and release to turn a bass into a pad. Shorten them to go back.\n"
		    "- FILTER MODE: LP is the classic. BP or HP thin the sound out, and a band-pass gives a telephone-like tone.\n"
		    "- LFOs add movement: vibrato on the oscillator (LFO DEST VCO), a slow filter sweep (VCF), tremolo (VCA).\n"
		    "- Add delay early while you design a sound. It brings almost any patch to life.\n"
		    "- Change one control at a time and listen. Large changes come mostly from CUT OFF, RESONANCE and the envelopes.\n\n"
		    "POLYPHONIC SOUNDS (POLY ON)\n"
		    "Switch POLY on and set COUNT to 2, 3 or 4 voices. Each key you hold plays its own voice with the same patch.\n"
		    "- Chords and stabs: SAW, RESONANCE low, DECAY short, ENV MOD moderate. Play 3-4 note chords for house and techno stabs.\n"
		    "- String-style pad: SAW with UNISON and SPREAD, S ATK up, REL long, RESONANCE low, CUT OFF mid. Add a slow LFO on the filter for movement.\n"
		    "- Brass-style swell: SAW, S ATK medium, ATK DEST BOTH so the filter opens with the volume, a little DECAY and ENV MOD.\n"
		    "- Electric-piano style: SQR or SUB with a little FM, short DECAY, moderate ENV MOD, medium REL. Play it softly with VEL (velocity) turned up.\n"
		    "- Pluck or harp: short DECAY and REL, ENV MOD up, RESONANCE low. Play it in the upper octaves. Add delay.\n"
		    "- Bell and glass tones: raise FM, use high notes, a short envelope and a longer REL. Add the delay for a shimmer.\n"
		    "- Organ-style tone: SQR with the sub oscillator on (SUB LEVEL up), no envelope movement (ENV MOD low, DECAY long), REL short.\n"
		    "- Warm analog-style lead: SAW with a little UNISON, a gentle vibrato from LFO DEST VCO and SLIDE on for gliding notes. Keep POLY off for a mono lead.\n"
		    "- Arpeggio: ARP (MODS > SOUND) on, hold a chord and choose UP, DOWN, UP-DOWN or RANDOM. With ENV LOOP a held chord pulses and sweeps.\n"
		    "- Drone and texture beds: DRONE on, POLY on, a long REL and a slow LFO. Layer the sub oscillator an octave down for weight.\n"
		    "- Microtonal and world chords: choose a MICRO TUNING (RAST, BAYATI, just intonation) and play chords in it. PATTERN SCALE (Hijaz, Egyptian) matches.\n"
		    "- Classic 5-voice polysynth sounds (Prophet-5 style pads, brass and strings) can be approximated with four voices: keep chords to four notes and add UNISON and the delay for width.\n"
		    "- Keep CPU in mind: every voice costs CPU, so use the fewest voices the part needs.\n\n"
		    "PADS AND LONG, SOFT SOUNDS\n"
		    "- S ATK (soft attack) up: each note fades in instead of starting at full level.\n"
		    "- REL (VCA release) up: the sound rings on after the key is let go.\n"
		    "- DECAY long and ENV MOD moderate: the filter opens and closes slowly.\n"
		    "- RESONANCE low, CUT OFF mid: smooth and warm rather than sharp.\n"
		    "- Add UNISON and SPREAD for a wider body, the delay for space, and SLIDE or POLY to play chords.\n"
		    "- ATK DEST set to BOTH lets the attack swell the filter as well as the volume.\n"
		    "- ENV LOOP (MODS > ENVELOPES) restarts the envelopes while a note is held, at a tempo rate or once per LFO 1 or LFO 2 cycle: a slow rate gives a breathing, evolving pad.\n\n"
		    "PERCUSSIVE SOUNDS WITH THE PITCH ENVELOPE\n"
		    "- M PITCH (main pitch envelope) away from centre: each note starts higher or lower and falls to its pitch. A large amount on a low note makes a kick or a tom.\n"
		    "- S.PITCH does the same for the sub oscillator, so both can drop together.\n"
		    "- Keep DECAY and REL short so the note stops quickly. ACCENT adds punch on accented steps.\n"
		    "- Low CUT OFF with ENV MOD up gives a quick filter snap. A touch of RESONANCE rings like a tuned drum.\n"
		    "- DIST adds weight. Try it before the filter (PRE) for a fat kick or after it (POST) for a harder edge.\n"
		    "- Higher notes with a short envelope and a little FM give clicks, blips and tonal percussion.\n\n"
		    "TRIGGER RANDOM PATCH AND RANDOM SELECT FROM YOUR DAW\n"
		    "Both buttons are also plugin parameters, named Randomize Patch and Random Select, so the DAW can press them for you.\n"
		    "- Map them to a MIDI key, a pad or a controller button (in Ableton, Configure the plugin and use MIDI Map), then pick sounds from the keyboard while you play or record.\n"
		    "- Or automate them: a brief on-off pulse on the parameter in the DAW's automation lane triggers one new patch or preset. Each rise from off to on is one press.\n"
		    "- Combined with DRONE, a held note and a mapped key lets you audition sounds hands-free.\n"
		    "- Record the result, or save a preset you like before the next press: the previous sound is replaced.\n\n"
		    "PLAYING AND VARIATION\n"
		    "- ARP (MODS > SOUND) plays the keys you hold as an arpeggio, at the tempo and DIV of the sequencer. No host sequencer is needed.\n"
		    "- PATTERN SCALE (MODS drawer) sets the notes the RANDOM, WILD and SAFE pattern buttons draw from: minor, Dorian, Phrygian, Egyptian and more.\n"
		    "- MICRO TUNING (MODS > SOUND, and MENU > TUNING) retunes every note: just intonation, Arabic quarter-tone sets, or your own .scl / .tun file.\n"
		    "- The panel DIV switch changes the pattern speed against the tempo: 1/4, 1/2, triplet, normal, dotted or double.\n\n"
		    "GETTING THE MOST FROM YOUR CPU\n"
		    "- QUALITY (top bar): ECO is the lightest, NORMAL is the reference sound, HIGH costs the most. BOUNCE plays like NORMAL and switches to HIGH while your DAW exports, so the final render gets the best quality at no cost while you play.\n"
		    "- POLY runs several voices at once, so it costs several times a single voice. Use the COUNT slider to keep only the voices you need (2 or 3 instead of 4).\n"
		    "- DRONE itself is cheap. The cost of DRONE with POLY comes from every voice sounding all the time.\n"
		    "- UNISON stacks copies of the oscillator, so a smaller voice count (and SMOOTH off) saves CPU.\n"
		    "- SMOOTH adds a little CPU while a harsh source (SID, hard sync, FOLD distortion, a user wave) is on, and cleans up its aliasing. Leave it off while composing and turn it on to finish.\n"
		    "- Switching SMOOTH, POLY or QUALITY re-settles each voice over a fraction of a second, so make those changes between notes.\n"
		    "- Freeze or bounce a track in your DAW once you like the sound. That frees the CPU for the next one.\n"
		    "- Raise the DAW's audio buffer size while mixing, and lower it only while recording.\n\n"
		    "Sources: MusicRadar, The producer's guide to the Roland TB-303; MusicRadar, 9 easy sound-tweaking tips for any synth.\n");
	}
private:
	static constexpr int kWidth = 520, kPad = 14;
	struct Block { juce::String text; bool heading; int gap; };
	std::vector<Block> m_blocks;
	juce::SharedResourcePointer<LemusLook> m_look;
};

class AboutBox final : public juce::Component {
public:
	AboutBox(const lemus::MachineInfo &m, const juce::String &notes)
	{
		setLookAndFeel(&m_look.get());
		const auto folder = lemus::romfolder::location(m.id);
		m_text = kProductName + " " + JucePlugin_VersionString + (juce::String(LEMUS_STAGE).isNotEmpty() ? " " LEMUS_STAGE : "") + "\n" + m.name + " emulation (" + m.description + ")\nFree software under the GNU AGPLv3.\n\n" +
		         "ROM folder: " + shortPath(folder) + "\n\n" + (notes.isNotEmpty() ? notes + "\n\n" : juce::String()) + kDisclaimer + "\n\n" + kAuthorNote;

		// The ROM folder holds the ROMs and the artwork packs, wherever it is.
		m_folder.setButtonText("Show ROM folder");
		m_folder.onClick = [folder] {
			if (folder == lemus::romfolder::defaultLocation())
				folder.createDirectory();
			if (folder.isDirectory())
				folder.revealToUser();
		};
		m_links.add(&m_folder);

		const juce::String site = LEMUS_SITE;
		m_site.setButtonText(site.fromFirstOccurrenceOf("://", false, false));
		m_site.setURL(juce::URL(site));
		m_support.setButtonText("Help and support");
		m_support.setURL(juce::URL(site + "/support"));
		m_forum.setButtonText("Forum");
		m_forum.setURL(juce::URL(LEMUS_FORUM));
		m_source.setButtonText("source code, presets and more.");
		m_source.setURL(juce::URL("https://www.dropbox.com/scl/fo/qp0dc1lxyo3xgitd418wh/AKu6B9lqZ1PpGaItNjfChBM?rlkey=1agsn0mr0yxmqnekvd763l1gp&st=ppp4mb2b&dl=0"));
		m_links.addArray({&m_source});
		for (auto *b : m_links) {
			b->setFont(mono(13.0f), false, juce::Justification::centredLeft);
			addAndMakeVisible(*b);
		}

		m_art = juce::PNGImageFormat::loadFrom(dna_about_art::kPng, size_t(dna_about_art::kPngSize));
		m_textHeight = int(std::ceil(layoutOf(m_text, mono(13.0f), col::ink, float(kWidth)).getHeight())) + 12;
		setSize(kWidth + 2 * kPad, m_textHeight + juce::jmax(m_links.size() * 22 + 4, kArtSize) + 2 * kPad);
	}
	~AboutBox() override { setLookAndFeel(nullptr); }

	void paint(juce::Graphics &g) override
	{
		drawWrapped(g, m_text, mono(13.0f), col::ink, getLocalBounds().reduced(kPad).toFloat());
		// The DNA helix fills the empty right side beside the links.
		if (m_art.isValid()) {
			const auto area = juce::Rectangle<int>(getWidth() - kPad - kArtSize, getHeight() - kPad - kArtSize, kArtSize, kArtSize);
			g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
			g.drawImage(m_art, area.toFloat(), juce::RectanglePlacement::centred);
		}
	}

	void resized() override
	{
		auto b = getLocalBounds().reduced(kPad);
		b.removeFromTop(m_textHeight);
		for (auto *l : m_links)
			l->setBounds(b.removeFromTop(22).withWidth(240).withTrimmedLeft(-4));
	}

private:
	static constexpr int kWidth = 380, kPad = 14, kArtSize = 150;
	juce::SharedResourcePointer<LemusLook> m_look;
	juce::Image m_art;
	juce::String m_text;
	juce::HyperlinkButton m_folder, m_guide, m_site, m_support, m_forum, m_licences, m_source;
	juce::Array<juce::HyperlinkButton *> m_links; // in the order shown
	int m_textHeight = 0;
};

// Saving the instance's state to a file and loading one: the standalone app's Options menu uses
// the same files, so what was made there opens in a session, and the other way round.
class StatePopover final : public juce::Component {
public:
	explicit StatePopover(LemusProcessor &proc) : m_proc(proc)
	{
		setLookAndFeel(&m_look.get());
		m_save.onClick = [this] { confirmReset(false); choose(true); };
		m_load.onClick = [this] { confirmReset(false); choose(false); };
		m_reset.onClick = [this] { confirmReset(!m_confirming); };
		m_resetYes.onClick = [this] { reset(); };
		m_resetNo.onClick = [this] { confirmReset(false); };
		for (auto *b : {&m_save, &m_load, &m_reset})
			addAndMakeVisible(b);
		addChildComponent(m_resetYes);
		addChildComponent(m_resetNo);
		relayout();
	}
	~StatePopover() override { setLookAndFeel(nullptr); }

	void paint(juce::Graphics &g) override { layout(&g); }

	void resized() override
	{
		auto row = juce::Rectangle<int>(kPad, m_buttonsY, kWidth, 32);
		m_save.setBounds(row.removeFromLeft(m_save.idealWidth()));
		row.removeFromLeft(8);
		m_load.setBounds(row.removeFromLeft(m_load.idealWidth()));
		m_reset.setBounds(row.removeFromRight(m_reset.idealWidth()));
		auto confirm = juce::Rectangle<int>(kPad, m_confirmY, kWidth, 32);
		m_resetYes.setBounds(confirm.removeFromLeft(m_resetYes.idealWidth()));
		confirm.removeFromLeft(8);
		m_resetNo.setBounds(confirm.removeFromLeft(m_resetNo.idealWidth()));
	}

private:
	static constexpr int kWidth = 380, kPad = 14;

	// Draws (with g) or only measures (without); sets where the buttons go and returns the height.
	int layout(juce::Graphics *g)
	{
		const float w = float(kWidth), ox = float(kPad);
		float y = float(kPad);
		auto text = [&](const juce::String &s, const juce::Font &f, juce::Colour c) {
			const auto l = layoutOf(s, f, c, w);
			if (g != nullptr)
				l.draw(*g, {ox, y, l.getWidth(), l.getHeight()});
			return l.getHeight();
		};
		const auto *info = m_proc.machine();
		const juce::String name = info != nullptr ? info->name : juce::String("machine");
		y += text("Save, load or reset the state", mono(15.0f, true), col::ink) + 8;
		y += text("Everything the session keeps of the " + name +
		              ", its memory included. The standalone app's Options menu saves and loads the same files.",
		          mono(13.0f), col::inkSoft) +
		     14;
		m_buttonsY = int(y);
		y += 32;
		if (m_confirming) {
			y += 14;
			y += text("Reset the " + name + " to a new instance? Its memory goes back to what a new one holds, and every "
			              "control and setting to its default. Save the state first to keep it.",
			          mono(13.0f), col::warn) +
			     10;
			m_confirmY = int(y);
			y += 32;
		}
		if (m_status.isNotEmpty()) {
			y += 12;
			y += text(m_status, mono(12.0f), m_failed ? col::warn : col::ok);
		}
		return int(std::ceil(y)) + kPad;
	}

	void relayout()
	{
		setSize(kWidth + 2 * kPad, layout(nullptr));
		resized();
		repaint();
	}

	void confirmReset(bool on)
	{
		m_confirming = on;
		m_status.clear();
		m_resetYes.setVisible(on);
		m_resetNo.setVisible(on);
		relayout();
	}

	void reset()
	{
		const juce::String name = m_proc.machine() != nullptr ? m_proc.machine()->name : juce::String("machine");
		auto safe = juce::Component::SafePointer<StatePopover>(this);
		const bool done = m_proc.resetMachine();
		if (safe == nullptr) // the new machine's editor can take this pop-up with it
			return;
		confirmReset(false);
		m_failed = !done;
		m_status = done ? utf8("\xe2\x9c\x93 Reset: the ") + name + " as a new instance."
		                : "Couldn't reset: the " + name + "'s ROMs aren't in the ROM folder.";
		relayout();
	}

	void choose(bool save)
	{
		// From the last file saved or loaded; at first, the documents folder.
		const auto last = lemus::settings()->getValue("stateFile");
		const auto from = last.isNotEmpty() && juce::File::isAbsolutePath(last) ? juce::File(last)
		                                                                       : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
		m_chooser = std::make_unique<juce::FileChooser>(save ? "Save the state" : "Load a saved state", from);
		const int flags = save ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting
		                       : juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
		m_chooser->launchAsync(flags, [save, safe = juce::Component::SafePointer<StatePopover>(this)](const juce::FileChooser &fc) {
			const auto file = fc.getResult();
			if (safe == nullptr || file == juce::File())
				return;
			const auto error = save ? safe->m_proc.saveStateTo(file) : safe->m_proc.loadStateFrom(file);
			if (error.isEmpty()) {
				auto s = lemus::settings();
				s->setValue("stateFile", file.getFullPathName());
				s->saveIfNeeded();
			}
			if (safe == nullptr) // a load that changed the machine can take the editor with it
				return;
			safe->m_failed = error.isNotEmpty();
			safe->m_status = error.isNotEmpty() ? error : utf8("\xe2\x9c\x93 ") + (save ? "Saved " : "Loaded ") + shortPath(file) + ".";
			safe->relayout();
		});
	}

	LemusProcessor &m_proc;
	juce::SharedResourcePointer<LemusLook> m_look;
	juce::String m_status;
	bool m_failed = false;
	Pill m_save{utf8("Save to file\xe2\x80\xa6")}, m_load{utf8("Load from file\xe2\x80\xa6"), Pill::Kind::Primary};
	Pill m_reset{utf8("Reset\xe2\x80\xa6")}, m_resetYes{"Reset", Pill::Kind::Outline, col::warn}, m_resetNo{"Cancel"};
	std::unique_ptr<juce::FileChooser> m_chooser;
	bool m_confirming = false;
	int m_buttonsY = 0, m_confirmY = 0;
};

// A pop-up's content, scrolled when it's taller than `maxHeight` (a small window), following the
// content's size as it changes.
class Scroller final : public juce::Component, private juce::ComponentListener {
public:
	Scroller(std::unique_ptr<juce::Component> content, int maxHeight) : m_content(std::move(content)), m_max(juce::jmax(160, maxHeight))
	{
		m_view.setViewedComponent(m_content.get(), false);
		m_view.setScrollBarsShown(true, false);
		m_view.setScrollBarThickness(8);
		addAndMakeVisible(m_view);
		m_content->addComponentListener(this);
		fit();
	}
	~Scroller() override { m_content->removeComponentListener(this); }
	void resized() override { m_view.setBounds(getLocalBounds()); }

private:
	void componentMovedOrResized(juce::Component &, bool, bool wasResized) override
	{
		if (wasResized)
			fit();
	}
	void fit()
	{
		const bool scrolls = m_content->getHeight() > m_max;
		setSize(m_content->getWidth() + (scrolls ? m_view.getScrollBarThickness() : 0), juce::jmin(m_content->getHeight(), m_max));
	}

	std::unique_ptr<juce::Component> m_content;
	juce::Viewport m_view;
	int m_max;
};

// The ROMs pill's pop-up: the ROM folder (shown, changed, read again) and everything the machine
// takes from it, each with its full path: its ROMs, found or not (with what to look for), and its
// artwork, a file per place (named after the plugin and the place, anywhere in the folder), each
// place with its file's name and size. Opening it reads the artwork again, as Rescan does, so files
// added since the machine loaded show at once. While the machine runs without an optional ROM it
// says so first; Rescan then reloads the machine with the ROM, keeping the session.
class RomsPopover final : public juce::Component {
public:
	RomsPopover(LemusProcessor &proc, std::function<void(const juce::String &)> onReloaded)
		: m_proc(proc), m_info(*proc.machine()), m_onReloaded(std::move(onReloaded))
	{
		setLookAndFeel(&m_look.get());
		m_show.onClick = [this] {
			const auto folder = lemus::romfolder::location(m_info.id);
			if (folder.isDirectory() || (folder == lemus::romfolder::defaultLocation() && folder.createDirectory()))
				folder.startAsProcess();
		};
		m_showArt.onClick = [this] {
			const auto folder = lemus::romfolder::location(m_info.id);
			const auto dir = lemus::romfolder::placeFolder(folder, m_info.artwork);
			// Files named after the plugin go in the ROM folder: no artwork folder is made for them.
			if (m_info.artwork.plugin.isNotEmpty() && !dir.isDirectory())
				return m_show.onClick();
			if ((folder.isDirectory() || folder == lemus::romfolder::defaultLocation()) && dir.createDirectory())
				dir.startAsProcess();
		};
		m_change.onClick = [this] { chooseFolder(); };
		m_rescan.onClick = [this] { rescan(); };
		for (auto *b : {&m_show, &m_change, &m_rescan})
			addAndMakeVisible(*b);
		addChildComponent(m_showArt);
		m_showArt.setVisible(!m_info.artwork.places.empty());
		m_proc.reloadArtwork();
		refresh();
	}
	~RomsPopover() override { setLookAndFeel(nullptr); }

	void paint(juce::Graphics &g) override { layout(&g); }

	void resized() override
	{
		auto row = juce::Rectangle<int>(kPad, m_buttonsY, kWidth, 28);
		m_rescan.setBounds(row.removeFromRight(m_rescan.idealWidth()));
		row.removeFromRight(8);
		m_change.setBounds(row.removeFromRight(m_change.idealWidth()));
		row.removeFromRight(8);
		m_show.setBounds(row.removeFromRight(m_show.idealWidth()));
		m_showArt.setBounds(kPad + kWidth - m_showArt.idealWidth(), m_showArtY, m_showArt.idealWidth(), 28);
	}

private:
	static constexpr int kWidth = 600, kPad = 16;

	struct Line {
		juce::String title, about, status;
		juce::Colour colour;
	};

	// Draws (with g) or only measures (without); sets where the buttons go and returns the height.
	int layout(juce::Graphics *g)
	{
		const float w = float(kWidth), ox = float(kPad);
		float y = float(kPad);
		auto text = [&](const juce::String &s, const juce::Font &f, juce::Colour c) {
			const auto l = layoutOf(s, f, c, w);
			if (g != nullptr)
				l.draw(*g, {ox, y, l.getWidth(), l.getHeight()});
			return l.getHeight();
		};
		// A section's rule and name, with its buttons on the right of the same line (at *buttonsY).
		auto heading = [&](const juce::String &s, int *buttonsY) {
			if (g != nullptr) {
				g->setColour(col::rule);
				g->fillRect(juce::Rectangle<float>(ox, y, w, 1));
			}
			y += 12;
			if (buttonsY != nullptr)
				*buttonsY = int(y);
			if (buttonsY != nullptr) {
				y += 7; // the name in the middle of its buttons' line
				text(s.toUpperCase(), mono(11.0f, true).withExtraKerningFactor(0.08f), col::muted);
				y += 21 + 10;
			} else {
				y += text(s.toUpperCase(), mono(11.0f, true).withExtraKerningFactor(0.08f), col::muted) + 10;
			}
		};
		auto lines = [&](const std::vector<Line> &ls) {
			for (const auto &l : ls) {
				y += text(l.title, mono(13.0f, true), col::ink) + 2;
				if (l.about.isNotEmpty())
					y += text(l.about, mono(12.0f), col::muted) + 2;
				y += text(l.status, mono(12.0f), l.colour) + 12;
			}
		};

		const auto without = m_proc.romsWithout();
		if (!without.empty()) {
			const auto &first = without.front();
			y += text(m_info.name + " is in " + (first.mode.isNotEmpty() ? first.mode.toLowerCase() : "a reduced mode"), mono(15.0f, true), col::ink) + 6;
			y += text("It's running without its " + first.what + ": " + first.without + ". DNA-303 ships no ROMs; it uses your own dump.", mono(13.0f),
			          col::inkSoft) +
			     14;
		} else {
			y += text("ROMs", mono(15.0f, true), col::ink) + 6;
			y += text("DNA-303 ships no ROMs: the " + m_info.name + " uses yours, from your ROM folder.", mono(13.0f), col::inkSoft) + 14;
		}

		heading("ROM folder", &m_buttonsY);
		{
			const auto l = layoutOf(shortPath(lemus::romfolder::location(m_info.id)), mono(12.0f), col::ink, w - 24);
			const juce::Rectangle<float> box(ox, y, w, l.getHeight() + 14);
			if (g != nullptr) {
				g->setColour(col::well);
				g->fillRoundedRectangle(box, 8.0f);
				l.draw(*g, box.reduced(12, 7));
			}
			y += box.getHeight() + 16;
		}

		if (!m_roms.empty()) {
			heading("ROMs", nullptr);
			lines(m_roms);
			if (m_romMissing)
				y += text("Put it in your ROM folder, loose or in a zip (MAME's sets work as they are). Any file name will do.", mono(12.0f), col::inkSoft) +
				     14;
		}
		if (false && m_info.artwork.name.isNotEmpty()) { // no panel artwork to add: nothing to explain here
			const auto &spec = m_info.artwork;
			const auto maker = m_info.name.upToFirstOccurrenceOf(" ", false, false);
			heading("Artwork", spec.places.empty() ? nullptr : &m_showArtY);
			if (!spec.places.empty())
				y += text(maker + "'s logo and model names aren't included. Put an SVG or PNG of your own for each place " +
				              (spec.plugin.isNotEmpty() ? juce::String("anywhere in your ROM folder, named as below.")
				                                        : "where it says (artwork/" + spec.folder() + ".zip with the same files works too).") +
				              " It's drawn as it looks, fitted to the place; transparent parts show the panel." + juce::String(spec.sharpPxPerMm > 0 ? " The pixel sizes keep a PNG sharp in the largest window." : ""),
				          mono(12.0f), col::inkSoft) +
				     12;
			else
				y += text(maker + "'s logo and model names aren't included: they come from " + spec.name + " in your ROM folder, if you have one.",
				          mono(12.0f), col::inkSoft) +
				     12;
			lines(m_art);
		}
		if (m_status.isNotEmpty())
			y += text(m_status, mono(12.0f), m_failed ? col::warn : col::ok) + 4;
		return int(std::ceil(y)) + kPad - 8;
	}

	void relayout()
	{
		setSize(kWidth + 2 * kPad, layout(nullptr));
		resized();
		repaint();
	}

	// What the folder has now.
	void refresh()
	{
		const auto folder = lemus::romfolder::location(m_info.id);
		m_roms.clear();
		m_romMissing = false;
		const auto roms = lemus::romfolder::load(folder, m_info.roms);
		for (const auto &r : m_info.roms) {
			Line l{r.name, r.what + utf8(" \xc2\xb7 ") + sizeText(r.size) + (r.optional ? utf8(" \xc2\xb7 optional") : juce::String()), {}, col::ok};
			if (roms.has(r.name)) {
				l.status = utf8("\xe2\x9c\x93 ") + shortPath(roms.where(r.name));
			} else {
				m_romMissing = true;
				l.status = utf8("not found \xc2\xb7 CRC ") + r.crc32 + utf8(" \xc2\xb7 SHA1 ") + r.sha1 + lemus::alternativesText(r, false);
				l.colour = col::warn;
			}
			m_roms.push_back(l);
		}

		m_art.clear();
		const auto &spec = m_info.artwork;
		const auto found = lemus::romfolder::findAllArtwork(folder, spec);
		const auto full = [&](const juce::String &where) { return shortPath(folder.getChildFile(where)); };
		if (spec.places.empty()) {
			if (spec.name.isNotEmpty())
				m_art.push_back({spec.name, utf8("Artwork pack \xc2\xb7 optional"),
				                 found.pack.data.isEmpty() ? juce::String("not found") : utf8("\xe2\x9c\x93 ") + full(found.pack.where),
				                 found.pack.data.isEmpty() ? col::muted : col::ok});
		} else {
			const auto pack = lemus::Artwork::parse(found.pack.data.isEmpty() ? nullptr : &found.pack.data);
			for (const auto &place : spec.places) {
				juce::String about = place.label + utf8(" \xc2\xb7 ") + juce::String(place.width, 1) + utf8(" \xc3\x97 ") + juce::String(place.height, 1) + " mm";
				if (spec.sharpPxPerMm > 0)
					about << utf8(" \xc2\xb7 ") << juce::roundToInt(place.width * spec.sharpPxPerMm) << utf8(" \xc3\x97 ")
					      << juce::roundToInt(place.height * spec.sharpPxPerMm) << " px";
				Line l{lemus::romfolder::placeFileName(spec, place.id) + ".svg or .png", about,
				       utf8("none \xc2\xb7 goes in ") + shortPath(spec.plugin.isNotEmpty() ? folder : lemus::romfolder::placeFolder(folder, spec)), col::muted};
				const auto own = std::find_if(found.places.begin(), found.places.end(), [&](const lemus::PlaceFile &p) { return p.place == place.id; });
				if (own != found.places.end()) {
					if (lemus::Picture::load(own->data) != nullptr) {
						l.status = utf8("\xe2\x9c\x93 ") + full(own->where);
						l.colour = col::ok;
					} else {
						l.status = full(own->where) + ": not an SVG or PNG DNA-303 can read (or it draws nothing, or it's over " +
						           juce::String(lemus::Picture::kMaxSide) + " pixels a side)";
						l.colour = col::warn;
					}
				} else if (pack.find(place.mark) != nullptr) {
					l.status = "the outline from " + full(found.pack.where) + ", in the print colour";
					l.colour = col::inkSoft;
				}
				m_art.push_back(l);
			}
		}
		relayout();
	}

	void rescan()
	{
		const auto without = m_proc.romsWithout();
		if (!without.empty() && m_proc.reloadWithRoms()) {
			const bool all = m_proc.romsWithout().empty();
			m_onReloaded(without.front().what + " found. " + (all ? "The full " : "") + m_info.name + (all ? " is running" : " has reloaded") +
			             "; your settings are kept.");
			if (auto *box = findParentComponentOfClass<juce::CallOutBox>())
				box->dismiss();
			return;
		}
		const bool art = m_proc.reloadArtwork();
		m_failed = false;
		if (!without.empty()) {
			juce::StringArray names;
			for (const auto &r : without)
				names.add(r.name);
			m_status = "Not found yet: " + names.joinIntoString(", ") + " isn't in that folder." + (art ? " The artwork is read again." : "");
			m_failed = true;
		} else {
			m_status = utf8("\xe2\x9c\x93 ") + (art ? "Read again: the panel has the artwork above." : "Read again: nothing has changed.");
		}
		refresh();
	}

	void chooseFolder()
	{
		const auto folder = lemus::romfolder::location(m_info.id);
		m_chooser = std::make_unique<juce::FileChooser>("Choose your ROM folder", folder.isDirectory() ? folder : juce::File::getSpecialLocation(juce::File::userHomeDirectory));
		m_chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
		                       [safe = juce::Component::SafePointer<RomsPopover>(this)](const juce::FileChooser &fc) {
			                       const auto chosen = fc.getResult();
			                       if (safe == nullptr || !chosen.isDirectory())
				                       return;
			                       changeRomFolder(safe->m_info, chosen);
			                       safe->rescan();
		                       });
	}

	LemusProcessor &m_proc;
	const lemus::MachineInfo &m_info;
	std::function<void(const juce::String &)> m_onReloaded;
	juce::SharedResourcePointer<LemusLook> m_look;
	std::vector<Line> m_roms, m_art;
	bool m_romMissing = false;
	Pill m_show{"Show"}, m_change{utf8("Change\xe2\x80\xa6")}, m_rescan{"Rescan", Pill::Kind::Primary};
	Pill m_showArt{"Show its folder"};
	int m_buttonsY = 0, m_showArtY = 0;
	juce::String m_status;
	bool m_failed = false;
	std::unique_ptr<juce::FileChooser> m_chooser;
};

// The first time a machine starts without an optional ROM: what's missing and why (with the
// artwork pack, if it has none), where Lemus looked, and the two ways on, side by side. Locate ROM…
// takes the image, a zip holding it (copied into the ROM folder) or a folder that has it (which
// becomes the ROM folder), and reloads the machine with it, keeping the session. Use voice mode
// (or the machine's mode) carries on without it. Once answered it doesn't come back for that
// machine: the bar keeps offering the ROM, and its pop-up shows and changes the ROM folder.
class RomPromptBody final : public juce::Component {
public:
	RomPromptBody(LemusProcessor &proc, std::function<void(const juce::String &)> onReloaded, std::function<void()> onClosed)
		: m_proc(proc), m_info(*proc.machine()), m_roms(proc.romsWithout()), m_onReloaded(std::move(onReloaded)), m_onClosed(std::move(onClosed))
	{
		m_folder = lemus::romfolder::location(m_info.id);
		const auto &art = m_info.artwork;
		m_noArtwork = art.name.isNotEmpty() && lemus::romfolder::findAllArtwork(m_folder, art).empty();
		m_voice.setButtonText("Use " + mode().toLowerCase());
		m_locate.onClick = [this] { locate(); };
		m_voice.onClick = [this] { close(); };
		addAndMakeVisible(m_locate);
		addAndMakeVisible(m_voice);
		relayout();
	}

	void paint(juce::Graphics &g) override { layout(&g); }

	void resized() override
	{
		m_locate.setBounds(m_locateAt);
		m_voice.setBounds(m_voiceAt);
	}

	void mouseMove(const juce::MouseEvent &e) override { setHover(m_cardA.contains(e.position) ? 1 : m_cardB.contains(e.position) ? 2 : 0); }
	void mouseExit(const juce::MouseEvent &) override { setHover(0); }
	void mouseUp(const juce::MouseEvent &e) override
	{
		if (!e.mouseWasClicked())
			return;
		if (m_cardA.contains(e.position))
			locate();
		else if (m_cardB.contains(e.position))
			close();
	}

private:
	static constexpr int kWidth = 760, kPad = 20, kCardPad = 14;

	void setHover(int hover)
	{
		if (hover == m_hover)
			return;
		m_hover = hover;
		setMouseCursor(hover != 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
		repaint();
	}

	const lemus::RomSpec &rom() const { return m_roms.front(); }
	juce::String mode() const { return rom().mode.isNotEmpty() ? rom().mode : "Without " + rom().name; }

	// Draws (with g) or only measures (without); places the buttons and returns the height.
	int layout(juce::Graphics *g)
	{
		const float pad = float(kPad), iw = float(kWidth - 2 * kPad);
		auto text = [&](const juce::String &s, const juce::Font &f, juce::Colour c, float x, float y, float width) {
			const auto l = layoutOf(s, f, c, width);
			if (g != nullptr)
				l.draw(*g, {x, y, width, l.getHeight()});
			return l.getHeight();
		};
		auto measure = [&](const juce::String &s, const juce::Font &f, float width) { return layoutOf(s, f, col::ink, width).getHeight(); };
		auto box = [&](juce::Rectangle<float> r, juce::Colour fill, juce::Colour edge, float radius) {
			if (g == nullptr)
				return;
			g->setColour(fill);
			g->fillRoundedRectangle(r, radius);
			if (!edge.isTransparent()) {
				g->setColour(edge);
				g->drawRoundedRectangle(r.reduced(0.5f), radius, 1.0f);
			}
		};
		box(getLocalBounds().toFloat(), col::panel, col::rule, 10.0f);

		float y = pad;
		y += text("No " + rom().what + " found for the " + m_info.name, mono(16.0f, true), col::ink, pad, y, iw) + 6;
		const auto about = rom().about.isNotEmpty() ? rom().about
		                                            : "The " + rom().what + " holds the " + m_info.name +
		                                                  "'s own program. It's copyrighted, so DNA-303 doesn't include it: it uses your own dump.";
		y += text(about, mono(13.0f), col::inkSoft, pad, y, iw) + 14;

		// The files, one box: each missing image, then the artwork pack if there's none; where Lemus
		// looked for them under it.
		struct File {
			juce::String name, status;
			juce::String details; // a muted line
			juce::String note;    // a line in ink-soft
		};
		std::vector<File> files;
		for (const auto &r : m_roms)
			files.push_back({r.name, "not found",
			                 r.what + utf8(" \xc2\xb7 ") + sizeText(r.size) + utf8(" \xc2\xb7 CRC ") + r.crc32 + utf8(" \xc2\xb7 SHA1 ") + r.sha1 +
			                     lemus::alternativesText(r, true),
			                 {}});
		if (false && m_noArtwork) {
			const auto maker = m_info.name.upToFirstOccurrenceOf(" ", false, false);
			const auto &art = m_info.artwork;
			files.push_back({art.places.empty() ? art.name : juce::String("Artwork"), "not found", utf8("Artwork \xc2\xb7 optional"),
			                 maker + "'s logo and model names aren't included, so their places on the panel are blank. " +
			                     (art.places.empty() ? "Put your own artwork in " + art.name + " in the ROM folder to fill them."
			                                         : art.plugin.isNotEmpty() ? "Your own go in the ROM folder, named like " + art.plugin + "-" + art.places.front().id + ".svg: ROMs on the bar lists them."
			                                         : "Your own go in artwork/" + art.folder() + "/ in the ROM folder: ROMs on the bar lists them.")});
		}
		{
			const float x = pad + 12, cw = iw - 24;
			float h = 20;
			for (size_t i = 0; i < files.size(); ++i)
				h += (i > 0 ? 21 : 0) + measure(files[i].name, mono(13.0f, true), cw) + 2 + measure(files[i].details, mono(12.0f), cw) +
				     (files[i].note.isNotEmpty() ? 4 + measure(files[i].note, mono(12.0f), cw) : 0.0f);
			box({pad, y, iw, h}, col::well, juce::Colours::transparentBlack, 8.0f);
			float ly = y + 10;
			for (size_t i = 0; i < files.size(); ++i) {
				const auto &f = files[i];
				if (i > 0) {
					if (g != nullptr) {
						g->setColour(col::panel);
						g->fillRect(juce::Rectangle<float>(x, ly + 10, cw, 1));
					}
					ly += 21;
				}
				const float headH = text(f.name, mono(13.0f, true), col::ink, x, ly, cw);
				if (g != nullptr) {
					g->setColour(col::warn);
					g->setFont(mono(12.0f));
					g->drawText(f.status, juce::Rectangle<float>(x, ly, cw, headH), juce::Justification::centredRight, false);
				}
				ly += headH + 2;
				ly += text(f.details, mono(12.0f), col::muted, x, ly, cw);
				if (f.note.isNotEmpty())
					ly += 4 + text(f.note, mono(12.0f), col::inkSoft, x, ly + 4, cw);
			}
			y += h + 6;
			// The folder holds both, so where Lemus looked goes under the box.
			y += text("Looked in " + shortPath(m_folder), mono(12.0f), col::muted, pad + 12, y, iw - 12) + 16;
		}

		// The two ways on, side by side: give it the ROM, or carry on without.
		// One question, two answers: each card is a button as a whole.
		y += text("How do you want to continue?", mono(14.0f, true), col::ink, pad, y, iw) + 10;
		const float choiceW = (iw - 12) / 2, bLeft = pad + choiceW + 12;
		const float tw = choiceW - 2 * kCardPad, ax = pad + kCardPad, bx = bLeft + kCardPad;
		const juce::String aText = "Pick the file, a zip with it in (MAME's sets work as they are), or the folder you keep your ROMs in. DNA-303 "
		                           "checks it and starts the full " +
		                           m_info.name + ".";
		const juce::String bText = "Without it, the " + m_info.name + " runs in " + mode().toLowerCase() + ":";
		const juce::String bNote = "You can add the " + rom().what + " later from the bar.";
		juce::StringArray has = rom().modeHas, lacks = rom().modeLacks;
		if (has.isEmpty() && lacks.isEmpty())
			lacks.add(rom().without.substring(0, 1).toUpperCase() + rom().without.substring(1));
		// and what each other missing image takes away (the TR-909 without its sample ROMs too)
		for (size_t i = 1; i < m_roms.size(); ++i) {
			const auto &r = m_roms[i];
			if (!r.modeLacks.isEmpty())
				lacks.addArray(r.modeLacks);
			else if (r.without.isNotEmpty())
				lacks.add(r.without.substring(0, 1).toUpperCase() + r.without.substring(1));
		}
		const float markW = 36;
		const float aH = 20 + 8 + measure(aText, mono(13.0f), tw);
		float bH = 20 + 8 + measure(bText, mono(13.0f), tw) + 8;
		for (const auto &s : has)
			bH += measure(s, mono(12.0f), tw - markW) + 3;
		for (const auto &s : lacks)
			bH += measure(s, mono(12.0f), tw - markW) + 3;
		bH += 5 + measure(bNote, mono(12.0f), tw);
		const float cardH = kCardPad + juce::jmax(aH, bH) + 14 + 32 + kCardPad;
		m_cardA = {pad, y, choiceW, cardH};
		m_cardB = {bLeft, y, choiceW, cardH};
		box(m_cardA, m_hover == 1 ? col::well.withAlpha(0.5f) : col::ground, m_hover == 1 ? col::accent : col::rule, 8.0f);
		box(m_cardB, m_hover == 2 ? col::well.withAlpha(0.5f) : col::ground, m_hover == 2 ? col::accent : col::selection, 8.0f);
		{
			float ly = y + kCardPad;
			ly += text("I have the ROM", mono(14.0f, true), col::ink, ax, ly, tw) + 8;
			text(aText, mono(13.0f), col::inkSoft, ax, ly, tw);
		}
		{
			float ly = y + kCardPad;
			ly += text("Use " + mode().toLowerCase(), mono(14.0f, true), col::ink, bx, ly, tw) + 8;
			ly += text(bText, mono(13.0f), col::inkSoft, bx, ly, tw) + 8;
			auto item = [&](const juce::String &mark, juce::Colour markColour, const juce::String &s, juce::Colour colour) {
				if (g != nullptr) {
					g->setColour(markColour);
					g->setFont(mono(12.0f));
					g->drawText(mark, juce::Rectangle<float>(bx, ly, markW, 16), juce::Justification::centredLeft, false);
				}
				ly += text(s, mono(12.0f), colour, bx + markW, ly, tw - markW) + 3;
			};
			for (const auto &s : has)
				item(utf8("[\xe2\x9c\x93]"), col::ok, s, col::ink);
			for (const auto &s : lacks)
				item("[ ]", col::muted, s, col::inkSoft);
			text(bNote, mono(12.0f), col::muted, bx, ly + 5, tw);
		}
		const float buttonsY = y + cardH - kCardPad - 32, voiceW = float(m_voice.idealWidth() + 8);
		m_locateAt = juce::Rectangle<float>(ax, buttonsY, float(m_locate.idealWidth()), 32).toNearestInt();
		m_voiceAt = juce::Rectangle<float>(bx + tw - voiceW, buttonsY, voiceW, 32).toNearestInt();
		y += cardH;

		if (m_status.isNotEmpty()) {
			y += 12;
			y += text(m_status, mono(12.0f), col::warn, pad, y, iw);
		}
		return int(std::ceil(y + pad));
	}

	void relayout()
	{
		setSize(kWidth, layout(nullptr));
		resized();
		repaint();
		if (auto *parent = getParentComponent())
			parent->resized();
	}

	void close()
	{
		lemus::setRomPromptAnswered(m_info.id, true);
		m_onClosed();
	}

	void fail(const juce::String &status)
	{
		m_status = status;
		relayout();
	}

	// The ROM is in the folder now: reload the machine with it. `where` says where it went, since
	// the ROM folder (and the artwork pack in it) may be one the user never picked.
	bool reload(const juce::String &where)
	{
		if (!m_proc.reloadWithRoms())
			return false;
		const bool all = m_proc.romsWithout().empty();
		if (!all) // with every ROM, the answer is forgotten (LemusProcessor::createMachine)
			lemus::setRomPromptAnswered(m_info.id, true);
		m_onReloaded(all ? where : where + " " + m_info.name + " has reloaded."); // with every ROM, the panel says the rest
		return true;
	}

	juce::String names() const
	{
		juce::StringArray n;
		for (const auto &r : m_roms)
			n.add(r.name);
		return n.joinIntoString(", ");
	}

	// True if `folder` has any of the missing images.
	bool hasAny(const juce::File &folder) const
	{
		std::vector<lemus::RomSpec> missing;
		lemus::romfolder::load(folder, m_roms, &missing);
		return missing.size() < m_roms.size();
	}

	void locate()
	{
		m_chooser = std::make_unique<juce::FileChooser>("Locate " + names(), juce::File::getSpecialLocation(juce::File::userHomeDirectory));
		m_chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles |
		                           juce::FileBrowserComponent::canSelectDirectories,
		                       [safe = juce::Component::SafePointer<RomPromptBody>(this)](const juce::FileChooser &fc) {
			                       const auto picked = fc.getResult();
			                       if (safe == nullptr)
				                       return;
			                       if (picked.isDirectory())
				                       safe->useFolder(picked);
			                       else if (picked.existsAsFile())
				                       safe->addFile(picked);
		                       });
	}

	// A folder that has the ROM becomes the ROM folder.
	void useFolder(const juce::File &folder)
	{
		if (!hasAny(folder))
			return fail(names() + " isn't in " + shortPath(folder) + ". Your ROM folder is unchanged.");
		changeRomFolder(m_info, folder);
		m_folder = folder;
		if (!reload("Your ROM folder is " + shortPath(folder) + "."))
			fail("Found in " + shortPath(folder) + ", but it didn't load. Try Rescan from the bar.");
	}

	// The image, or a zip holding it, is checked, then copied into the ROM folder.
	void addFile(const juce::File &file)
	{
		const auto check = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("lemus-rom", "");
		const bool ok = check.createDirectory() && file.copyFileTo(check.getChildFile(file.getFileName())) && hasAny(check);
		check.deleteRecursively();
		if (!ok)
			return fail(file.getFileName() + " isn't " + names() + ": its checksum doesn't match.");
		auto target = m_folder.getChildFile(file.getFileName());
		if (target.exists() && !target.hasIdenticalContentTo(file))
			target = m_folder.getNonexistentChildFile(file.getFileNameWithoutExtension(), file.getFileExtension());
		if (!target.exists() && !(m_folder.createDirectory() && file.copyFileTo(target)))
			return fail("Couldn't copy " + file.getFileName() + " into " + shortPath(m_folder) + ".");
		if (!reload(rom().what + " copied into your ROM folder, " + shortPath(m_folder) + "."))
			fail("Copied into " + shortPath(m_folder) + ", but it didn't load. Try Rescan from the bar.");
	}

	LemusProcessor &m_proc;
	const lemus::MachineInfo &m_info;
	std::vector<lemus::RomSpec> m_roms;
	std::function<void(const juce::String &)> m_onReloaded;
	std::function<void()> m_onClosed;
	juce::File m_folder;
	bool m_noArtwork = false; // the machine has an artwork pack but the folder has no filled-in one
	juce::Rectangle<float> m_cardA, m_cardB; // the two choices: a click anywhere on one chooses it
	int m_hover = 0;                         // the choice under the pointer: 1 or 2, 0 for neither
	juce::String m_status;
	Pill m_locate{utf8("Locate ROM\xe2\x80\xa6"), Pill::Kind::Plain, col::accent, 12.0f};
	Pill m_voice{"Use voice mode", Pill::Kind::Primary, col::accent, 12.0f};
	juce::Rectangle<int> m_locateAt, m_voiceAt;
	std::unique_ptr<juce::FileChooser> m_chooser;
};

// The prompt over the whole editor: the panel dimmed behind it, the prompt centred and, in a small
// window, scaled down to fit.
class RomPrompt final : public juce::Component {
public:
	RomPrompt(LemusProcessor &proc, std::function<void(const juce::String &)> onReloaded, std::function<void()> onClosed)
		: m_body(proc, std::move(onReloaded), std::move(onClosed))
	{
		addAndMakeVisible(m_body);
	}

	void paint(juce::Graphics &g) override { g.fillAll(juce::Colour(0xbc0d0e14)); }

	void resized() override
	{
		const float w = float(m_body.getWidth()), h = float(m_body.getHeight());
		if (w <= 0 || h <= 0)
			return;
		const float s = juce::jmin(1.0f, (float(getWidth()) - 32) / w, (float(getHeight()) - 32) / h);
		m_body.setTransform(juce::AffineTransform::scale(s).translated((float(getWidth()) - w * s) / 2, (float(getHeight()) - h * s) / 2));
	}

private:
	RomPromptBody m_body;
};

// A newer release of this plugin: what's new in every version since this build's, and the usual
// three answers. Download opens its page; Remind me later shows it again in a week; Skip this
// version doesn't show it again until the next. Escape or a click beside it is Remind me later. The
// bar keeps saying there's a release whatever the answer, and opens this again. With Lemus Plugin
// Manager installed, Open Plugin Manager takes Download's place: the manager opens on this plugin,
// ready to update it.
class WhatsNewBody final : public juce::Component {
public:
	WhatsNewBody(const lemus::updates::Release &release, std::function<void()> onClosed) : m_release(release), m_onClosed(std::move(onClosed))
	{
		m_download.onClick = [this] {
			juce::URL(m_release.url).launchInDefaultBrowser();
			m_onClosed();
		};
		m_manager.onClick = [this] {
			if (!lemus::updates::openPluginManager(JucePlugin_Name))
				juce::URL(m_release.url).launchInDefaultBrowser();
			m_onClosed();
		};
		m_withManager = lemus::updates::pluginManager() != juce::File();
		m_later.onClick = [this] { m_onClosed(); };
		m_skip.onClick = [this] {
			lemus::updates::skip(m_release);
			m_onClosed();
		};
		for (auto *b : {&m_later, &m_skip})
			addAndMakeVisible(*b);
		addAndMakeVisible(m_withManager ? m_manager : m_download);
		setSize(kWidth, layout(nullptr));
	}

	void paint(juce::Graphics &g) override { layout(&g); }

	void resized() override
	{
		auto row = juce::Rectangle<int>(kPad, m_buttonsY, kWidth - 2 * kPad, 32);
		auto &main = m_withManager ? m_manager : m_download;
		main.setBounds(row.removeFromRight(main.idealWidth() + 8));
		m_skip.setBounds(row.removeFromLeft(m_skip.idealWidth()));
		row.removeFromLeft(8);
		m_later.setBounds(row.removeFromLeft(m_later.idealWidth()));
	}

private:
	static constexpr int kWidth = 600, kPad = 20, kMaxVersions = 5;

	// Draws (with g) or only measures (without); sets where the buttons go and returns the height.
	int layout(juce::Graphics *g)
	{
		const float pad = float(kPad), iw = float(kWidth - 2 * kPad);
		auto text = [&](const juce::String &s, const juce::Font &f, juce::Colour c, float x, float y, float width) {
			const auto l = layoutOf(s, f, c, width);
			if (g != nullptr)
				l.draw(*g, {x, y, width, l.getHeight()});
			return l.getHeight();
		};
		if (g != nullptr) {
			g->setColour(col::panel);
			g->fillRoundedRectangle(getLocalBounds().toFloat(), 10.0f);
			g->setColour(col::rule);
			g->drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), 10.0f, 1.0f);
		}

		float y = pad;
		y += text("DNA-303 " + m_release.version + " is out", mono(16.0f, true), col::ink, pad, y, iw) + 6;
		y += text(juce::String("You have ") + JucePlugin_VersionString + ".", mono(13.0f), col::inkSoft, pad, y, iw) + 16;

		if (m_release.changes.empty()) {
			y += text("What's new is on its page.", mono(13.0f), col::inkSoft, pad, y, iw) + 16;
		} else {
			// The notes on `well`, newest version first; past a few versions, the page has the rest.
			const float x = pad + 14, cw = iw - 28, markW = 18;
			const int shown = juce::jmin(int(m_release.changes.size()), kMaxVersions);
			const bool more = int(m_release.changes.size()) > shown;
			float h = 24;
			for (int i = 0; i < shown; ++i) {
				const auto &c = m_release.changes[size_t(i)];
				h += (i > 0 ? 12 : 0) + layoutOf(c.version, mono(13.0f, true), col::ink, cw).getHeight() + 4;
				for (const auto &n : c.notes)
					h += layoutOf(n, mono(13.0f), col::inkSoft, cw - markW).getHeight() + 4;
			}
			if (more)
				h += 12 + layoutOf("Earlier versions are on its page.", mono(12.0f), col::muted, cw).getHeight();
			if (g != nullptr) {
				g->setColour(col::well);
				g->fillRoundedRectangle({pad, y, iw, h}, 8.0f);
			}
			float ly = y + 12;
			for (int i = 0; i < shown; ++i) {
				const auto &c = m_release.changes[size_t(i)];
				if (i > 0)
					ly += 12;
				ly += text(c.version, mono(13.0f, true), col::ink, x, ly, cw) + 4;
				for (const auto &n : c.notes) {
					if (g != nullptr) {
						g->setColour(col::accent);
						g->setFont(mono(13.0f));
						g->drawText(utf8("\xc2\xb7"), juce::Rectangle<float>(x, ly, markW, 18), juce::Justification::centredLeft, false);
					}
					ly += text(n, mono(13.0f), col::inkSoft, x + markW, ly, cw - markW) + 4;
				}
			}
			if (more)
				text("Earlier versions are on its page.", mono(12.0f), col::muted, x, ly + 12, cw);
			y += h + 16;
		}

		m_buttonsY = int(y);
		y += 32 + 12;
		y += text("Remind me later shows this again in a week. The bar keeps the update until you have it.", mono(12.0f), col::muted, pad, y, iw);
		return int(std::ceil(y + pad));
	}

	lemus::updates::Release m_release;
	std::function<void()> m_onClosed;
	Pill m_download{"Download", Pill::Kind::Primary, col::accent, 12.0f};
	Pill m_manager{"Open Plugin Manager", Pill::Kind::Primary, col::accent, 12.0f};
	bool m_withManager = false;
	Pill m_later{"Remind me later", Pill::Kind::Plain, col::accent, 12.0f};
	Pill m_skip{"Skip this version", Pill::Kind::Plain, col::accent, 12.0f};
	int m_buttonsY = 0;
};

// The what's-new pop-up over the whole editor, like the ROM prompt: the panel dimmed behind it, the
// pop-up centred and, in a small window, scaled down to fit.
class WhatsNew final : public juce::Component {
public:
	WhatsNew(const lemus::updates::Release &release, std::function<void()> onClosed) : m_body(release, onClosed), m_onClosed(std::move(onClosed))
	{
		lemus::updates::poppedUp(release);
		addAndMakeVisible(m_body);
		setWantsKeyboardFocus(true);
	}

	void paint(juce::Graphics &g) override { g.fillAll(juce::Colour(0xbc0d0e14)); }

	void resized() override
	{
		const float w = float(m_body.getWidth()), h = float(m_body.getHeight());
		if (w <= 0 || h <= 0)
			return;
		const float s = juce::jmin(1.0f, (float(getWidth()) - 32) / w, (float(getHeight()) - 32) / h);
		m_body.setTransform(juce::AffineTransform::scale(s).translated((float(getWidth()) - w * s) / 2, (float(getHeight()) - h * s) / 2));
	}

	void visibilityChanged() override
	{
		if (isShowing())
			grabKeyboardFocus();
	}
	void parentHierarchyChanged() override { visibilityChanged(); }

	// Beside the pop-up, or Escape: Remind me later.
	void mouseDown(const juce::MouseEvent &) override { m_onClosed(); }
	bool keyPressed(const juce::KeyPress &key) override
	{
		if (key != juce::KeyPress::escapeKey)
			return false;
		m_onClosed();
		return true;
	}

private:
	WhatsNewBody m_body;
	std::function<void()> m_onClosed;
};

} // namespace

//==============================================================================
// The machines this host has, as a table: search, pick one, see what the ROM folder has for it,
// load it. Picking one loads it into the instance for good. Machines whose required ROMs aren't
// in the ROM folder can't load; the folder can be shown, changed and rescanned.
class LemusEditor::Picker final : public juce::Component, private juce::TextEditor::Listener {
public:
	Picker(LemusProcessor &proc, std::function<void()> refresh) : m_proc(proc), m_refresh(std::move(refresh))
	{
		setLookAndFeel(&m_look.get());
		m_folder = lemus::romfolder::location();
		juce::String sessionMachine;
		if (const auto &id = proc.missingMachine(); id.isNotEmpty()) {
			const auto *info = lemus::findMachine(id);
			sessionMachine = id;
			m_notice = info == nullptr ? "This session uses a machine this build doesn't have (\"" + id + "\"). Its settings are kept until you pick another."
			                           : "This session uses the " + info->name + ", but its ROMs aren't in your ROM folder. Its settings are kept: add them and Rescan.";
		}
		for (const auto &m : lemus::machines())
			m_entries.push_back({&m, LemusProcessor::missingRoms(m),
			                     m.artwork.name.isNotEmpty() && !lemus::romfolder::findAllArtwork(lemus::romfolder::location(m.id), m.artwork).empty()});

		m_search.setFont(mono(14.0f));
		m_search.setIndents(14, 0);
		m_search.setJustification(juce::Justification::centredLeft);
		m_search.setTextToShowWhenEmpty("Search machines", col::muted);
		m_search.addListener(this);
		m_search.onArrow = [this](int d) { move(d); };
		addAndMakeVisible(m_search);

		m_list.onSelect = [this](int i) { select(i); };
		m_list.onLoad = [this] { load(); };
		m_view.setViewedComponent(&m_list, false);
		m_view.setScrollBarsShown(true, false);
		m_view.setScrollBarThickness(8);
		addAndMakeVisible(m_view);

		m_load.onClick = [this] { load(); };
		addAndMakeVisible(m_load);
		m_show.onClick = [this] {
			m_folder.createDirectory();
			m_folder.revealToUser();
		};
		m_change.onClick = [this] { chooseFolder(); };
		m_rescan.onClick = [this] { m_refresh(); };
		for (auto *b : {&m_show, &m_change, &m_rescan})
			addAndMakeVisible(*b);

		filter();
		int first = 0;
		for (int i = 0; i < int(m_filtered.size()); ++i)
			if (m_filtered[size_t(i)]->info->id == sessionMachine) {
				first = i;
				break;
			}
		if (sessionMachine.isEmpty())
			for (int i = 0; i < int(m_filtered.size()); ++i)
				if (m_filtered[size_t(i)]->loadable()) {
					first = i;
					break;
				}
		select(first);
	}
	~Picker() override { setLookAndFeel(nullptr); }

	void visibilityChanged() override
	{
		if (isShowing())
			m_search.grabKeyboardFocus();
	}

	void paint(juce::Graphics &g) override
	{
		g.fillAll(col::ground);
		const auto l = layout();

		// Header: the host's name and how many machines there are.
		g.setColour(col::title);
		g.setFont(mono(16.0f, true));
		g.drawText(kProductName, l.title, juce::Justification::centredLeft, false);
		g.setColour(col::muted);
		g.setFont(mono(12.0f));
		g.drawText(countText(), l.count, juce::Justification::centredRight, false);
		g.setColour(col::rule);
		g.fillRect(0, kHeaderHeight - 1, getWidth(), 1);
		if (!l.notice.isEmpty())
			drawWrapped(g, m_notice, mono(12.0f), col::warn, l.notice.toFloat().withTrimmedTop(6));

		// The table's column labels.
		const auto c = columnsIn(l.columns.withWidth(l.list.getWidth() - 8).reduced(20, 0));
		lemus::style::drawLabel(g, "Machine", c.name.toFloat());
		lemus::style::drawLabel(g, "Year", c.year.toFloat());
		lemus::style::drawLabel(g, "ROMs", c.status.toFloat());

		// The selected machine.
		g.setColour(col::panel);
		g.fillRect(l.detail);
		paintDetail(g, l.detail.reduced(20));

		// Footer: the ROM folder, the disclaimer.
		g.setColour(col::panel);
		g.fillRect(l.footer);
		g.setColour(col::rule);
		g.fillRect(l.footer.withHeight(1));
		g.setFont(mono(12.0f));
		g.setColour(col::muted);
		g.drawText("ROM folder", l.folderLabel, juce::Justification::centredLeft, false);
		g.setColour(col::inkSoft);
		g.drawText(m_folder.getFullPathName(), l.folderPath, juce::Justification::centredLeft, true);
		g.setColour(col::muted);
		g.setFont(mono(11.0f));
		g.drawFittedText(kDisclaimer, l.disclaimer, juce::Justification::topLeft, 2, 1.0f);
	}

	void resized() override
	{
		const auto l = layout();
		m_search.setBounds(l.search);
		m_view.setBounds(l.list);
		m_list.setSize(l.list.getWidth() - 8, m_list.getHeight());
		m_load.setBounds(l.detail.reduced(20).removeFromBottom(40));
		auto buttons = l.folderButtons;
		for (auto *b : {&m_rescan, &m_change, &m_show}) {
			b->setBounds(buttons.removeFromRight(b->idealWidth()).withSizeKeepingCentre(b->idealWidth(), 26));
			buttons.removeFromRight(8);
		}
	}

private:
	struct Layout {
		juce::Rectangle<int> title, search, count, notice, columns, list, detail, footer, folderLabel, folderPath, folderButtons, disclaimer;
	};

	Layout layout() const
	{
		Layout l;
		auto b = getLocalBounds();
		auto header = b.removeFromTop(kHeaderHeight).reduced(20, 16);
		l.title = header.removeFromLeft(juce::GlyphArrangement::getStringWidthInt(mono(16.0f, true), kProductName) + 4);
		header.removeFromLeft(16);
		l.count = header.removeFromRight(juce::GlyphArrangement::getStringWidthInt(mono(12.0f), countText()) + 4);
		header.removeFromRight(16);
		l.search = header;
		l.footer = b.removeFromBottom(kFooterHeight);
		auto f = l.footer.reduced(20, 0);
		auto folderRow = f.removeFromTop(44);
		l.folderLabel = folderRow.removeFromLeft(90);
		l.folderButtons = folderRow.removeFromRight(m_show.idealWidth() + m_change.idealWidth() + m_rescan.idealWidth() + 24);
		l.folderPath = folderRow.withTrimmedRight(12);
		l.disclaimer = f.removeFromTop(30);
		l.detail = b.removeFromRight(kDetailWidth);
		if (m_notice.isNotEmpty())
			l.notice = b.removeFromTop(44).reduced(20, 0);
		b.removeFromTop(8);
		l.columns = b.removeFromTop(kRowHeight);
		l.list = b.withTrimmedBottom(8);
		return l;
	}

	juce::String countText() const
	{
		const int n = int(m_entries.size());
		const int needs = int(std::count_if(m_entries.begin(), m_entries.end(), [](const Entry &e) { return !e.loadable(); }));
		juce::String s = n == 1 ? "1 machine" : juce::String(n) + " machines";
		if (needs > 0)
			s << utf8(" \xc2\xb7 ") << needs << (needs == 1 ? " needs a ROM" : " need ROMs");
		return s;
	}

	const Entry *current() const { return m_selected >= 0 && m_selected < int(m_filtered.size()) ? m_filtered[size_t(m_selected)] : nullptr; }

	void paintDetail(juce::Graphics &g, juce::Rectangle<int> area)
	{
		const auto *e = current();
		if (e == nullptr)
			return;
		auto r = area.toFloat().withTrimmedBottom(56);
		const float w = r.getWidth();
		float y = r.getY();
		y += drawWrapped(g, e->info->name, mono(16.0f, true), col::ink, {r.getX(), y, w, 100}) + 4;
		y += drawWrapped(g, e->info->description, mono(13.0f), col::inkSoft, {r.getX(), y, w, 100}) + 18;
		lemus::style::drawLabel(g, "Files", {r.getX(), y, w, 16});
		y += 24;

		auto card = [&](const juce::String &name, const juce::String &state, juce::Colour stateColour, const juce::String &meta, const juce::String &note) {
			const float cx = r.getX() + 12, cw = w - 24;
			const auto metaL = layoutOf(meta, mono(12.0f), col::muted, cw);
			const auto noteL = layoutOf(note, mono(12.5f), col::inkSoft, cw);
			const float h = 10 + 20 + 2 + metaL.getHeight() + (note.isNotEmpty() ? 6 + noteL.getHeight() : 0) + 10;
			g.setColour(col::well);
			g.fillRoundedRectangle({r.getX(), y, w, h}, 8.0f);
			float cy = y + 10;
			g.setFont(mono(13.0f));
			g.setColour(stateColour);
			const int stateW = juce::GlyphArrangement::getStringWidthInt(mono(13.0f), state) + 2;
			g.drawText(state, juce::Rectangle<float>(cx + cw - float(stateW), cy, float(stateW), 20), juce::Justification::centredRight, false);
			g.setColour(col::ink);
			g.drawText(name, juce::Rectangle<float>(cx, cy, cw - float(stateW) - 8, 20), juce::Justification::centredLeft, true);
			cy += 22;
			metaL.draw(g, {cx, cy, cw, metaL.getHeight()});
			cy += metaL.getHeight();
			if (note.isNotEmpty())
				noteL.draw(g, {cx, cy + 6, cw, noteL.getHeight()});
			y += h + 8;
		};
		for (const auto &rom : e->info->roms) {
			const bool found = e->found(rom);
			juce::String meta = rom.what + utf8(" \xc2\xb7 ") + sizeText(rom.size) + utf8(" \xc2\xb7 CRC ") + rom.crc32;
			if (rom.optional)
				meta << utf8(" \xc2\xb7 optional");
			if (!found)
				meta << lemus::alternativesText(rom, false);
			juce::String note;
			if (!found)
				note = rom.optional ? "Without it: " + rom.without + "." : "Needed to load the " + e->info->name + ".";
			card(rom.name, found ? "found" : "not found", found ? col::ok : col::warn, meta, note);
		}
		if (false && e->info->artwork.name.isNotEmpty())
			card(e->info->artwork.places.empty() ? e->info->artwork.name : juce::String("Artwork"), e->artwork ? "found" : "not found",
			     e->artwork ? col::ok : col::muted, utf8(e->info->artwork.places.empty() ? "Artwork pack \xc2\xb7 optional" : "Your own, per place \xc2\xb7 optional"), {});
		if (e->info->roms.empty() && e->info->artwork.name.isEmpty())
			drawWrapped(g, "No ROMs needed.", mono(13.0f), col::inkSoft, {r.getX(), y, w, 40});
	}

	void textEditorTextChanged(juce::TextEditor &) override
	{
		const auto *was = current();
		filter();
		int i = 0;
		for (int k = 0; k < int(m_filtered.size()); ++k)
			if (m_filtered[size_t(k)] == was)
				i = k;
		select(m_filtered.empty() ? -1 : i);
	}
	void textEditorReturnKeyPressed(juce::TextEditor &) override { load(); }

	void filter()
	{
		const auto q = m_search.getText().trim();
		m_filtered.clear();
		for (const auto &e : m_entries)
			if (q.isEmpty() || e.info->name.containsIgnoreCase(q) || e.info->description.containsIgnoreCase(q) || e.info->id.containsIgnoreCase(q))
				m_filtered.push_back(&e);
		m_list.setEntries(m_filtered, -1);
	}

	void select(int i)
	{
		m_selected = m_filtered.empty() ? -1 : juce::jlimit(0, int(m_filtered.size()) - 1, i);
		m_list.select(m_selected);
		const auto *e = current();
		m_load.setVisible(e != nullptr);
		if (e != nullptr) {
			const auto *req = e->firstRequired();
			m_load.setEnabled(req == nullptr);
			m_load.setButtonText(req == nullptr ? "Load " + e->info->name : "Needs its " + req->what);
		}
		repaint();
	}

	void move(int delta)
	{
		if (!m_filtered.empty())
			select(m_selected + delta);
	}

	void load()
	{
		// Loading replaces this picker; the processor's change message does that, after the click.
		if (const auto *e = current(); e != nullptr && e->loadable())
			m_proc.selectMachine(e->info->id);
	}

	void chooseFolder()
	{
		m_chooser = std::make_unique<juce::FileChooser>("Choose your ROM folder", m_folder.isDirectory() ? m_folder : juce::File::getSpecialLocation(juce::File::userHomeDirectory));
		m_chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this](const juce::FileChooser &fc) {
			const auto folder = fc.getResult();
			if (folder.isDirectory()) {
				// This host's one folder: for every machine in it.
				for (const auto &m : lemus::machines())
					changeRomFolder(m, folder);
				m_refresh();
			}
		});
	}

	LemusProcessor &m_proc;
	std::function<void()> m_refresh;
	juce::SharedResourcePointer<LemusLook> m_look;
	juce::String m_notice;
	std::vector<Entry> m_entries;
	std::vector<const Entry *> m_filtered;
	int m_selected = -1;
	juce::File m_folder;
	SearchField m_search;
	juce::Viewport m_view;
	MachineList m_list;
	Pill m_load{"Load", Pill::Kind::Primary, col::accent, 14.0f};
	Pill m_show{"Show"}, m_change{utf8("Change\xe2\x80\xa6")}, m_rescan{"Rescan"};
	std::unique_ptr<juce::FileChooser> m_chooser;
};

//==============================================================================
// The strip above a machine's editor: which host and machine this is; while it runs without an
// optional ROM, which mode that is and a way to add the ROM; a newer release when the update
// check has found one (it opens the what's-new pop-up, as a check that finds one does); the About
// box; and, after a reload, what happened.
//==============================================================================
// The 303's preset bar: a pop-up list in the pixel look, drawn inside the editor (not a window of
// its own, so the host's plugin window never has to close one). Click a row, or Up/Down and
// Return; Escape or a click outside closes it. A list taller than the room scrolls with the wheel.
namespace {

const juce::String kPresetExt = ".ro303";

class PixelMenu final : public juce::Component {
public:
	struct Item {
		juce::String text;
		int id = 0;
		bool enabled = true;
		bool ticked = false;
		bool separator = false;
	};

	PixelMenu(std::vector<Item> items, int minWidth, int maxHeight) : m_items(std::move(items))
	{
		int widest = 0, total = 0;
		for (const auto &it : m_items) {
			if (!it.separator)
				widest = juce::jmax(widest, lemus::pixel::textWidth(it.text, kUnit, true));
			total += rowHeight(it);
		}
		const int w = juce::jlimit(juce::jmax(minWidth, 140), 640, widest + 2 * kPadX + kTickWidth + 2 * kBorder);
		const int h = juce::jmin(total + 2 * kBorder, juce::jmax(2 * kBorder + kRow, maxHeight));
		setSize(w, h);
		setWantsKeyboardFocus(true);
	}

	// The id of the row that was chosen, or -1 if the menu was dismissed.
	int chosen() const { return m_chosen; }

	void paint(juce::Graphics &g) override
	{
		namespace px = lemus::pixel;
		px::drawBox(g, getLocalBounds(), kBorder, px::black, px::white);
		for (const auto &[index, r] : rows()) {
			const auto &it = m_items[size_t(index)];
			if (it.separator) {
				px::drawDots(g, r.getX() + kPadX, r.getCentreY() - 1, r.getWidth() - 2 * kPadX, kUnit, px::grey);
				continue;
			}
			const bool on = index == m_hover && it.enabled;
			if (on) {
				g.setColour(px::white);
				g.fillRect(r);
			}
			const auto ink = on ? px::black : it.enabled ? px::white : px::grey;
			if (it.ticked)
				px::drawIcon(g, px::Icon::Tick, {r.getX() + kPadX, r.getY(), kTickWidth, r.getHeight()}, kUnit, ink);
			const auto textR = r.withTrimmedLeft(kPadX + kTickWidth).withTrimmedRight(kPadX);
			px::drawFit(g, px::cutToFit(it.text, textR.getWidth(), kUnit, true), textR, kUnit, true, ink);
		}
	}

	void mouseMove(const juce::MouseEvent &e) override { setHover(indexAt(e.getPosition())); }
	void mouseDrag(const juce::MouseEvent &e) override { setHover(indexAt(e.getPosition())); }
	void mouseExit(const juce::MouseEvent &) override { setHover(-1); }
	void mouseDown(const juce::MouseEvent &e) override
	{
		setHover(indexAt(e.getPosition()));
		m_pressed = m_hover;
	}
	void mouseUp(const juce::MouseEvent &e) override
	{
		const int i = indexAt(e.getPosition());
		if (i >= 0 && i == m_pressed)
			choose(i);
		m_pressed = -1;
	}
	void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &d) override
	{
		const int first = juce::jlimit(0, maxFirst(), m_first + (d.deltaY > 0 ? -1 : d.deltaY < 0 ? 1 : 0));
		if (first != m_first) {
			m_first = first;
			repaint();
		}
	}
	bool keyPressed(const juce::KeyPress &k) override
	{
		if (k == juce::KeyPress::escapeKey) {
			dismiss();
			return true;
		}
		if (k == juce::KeyPress::downKey || k == juce::KeyPress::upKey) {
			stepHover(k == juce::KeyPress::downKey ? 1 : -1);
			return true;
		}
		if (k == juce::KeyPress::returnKey) {
			if (m_hover >= 0)
				choose(m_hover);
			return true;
		}
		return false;
	}
	void inputAttemptWhenModal() override { dismiss(); }

private:
	static constexpr int kUnit = 2, kBorder = 2, kRow = 26, kSep = 10, kPadX = 12, kTickWidth = 20;

	static int rowHeight(const Item &it) { return it.separator ? kSep : kRow; }

	std::vector<std::pair<int, juce::Rectangle<int>>> rows() const
	{
		std::vector<std::pair<int, juce::Rectangle<int>>> out;
		int y = kBorder;
		for (int i = m_first; i < int(m_items.size()); ++i) {
			const int h = rowHeight(m_items[size_t(i)]);
			if (y + h > getHeight() - kBorder)
				break;
			out.push_back({i, {kBorder, y, getWidth() - 2 * kBorder, h}});
			y += h;
		}
		return out;
	}

	// The first row that can be at the top while the last one still fits.
	int maxFirst() const
	{
		int room = getHeight() - 2 * kBorder, first = int(m_items.size());
		while (first > 0 && room >= rowHeight(m_items[size_t(first - 1)])) {
			room -= rowHeight(m_items[size_t(first - 1)]);
			--first;
		}
		return juce::jmax(0, first);
	}

	int indexAt(juce::Point<int> p) const
	{
		for (const auto &[index, r] : rows())
			if (r.contains(p) && !m_items[size_t(index)].separator && m_items[size_t(index)].enabled)
				return index;
		return -1;
	}

	void setHover(int i)
	{
		if (i == m_hover)
			return;
		m_hover = i;
		repaint();
	}

	void stepHover(int dir)
	{
		const int n = int(m_items.size());
		int i = m_hover;
		for (int tries = 0; tries < n; ++tries) {
			i = i < 0 ? (dir > 0 ? 0 : n - 1) : (i + dir + n) % n;
			const auto &it = m_items[size_t(i)];
			if (!it.separator && it.enabled)
				break;
		}
		m_hover = i;
		if (i < m_first)
			m_first = i;
		while (m_first < maxFirst() && !rowVisible(i))
			++m_first;
		repaint();
	}

	bool rowVisible(int i) const
	{
		for (const auto &[index, r] : rows())
			if (index == i)
				return true;
		return false;
	}

	void choose(int i)
	{
		m_chosen = m_items[size_t(i)].id;
		exitModalState(1);
	}
	void dismiss() { exitModalState(0); }

	std::vector<Item> m_items;
	int m_first = 0, m_hover = -1, m_pressed = -1, m_chosen = -1;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PixelMenu)
};

// The preset page: every preset of the machine with its label, a row of category chips to filter
// by, and the actions (save, label, rename...) along the bottom. Same pixel look as the pop-up
// list; click a preset to load it, Escape or a click outside closes the page.
const char *const kFavFilter = "*FAVES*";
const char *const kCategories[] = {"BASS", "LEAD", "ACID", "ARP", "PAD", "KEYS", "DRUMS", "FX", "SEQ", "OTHER"};

// A preset can wear several labels at once (ACID + SEQ, say): they are kept as one comma-separated string, in the order of kCategories.
inline bool catHas(const juce::String &list, const juce::String &c) { return juce::StringArray::fromTokens(list, ",", "").contains(c); }
inline juce::String catSet(const juce::String &list, const juce::String &c, bool on)
{
	const auto have = juce::StringArray::fromTokens(list, ",", "");
	juce::String out;
	for (auto *k : kCategories)
		if ((have.contains(k) && juce::String(k) != c) || (on && juce::String(k) == c))
			out << (out.isEmpty() ? "" : ",") << k;
	return out;
}
inline juce::String catToggle(const juce::String &list, const juce::String &c) { return catSet(list, c, !catHas(list, c)); }
inline juce::String catShow(const juce::String &list) { return list.replace(",", "/"); }
inline juce::String catFirst(const juce::String &list) { return list.upToFirstOccurrenceOf(",", false, false); }

class PresetPage final : public juce::Component {
public:
	struct Entry {
		juce::String name, cat;
		bool fav = false;
	};
	enum Cmd { kSave = 1, kSaveAs, kLabel, kRename, kDelete, kImport, kFolder, kRandom, kMove, kNewFolder, kFolderBase = 500, kLoadBase = 1000, kDeleteBase = 3000 };

	PresetPage(std::vector<Entry> entries, juce::String current, juce::String filter, int width, int height)
	    : m_entries(std::move(entries)), m_current(std::move(current)), m_filter(std::move(filter))
	{
		setSize(width, height);
		setWantsKeyboardFocus(true);
		rebuild();
	}

	// Called when a preset is dropped on a category chip: (preset name, category). The page stays open.
	std::function<void(const juce::String &, const juce::String &)> onDrop;
	// Called when a preset is dropped on a folder tab: (preset name, folder: 0 = MAIN, then the sub-folders in order).
	std::function<void(const juce::String &, int)> onDropFolder;
	// Called when a star is clicked: (preset name, now a favourite?).
	std::function<void(const juce::String &, bool)> onFav;

	// The folder tabs: MAIN, then one per sub-folder, then + NEW FOLDER. `active` is the one in use (0 = MAIN).
	void setFolders(const juce::StringArray &names, int active)
	{
		m_folderNames = names;
		m_activeFolder = active;
		rebuild();
	}

	int chosen() const { return m_chosen; }
	juce::String filter() const { return m_filter; }
	// What the search box holds and how far the list is scrolled: kept when the page reopens after a preset click.
	juce::String query() const { return m_query; }
	int firstRow() const { return m_first; }
	void restoreView(const juce::String &q, int first) { m_query = q; m_first = 0; rebuild(); scrollTo(first); }
	bool sortLabel() const { return m_sortLabel; }
	void setSortLabel(bool on) { m_sortLabel = on; rebuild(); }
	// The index (in the entries it was built with) of the preset chosen, or -1.
	int chosenPreset() const { return m_chosen >= kLoadBase && m_chosen < kDeleteBase ? m_chosen - kLoadBase : -1; }
	// The index of the preset whose X was clicked, or -1.
	int deletedPreset() const { return m_chosen >= kDeleteBase ? m_chosen - kDeleteBase : -1; }

	void paint(juce::Graphics &g) override
	{
		namespace px = lemus::pixel;
		px::drawBox(g, getLocalBounds(), kBorder, px::black, px::white);
		const juce::String count = juce::String(int(m_shown.size())) + " OF " + juce::String(int(m_entries.size()));
		px::drawText(g, "PRESETS", kPad, m_titleY + 6, kUnit, true, px::white);
		{
			const int hx = kPad + px::textWidth("PRESETS", kUnit, true) + 16;
			const int hw = m_close.getX() - 14 - px::textWidth(count, kUnit, false) - 16 - hx;
			if (hw > 60)
				px::drawFit(g, m_dragging ? "DROP IT ON A LABEL OR A FOLDER" : "DRAG A PRESET ONTO A LABEL OR FOLDER", {hx, m_titleY + 6, hw, 14}, 1, false, px::grey);
		}
		px::drawText(g, count, m_close.getX() - 14 - px::textWidth(count, kUnit, false), m_titleY + 8, kUnit, false, px::grey);
		drawButton(g, m_close, "X", false, m_hover == kHitClose);
		px::drawDots(g, kPad, m_titleY + 26, getWidth() - 2 * kPad, kUnit, px::grey);
		for (size_t i = 0; i < m_chips.size(); ++i) {
			const bool isCat = i >= 2 && i < m_chips.size() - 1;
			const bool isSort = i == m_chips.size() - 1;
			const bool on = (i == 0 && m_filter.isEmpty()) || (i == 1 && m_filter == kFavFilter) || (isCat && m_filter == kCategories[i - 2]) || (isSort && m_sortLabel);
			const bool target = m_dragging && isCat && m_dropChip == int(i);
			const juce::String text = i == 0 ? "ALL" : i == 1 ? "FAVES" : isSort ? (m_sortLabel ? "BY LABEL" : "A-Z") : juce::String(kCategories[i - 2]);
			drawButton(g, m_chips[i], text, on || target, m_hover == kHitChip + int(i) && !m_dragging);
			if (m_dragging && isCat && !target) {
				g.setColour(px::warn);
				g.drawRect(m_chips[i].expanded(2), 1); // every label is a place to drop
			}
		}
		for (size_t i = 0; i < m_folders.size(); ++i) {
			const bool isNew = i + 1 == m_folders.size();
			const juce::String text = isNew ? "+ NEW FOLDER" : i == 0 ? "MAIN" : m_folderNames[int(i) - 1].toUpperCase();
			const bool dropTarget = m_dragging && !isNew && int(i) != m_activeFolder;
			drawButton(g, m_folders[i], text, (!isNew && int(i) == m_activeFolder) || (dropTarget && m_dropFolder == int(i)), m_hover == kHitFolder + int(i) && !m_dragging);
			if (dropTarget && m_dropFolder != int(i)) {
				g.setColour(px::warn);
				g.drawRect(m_folders[i].expanded(2), 1); // every other folder is a place to drop
			}
		}
		px::drawBox(g, m_searchBox, 2, px::black, m_query.isEmpty() ? px::grey : px::white);
		px::drawFit(g, m_query.isEmpty() ? "TYPE TO SEARCH PRESETS" : (m_query.toUpperCase() + "_"), m_searchBox.reduced(8, 0), kUnit, true,
		            m_query.isEmpty() ? px::grey : px::white, false);
		px::drawDots(g, kPad, m_listArea.getY() - 5, getWidth() - 2 * kPad, kUnit, px::grey);
		{
			juce::Graphics::ScopedSaveState state(g);
			g.reduceClipRegion(m_listArea);
			if (m_shown.empty())
				px::drawFit(g, m_entries.empty() ? "NO PRESETS YET - USE SAVE AS" : m_query.isNotEmpty() ? "NO PRESET MATCHES" : "NOTHING IN THIS CATEGORY YET", m_listArea, kUnit, false, px::grey, true);
			for (int row = 0; row < visibleRows(); ++row) {
				const int k = m_first + row;
				if (k >= int(m_shown.size()))
					break;
				const auto &e = m_entries[size_t(m_shown[size_t(k)])];
				auto r = rowRect(row);
const bool hov = m_hover == kHitRow + k || m_hover == kHitDel + k || m_hover == kHitStar + k;
				if (hov) {
					g.setColour(px::white);
					g.fillRect(r);
				}
				{ // the X on the right takes the preset out of the list (after a question)
					auto x = r.removeFromRight(kDelWidth).reduced(2, 3);
					const bool xh = m_hover == kHitDel + k;
					px::drawBox(g, x, 2, xh ? px::warn : (hov ? px::white : px::black), hov ? px::black : px::grey);
					px::drawFit(g, "X", x, kUnit, true, xh ? px::black : (hov ? px::black : px::grey), true);
				}
{ // the star next to the X: a favourite is lit
	auto st = r.removeFromRight(kDelWidth).reduced(2, 3);
	const bool sh = m_hover == kHitStar + k;
	px::drawBox(g, st, 2, (sh || hov) ? px::white : px::black, e.fav ? px::warn : (hov ? px::black : px::grey));
	px::drawFit(g, e.fav ? "*" : "+", st, kUnit, true, e.fav ? px::warn : ((sh || hov) ? px::black : px::grey), true);
}
const auto ink = hov ? px::black : px::white;
const bool cur = e.name == m_current;
				if (cur)
					px::drawIcon(g, px::Icon::Tick, {r.getX() + 6, r.getY(), 18, r.getHeight()}, kUnit, ink);
				const int tagW = px::textWidth(e.cat.isEmpty() ? "-" : catShow(e.cat), kUnit, true) + 2 * kPad;
				const auto nameR = r.withTrimmedLeft(28).withTrimmedRight(tagW + 6);
				px::drawFit(g, px::cutToFit(e.name, nameR.getWidth(), kUnit, true), nameR, kUnit, true, ink);
				px::drawFit(g, e.cat.isEmpty() ? "-" : catShow(e.cat), r.removeFromRight(tagW).withTrimmedRight(kPad), kUnit, true,
				            hov ? px::black : e.cat.isEmpty() ? px::grey : px::warn, false);
			}
		}
		px::drawDots(g, kPad, m_actionsTop - 6, getWidth() - 2 * kPad, kUnit, px::grey);
		if (m_logoArea.getWidth() > 0) { // the DNA helix in the empty corner: drawn as vector art, so it is crisp at any scale
			const auto a = m_logoArea.toFloat().reduced(1.5f);
			const float cx = a.getCentreX(), cy = a.getCentreY(), R = 0.5f * juce::jmin(a.getWidth(), a.getHeight());
			g.setColour(px::white);
			g.drawEllipse(cx - R, cy - R, 2 * R, 2 * R, 1.6f); // the ring
			const float top = cy - 0.66f * R, bot = cy + 0.66f * R, amp = 0.30f * R;
			constexpr int steps = 60;
			constexpr float turns = 2.2f * juce::MathConstants<float>::twoPi;
			auto strandX = [&](int i, float sign) {
				const float t = float(i) / float(steps);
				return cx + sign * amp * std::sin(turns * t);
			};
			auto strandY = [&](int i) { return top + (bot - top) * float(i) / float(steps); };
			for (int i = 3; i < steps; i += 5) { // the rungs
				const float x1 = strandX(i, 1.0f), x2 = strandX(i, -1.0f);
				g.setColour(px::white.withAlpha(0.65f));
				g.drawLine(x1, strandY(i), x2, strandY(i), 1.0f);
			}
			for (int s = 0; s < 2; ++s) { // the two strands, the one in front thicker
				juce::Path path;
				for (int i = 0; i <= steps; ++i) {
					const float x = strandX(i, s ? -1.0f : 1.0f), y = strandY(i);
					if (i == 0) path.startNewSubPath(x, y); else path.lineTo(x, y);
				}
				g.setColour(px::white);
				g.strokePath(path, juce::PathStrokeType(1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
			}
		}
		static const char *labels[] = {"SAVE", "SAVE AS", "LABEL", "RENAME", "DELETE", "IMPORT", "FOLDER", "RANDOM", "MOVE"};
		for (size_t i = 0; i < m_actions.size(); ++i)
			drawButton(g, m_actions[i], labels[i], false, m_hover == kHitAction + int(i), (i == 2 || i == 3 || i == 4) && m_current.isEmpty());
		if (m_dragging && m_dragRow >= 0) { // the preset being carried
			const auto &e = m_entries[size_t(m_shown[size_t(m_dragRow)])];
			const int w = juce::jmin(getWidth() - 20, px::textWidth(e.name, kUnit, true) + 2 * kPad);
			juce::Rectangle<int> r(0, 0, w, kRow);
			r.setPosition(m_dragPos.x + 10, m_dragPos.y + 12); // beside the pointer, so the label under it stays visible
			r = r.constrainedWithin(getLocalBounds());
			px::drawBox(g, r, 2, px::warn, px::white);
			px::drawFit(g, e.name, r.reduced(kPad, 0), kUnit, true, px::black, true);
		}
	}

	void resized() override { rebuild(); }
	void mouseMove(const juce::MouseEvent &e) override { setHover(hitAt(e.getPosition())); }
	void mouseDrag(const juce::MouseEvent &e) override
	{
		if (m_pressed >= kHitRow && m_pressed < kHitAction) {
			if (!m_dragging && e.getDistanceFromDragStart() > 6) {
				m_dragging = true;
				m_dragRow = m_pressed - kHitRow;
			}
			if (m_dragging) {
				m_dragPos = e.getPosition();
				const int h = hitAt(e.getPosition());
m_dropChip = h >= kHitChip + 2 && h < kHitChip + int(m_chips.size()) - 1 ? h - kHitChip : -1;
				{ // a folder tab (not the one open, not + NEW FOLDER)
					const int f = h >= kHitFolder && h < kHitClose ? h - kHitFolder : -1;
					m_dropFolder = f >= 0 && f + 1 < int(m_folders.size()) && f != m_activeFolder ? f : -1;
				}
				repaint();
				return;
			}
		}
		setHover(hitAt(e.getPosition()));
	}
	void mouseExit(const juce::MouseEvent &) override { setHover(-1); }
	void mouseDown(const juce::MouseEvent &e) override { m_pressed = hitAt(e.getPosition()); setHover(m_pressed); }
	void mouseUp(const juce::MouseEvent &e) override
	{
		if (m_dragging) {
			const int row = m_dragRow, chip = m_dropChip, folder = m_dropFolder;
			m_dragging = false;
			m_dragRow = m_dropChip = m_dropFolder = m_pressed = -1;
			if (folder >= 0 && row >= 0 && row < int(m_shown.size())) {
				if (onDropFolder)
					onDropFolder(m_entries[size_t(m_shown[size_t(row)])].name, folder);
				repaint();
				return;
			}
if (chip >= 2 && row >= 0 && row < int(m_shown.size())) {
auto &entry = m_entries[size_t(m_shown[size_t(row)])];
entry.cat = catSet(entry.cat, kCategories[chip - 2], true); // dropping on a label adds it (a preset can have several)
				if (onDrop)
					onDrop(entry.name, entry.cat);
				rebuild(); // the list may be filtered: the preset leaves it if it moved elsewhere
			}
			repaint();
			return;
		}
		const int h = hitAt(e.getPosition());
		if (h >= 0 && h == m_pressed)
			activate(h);
		m_pressed = -1;
	}
	void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &d) override
	{
		scrollTo(m_first + (d.deltaY > 0 ? -2 : d.deltaY < 0 ? 2 : 0));
	}
	bool keyPressed(const juce::KeyPress &k) override
	{
		if (k == juce::KeyPress::escapeKey) {
			if (m_query.isNotEmpty()) { // first Escape clears the search
				setQuery({});
				return true;
			}
			exitModalState(0);
			return true;
		}
		if (k == juce::KeyPress::backspaceKey) {
			if (m_query.isNotEmpty())
				setQuery(m_query.dropLastCharacters(1));
			return true;
		}
		{
			const auto ch = k.getTextCharacter();
			if (ch >= 32 && ch != 127 && !k.getModifiers().isCommandDown() && !k.getModifiers().isCtrlDown() && m_query.length() < 40) {
				setQuery(m_query + juce::String::charToString(ch));
				return true;
			}
		}
		if (k == juce::KeyPress::downKey || k == juce::KeyPress::upKey) {
			int cur = m_hover >= kHitRow && m_hover < kHitAction ? m_hover - kHitRow : (m_hover < 0 ? -1 : 0);
			cur = juce::jlimit(0, juce::jmax(0, int(m_shown.size()) - 1), cur + (k == juce::KeyPress::downKey ? 1 : -1));
			if (cur < m_first)
				scrollTo(cur);
			else if (cur >= m_first + visibleRows())
				scrollTo(cur - visibleRows() + 1);
			setHover(m_shown.empty() ? -1 : kHitRow + cur);
			return true;
		}
		if (k == juce::KeyPress::returnKey && m_hover >= kHitRow && m_hover < kHitAction) {
			activate(m_hover);
			return true;
		}
		return false;
	}
	void inputAttemptWhenModal() override { exitModalState(0); }

private:
	static constexpr int kUnit = 2, kBorder = 2, kPad = 12, kRow = 26, kButton = 26;
	static constexpr int kHitFolder = 4000, kHitClose = 5000, kHitChip = 5100, kHitRow = 6000, kHitAction = 9000, kHitDel = 20000, kHitStar = 30000, kDelWidth = 30;

	void drawButton(juce::Graphics &g, juce::Rectangle<int> r, const juce::String &text, bool on, bool hover, bool dim = false) const
	{
		namespace px = lemus::pixel;
		px::drawBox(g, r, 2, on || hover ? px::white : px::black, dim ? px::grey : px::white);
		px::drawFit(g, text, r.reduced(4, 0), kUnit, true, on || hover ? px::black : dim ? px::grey : px::white, true);
	}

	int visibleRows() const { return juce::jmax(1, m_listArea.getHeight() / kRow); }
	juce::Rectangle<int> rowRect(int row) const { return {m_listArea.getX(), m_listArea.getY() + row * kRow, m_listArea.getWidth(), kRow}; }

	void scrollTo(int first)
	{
		first = juce::jlimit(0, juce::jmax(0, int(m_shown.size()) - visibleRows()), first);
		if (first != m_first) {
			m_first = first;
			repaint();
		}
	}

	// A left-to-right flow of buttons in `width`, wrapping to new rows; returns the rects at y0.
	std::vector<juce::Rectangle<int>> flow(const std::vector<juce::String> &labels, int y0, int width, int &bottom) const
	{
		namespace px = lemus::pixel;
		std::vector<juce::Rectangle<int>> out;
		int x = kPad, y = y0;
		for (const auto &l : labels) {
			const int w = px::textWidth(l, kUnit, true) + 24;
			if (x + w > width - kPad && x > kPad) {
				x = kPad;
				y += kButton + 6;
			}
			out.push_back({x, y, w, kButton});
			x += w + 8;
		}
		bottom = y + kButton;
		return out;
	}

	void rebuild()
	{
		m_shown.clear();
		for (size_t i = 0; i < m_entries.size(); ++i)
if ((m_filter.isEmpty() || (m_filter == kFavFilter ? m_entries[i].fav : catHas(m_entries[i].cat, m_filter))) && (m_query.isEmpty() || m_entries[i].name.containsIgnoreCase(m_query)))
				m_shown.push_back(int(i));
if (m_sortLabel) { // grouped by label (BASS first ... unlabelled last), A-Z inside each group
	auto rank = [this](int i) {
		for (int c = 0; c < int(sizeof(kCategories) / sizeof(kCategories[0])); ++c)
			if (catFirst(m_entries[size_t(i)].cat) == kCategories[c])
				return c;
		return 99;
	};
	std::stable_sort(m_shown.begin(), m_shown.end(), [&](int a, int b) {
		const int ra = rank(a), rb = rank(b);
		return ra != rb ? ra < rb : m_entries[size_t(a)].name.compareIgnoreCase(m_entries[size_t(b)].name) < 0;
	});
}
const int w = getWidth(), h = getHeight();
m_titleY = kBorder;
		m_close = {w - kPad - 30, m_titleY + 4, 30, 24};
std::vector<juce::String> chipLabels{"ALL", "FAVES"};
for (auto *c : kCategories)
	chipLabels.push_back(c);
chipLabels.push_back(m_sortLabel ? "BY LABEL" : "A-Z");
		std::vector<juce::String> folderLabels{"MAIN"};
		for (const auto &n : m_folderNames)
			folderLabels.push_back(n.toUpperCase());
		folderLabels.push_back("+ NEW FOLDER");
		int foldersBottom = 0;
		m_folders = flow(folderLabels, m_titleY + 34, w, foldersBottom);
		int chipsBottom = 0;
		m_chips = flow(chipLabels, foldersBottom + 8, w, chipsBottom);
		std::vector<juce::String> actionLabels{"SAVE", "SAVE AS", "LABEL", "RENAME", "DELETE", "IMPORT", "FOLDER", "RANDOM", "MOVE"};
		int actionsBottom = 0;
		const int kLogo = 60;
		auto acts = flow(actionLabels, 0, w - kLogo - 8, actionsBottom); // the corner on the right is left for the helix
		if (!m_logo.isValid())
			m_logo = juce::PNGImageFormat::loadFrom(dna_about_art::kPng, size_t(dna_about_art::kPngSize));
		const int actionsHeight = actionsBottom;
		m_actionsTop = h - kBorder - kPad - actionsHeight;
		m_logoArea = {w - kBorder - kPad - kLogo, h - kBorder - kPad - kLogo, kLogo, kLogo};
		m_actions.clear();
		for (auto r : acts)
			m_actions.push_back(r.translated(0, m_actionsTop));
		m_searchBox = {kBorder + kPad, chipsBottom + 10, w - 2 * (kBorder + kPad), kButton};
		const int top = m_searchBox.getBottom() + 12;
		m_listArea = {kBorder + kPad, top, w - 2 * (kBorder + kPad), juce::jmax(kRow, m_actionsTop - 12 - top)};
		m_first = juce::jlimit(0, juce::jmax(0, int(m_shown.size()) - visibleRows()), m_first);
		repaint();
	}

	int hitAt(juce::Point<int> p) const
	{
		if (m_close.contains(p))
			return kHitClose;
		for (size_t i = 0; i < m_folders.size(); ++i)
			if (m_folders[i].contains(p))
				return kHitFolder + int(i);
		for (size_t i = 0; i < m_chips.size(); ++i)
			if (m_chips[i].contains(p))
				return kHitChip + int(i);
		for (size_t i = 0; i < m_actions.size(); ++i)
			if (m_actions[i].contains(p))
				return kHitAction + int(i);
		if (m_listArea.contains(p)) {
			const int k = m_first + (p.y - m_listArea.getY()) / kRow;
			if (k < int(m_shown.size()))
return p.x >= m_listArea.getRight() - kDelWidth ? kHitDel + k : p.x >= m_listArea.getRight() - 2 * kDelWidth ? kHitStar + k : kHitRow + k;
		}
		return -1;
	}

	void setQuery(const juce::String &q)
	{
		m_query = q;
		m_first = 0;
		m_hover = -1;
		rebuild();
	}

	void setHover(int h)
	{
		if (h != m_hover) {
			m_hover = h;
			repaint();
		}
	}

	void activate(int h)
	{
		if (h >= kHitFolder && h < kHitClose) {
			const int i = h - kHitFolder;
			m_chosen = i + 1 == int(m_folders.size()) ? int(kNewFolder) : int(kFolderBase) + i;
			exitModalState(1);
		} else if (h == kHitClose) {
			exitModalState(0);
} else if (h >= kHitStar) {
	auto &e = m_entries[size_t(m_shown[size_t(h - kHitStar)])];
	e.fav = !e.fav;
	if (onFav)
		onFav(e.name, e.fav);
	rebuild();
} else if (h >= kHitDel) {
m_chosen = kDeleteBase + m_shown[size_t(h - kHitDel)];
			exitModalState(1);
		} else if (h >= kHitChip && h < kHitRow) {
const int i = h - kHitChip;
if (i == int(m_chips.size()) - 1)
	m_sortLabel = !m_sortLabel;
else {
	const juce::String picked = i == 0 ? juce::String() : i == 1 ? juce::String(kFavFilter) : juce::String(kCategories[i - 2]);
	m_filter = (picked.isNotEmpty() && picked == m_filter) ? juce::String() : picked; // the chip already on: click it again to go back to ALL
}
m_first = 0;
			rebuild();
		} else if (h >= kHitRow && h < kHitAction) {
			m_chosen = kLoadBase + m_shown[size_t(h - kHitRow)];
			exitModalState(1);
		} else if (h >= kHitAction) {
			m_chosen = h - kHitAction + 1; // kSave .. kFolder
			exitModalState(1);
		}
	}

	std::vector<Entry> m_entries;
	juce::String m_current, m_filter;
	std::vector<int> m_shown;
	std::vector<juce::Rectangle<int>> m_chips, m_actions, m_folders;
	juce::StringArray m_folderNames;
	int m_activeFolder = 0;
	juce::Image m_logo;
	juce::Rectangle<int> m_logoArea;
	juce::Rectangle<int> m_close, m_listArea, m_searchBox;
	juce::String m_query;
	int m_titleY = 0, m_actionsTop = 0, m_first = 0, m_hover = -1, m_pressed = -1, m_chosen = -1;
bool m_dragging = false, m_sortLabel = false;
int m_dragRow = -1, m_dropChip = -1, m_dropFolder = -1;
	juce::Point<int> m_dragPos;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PresetPage)
};

// The pixel-style window used for Save As, Rename and the "are you sure" questions: a title, an
// optional message, an optional name field, an optional row of sound types, and two buttons.
class PixelDialog final : public juce::Component, private juce::Timer {
public:
	struct Options {
		juce::String title, message, okLabel = "OK", name, cat;
		bool withName = false, withCats = false;
		bool withFolders = false;   // a row of the user's preset folders to save into (MAIN first)
		juce::StringArray folders;  // the sub-folders
		juce::String folder;        // the one chosen at first (empty: MAIN)
	};

	PixelDialog(Options o, int maxWidth) : m_o(std::move(o)), m_name(m_o.name), m_cat(m_o.cat), m_folder(m_o.folder)
	{
		m_w = juce::jlimit(240, 520, maxWidth);
		layout();
		setWantsKeyboardFocus(true);
		startTimer(450);
	}

	bool accepted() const { return m_ok; }
	juce::String name() const { return m_name; }
	juce::String cat() const { return m_cat; }
	juce::String folder() const { return m_folder; }

	void paint(juce::Graphics &g) override
	{
		namespace px = lemus::pixel;
		px::drawBox(g, getLocalBounds(), kBorder, px::black, px::white);
		px::drawText(g, m_o.title.toUpperCase(), kPad, kBorder + 8, kUnit, true, px::white);
		px::drawDots(g, kPad, kBorder + 30, getWidth() - 2 * kPad, kUnit, px::grey);
		for (size_t i = 0; i < m_lines.size(); ++i)
			px::drawText(g, m_lines[i], kPad, m_msgY + int(i) * 20, kUnit, false, px::white);
		if (m_o.withName) {
			px::drawText(g, "NAME", kPad, m_nameLabelY, 1, true, px::grey);
			px::drawBox(g, m_field, 2, px::black, px::white);
			const auto inner = m_field.reduced(8, 0);
			const int tw = px::textWidth(m_name, kUnit, true);
			juce::Graphics::ScopedSaveState state(g);
			g.reduceClipRegion(inner);
			const int x = tw > inner.getWidth() - 12 ? inner.getRight() - 12 - tw : inner.getX();
			px::drawText(g, m_name, x, m_field.getY() + (m_field.getHeight() - 14) / 2, kUnit, true, px::white);
			if (m_blink)
				g.fillRect(x + tw + 2, m_field.getY() + 6, 8, m_field.getHeight() - 12);
		}
		if (m_o.withCats) {
			px::drawText(g, "WHAT KIND OF SOUND IS IT?", kPad, m_catLabelY, 1, true, px::grey);
			for (size_t i = 0; i < m_chips.size(); ++i)
				drawButton(g, m_chips[i], kCategories[i], catHas(m_cat, kCategories[i]), m_hover == 10 + int(i));
		}
		if (m_o.withFolders) {
			px::drawText(g, "SAVE IN WHICH FOLDER?", kPad, m_folderLabelY, 1, true, px::grey);
			for (size_t i = 0; i < m_folderChips.size(); ++i) {
				const juce::String f = i == 0 ? juce::String() : m_o.folders[int(i) - 1];
				drawButton(g, m_folderChips[i], i == 0 ? juce::String("MAIN") : f.toUpperCase(), m_folder == f, m_hover == 100 + int(i));
			}
		}
		px::drawDots(g, kPad, m_buttonsY - 10, getWidth() - 2 * kPad, kUnit, px::grey);
		drawButton(g, m_cancel, "CANCEL", false, m_hover == 1);
		drawButton(g, m_okRect, m_o.okLabel.toUpperCase(), false, m_hover == 2);
	}

	void mouseMove(const juce::MouseEvent &e) override { setHover(hitAt(e.getPosition())); }
	void mouseExit(const juce::MouseEvent &) override { setHover(-1); }
	void mouseDown(const juce::MouseEvent &e) override { m_pressed = hitAt(e.getPosition()); }
	void mouseUp(const juce::MouseEvent &e) override
	{
		const int h = hitAt(e.getPosition());
		if (h >= 0 && h == m_pressed) {
			if (h == 1) {
				exitModalState(0);
			} else if (h == 2) {
				m_ok = true;
				exitModalState(1);
			} else if (h >= 100) {
				m_folder = h == 100 ? juce::String() : m_o.folders[h - 101];
				repaint();
			} else if (h >= 10) {
				m_cat = catToggle(m_cat, kCategories[h - 10]); // each click adds or removes a label: pick as many as describe the sound
				repaint();
			} else if (h == 3) {
				grabKeyboardFocus();
			}
		}
		m_pressed = -1;
	}
	bool keyPressed(const juce::KeyPress &k) override
	{
		if (k == juce::KeyPress::escapeKey) {
			exitModalState(0);
			return true;
		}
		if (k == juce::KeyPress::returnKey) {
			m_ok = true;
			exitModalState(1);
			return true;
		}
		if (!m_o.withName)
			return false;
		if (k == juce::KeyPress::backspaceKey) {
			m_name = m_name.dropLastCharacters(1);
			repaint();
			return true;
		}
		if (k.getModifiers().isCommandDown() && k.getKeyCode() == 'V') {
			for (auto c : juce::SystemClipboard::getTextFromClipboard())
				add(c);
			return true;
		}
		const auto c = k.getTextCharacter();
		if (c >= 32 && !k.getModifiers().isCommandDown() && !k.getModifiers().isCtrlDown()) {
			add(c);
			return true;
		}
		return false;
	}
	void inputAttemptWhenModal() override {}

private:
	static constexpr int kUnit = 2, kBorder = 2, kPad = 16, kButton = 28;

	void add(juce::juce_wchar c)
	{
		const bool ok = (c < 128 && juce::CharacterFunctions::isLetterOrDigit(c)) || c == ' ' || c == '-' || c == '_' || c == '(' || c == ')' || c == '#' || c == '+';
		if (ok && m_name.length() < 48) {
			m_name += juce::String::charToString(c);
			m_blink = true;
			repaint();
		}
	}
	void timerCallback() override
	{
		m_blink = !m_blink;
		if (m_o.withName)
			repaint();
	}
	void drawButton(juce::Graphics &g, juce::Rectangle<int> r, const juce::String &text, bool on, bool hover) const
	{
		namespace px = lemus::pixel;
		px::drawBox(g, r, 2, on || hover ? px::white : px::black, px::white);
		px::drawFit(g, text, r.reduced(4, 0), kUnit, true, on || hover ? px::black : px::white, true);
	}
	int hitAt(juce::Point<int> p) const
	{
		if (m_cancel.contains(p)) return 1;
		if (m_okRect.contains(p)) return 2;
		for (size_t i = 0; i < m_chips.size(); ++i)
			if (m_chips[i].contains(p)) return 10 + int(i);
		for (size_t i = 0; i < m_folderChips.size(); ++i)
			if (m_folderChips[i].contains(p)) return 100 + int(i);
		if (m_o.withName && m_field.contains(p)) return 3;
		return -1;
	}
	void setHover(int h)
	{
		if (h != m_hover) {
			m_hover = h;
			repaint();
		}
	}
	void layout()
	{
		namespace px = lemus::pixel;
		const int inner = m_w - 2 * kPad - 2 * kBorder;
		// message, wrapped to the width
		m_lines.clear();
		juce::String line;
		for (auto word : juce::StringArray::fromTokens(m_o.message, " ", "")) {
			const auto trial = line.isEmpty() ? word : line + " " + word;
			if (px::textWidth(trial, kUnit, false) > inner && line.isNotEmpty()) {
				m_lines.push_back(line);
				line = word;
			} else {
				line = trial;
			}
		}
		if (line.isNotEmpty())
			m_lines.push_back(line);
		int y = kBorder + 44;
		m_msgY = y;
		y += int(m_lines.size()) * 20 + (m_lines.empty() ? 0 : 8);
		if (m_o.withName) {
			m_nameLabelY = y;
			y += 14;
			m_field = {kPad, y, m_w - 2 * kPad, 34};
			y += 34 + 14;
		}
		if (m_o.withCats) {
			m_catLabelY = y;
			y += 16;
			int x = kPad;
			for (auto *c : kCategories) {
				const int w = px::textWidth(c, kUnit, true) + 22;
				if (x + w > m_w - kPad && x > kPad) {
					x = kPad;
					y += kButton + 6;
				}
				m_chips.push_back({x, y, w, kButton});
				x += w + 8;
			}
			y += kButton + 14;
		}
		m_folderChips.clear();
		if (m_o.withFolders) {
			m_folderLabelY = y;
			y += 16;
			int x = kPad;
			for (int i = 0; i <= m_o.folders.size(); ++i) {
				const auto label = i == 0 ? juce::String("MAIN") : m_o.folders[i - 1].toUpperCase();
				const int w = px::textWidth(label, kUnit, true) + 22;
				if (x + w > m_w - kPad && x > kPad) {
					x = kPad;
					y += kButton + 6;
				}
				m_folderChips.push_back({x, y, w, kButton});
				x += w + 8;
			}
			y += kButton + 14;
		}
		y += 10;
		m_buttonsY = y;
		const int bw = 110;
		m_okRect = {m_w - kPad - bw, y, bw, kButton};
		m_cancel = {m_okRect.getX() - 10 - bw, y, bw, kButton};
		setSize(m_w, y + kButton + kPad + kBorder);
	}

	Options m_o;
	juce::String m_name, m_cat, m_folder;
	int m_folderLabelY = 0;
	std::vector<juce::Rectangle<int>> m_folderChips;
	int m_w = 400, m_msgY = 0, m_nameLabelY = 0, m_catLabelY = 0, m_buttonsY = 0, m_hover = -1, m_pressed = -1;
	bool m_ok = false, m_blink = true;
	std::vector<juce::String> m_lines;
	std::vector<juce::Rectangle<int>> m_chips;
	juce::Rectangle<int> m_field, m_okRect, m_cancel;

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PixelDialog)
};

} // namespace

class LemusEditor::Bar final : public juce::Component, private juce::ChangeListener, private juce::Timer {
public:
	Bar(LemusProcessor &proc, const juce::String &flash, int flashMs, std::function<void(const juce::String &)> onReloaded, std::function<void()> onWhatsNew)
		: m_proc(proc), m_info(*proc.machine()), m_pixel(m_info.id == "tb303"), m_without(proc.romsWithout()), m_flash(flash), m_onReloaded(std::move(onReloaded)),
		  m_onWhatsNew(std::move(onWhatsNew))
	{
		m_about.onClick = [this] { showAbout(); };
		addAndMakeVisible(m_about);
		m_state.onClick = [this] { showState(); };
		addAndMakeVisible(m_state);
		// ROMs: the ROM folder, the machine's ROMs and its artwork. While it runs without an optional
		// ROM, the same pill offers to add it, in the warning colour.
		m_roms.onClick = [this] { showRoms(); };
		addChildComponent(m_roms);
		m_roms.setVisible(!m_pixel && (!m_info.roms.empty() || m_info.artwork.name.isNotEmpty()));
		if (!m_without.empty()) {
			m_roms.setButtonText("Add " + m_without.front().what + utf8("\xe2\x80\xa6"));
			m_roms.setStyle(Pill::Kind::Outline, col::warn);
		}

		m_update.onClick = [this] { m_onWhatsNew(); };
		addChildComponent(m_update);
		showRelease();
		m_checker->addChangeListener(this);
		juce::Desktop::getInstance().addGlobalMouseListener(&m_outside);
		m_checker->checkIfDue();
		if (m_pixel) { // the 303's own bar draws all of these itself (see paintPixel)
			m_about.setVisible(false);
			m_state.setVisible(false);
			m_roms.setVisible(false);
			m_update.setVisible(false);
		}
		if (m_flash.isNotEmpty())
			startTimer(juce::jmax(1, flashMs));
	}

	~Bar() override
	{
		juce::Desktop::getInstance().removeGlobalMouseListener(&m_outside);
		m_checker->removeChangeListener(this);
	}

	void paint(juce::Graphics &g) override
	{
		if (m_pixel) {
			paintPixel(g);
			return;
		}
		g.fillAll(col::panel);
		g.setColour(col::rule);
		g.fillRect(getLocalBounds().removeFromBottom(1));
		auto b = getLocalBounds().reduced(12, 0).withRight(m_buttonsLeft - 12);

		// A narrow machine (a channel strip) keeps what fits: " emulation" goes first, then the
		// product's name, then the machine's name gets smaller, then it is cut short.
		const juce::String product = kProductName, stage = juce::String(LEMUS_STAGE).toUpperCase();
		const auto stageFont = mono(10.0f, true).withExtraKerningFactor(0.08f);
		const int nameW = juce::GlyphArrangement::getStringWidthInt(mono(13.0f, true), product) + 8;
		const int stageW = stage.isEmpty() ? 0 : juce::GlyphArrangement::getStringWidthInt(stageFont, stage) + 14;
		const int productW = nameW + (stage.isEmpty() ? 4 : stageW + 12);
		juce::String machine = m_info.name + " emulation";
		float size = 13.0f;
		auto machineW = [&] { return juce::GlyphArrangement::getStringWidthInt(mono(size), machine) + 14; };
		if (productW + machineW() > b.getWidth())
			machine = m_info.name;
		if (productW + machineW() <= b.getWidth()) {
			auto p = b.removeFromLeft(productW);
			g.setColour(col::title);
			g.setFont(mono(13.0f, true));
			g.drawText(product, p.removeFromLeft(nameW), juce::Justification::centredLeft, false);
			if (stage.isNotEmpty()) { // the pre-release's stage, a small badge after the name
				const juce::Rectangle<float> badge(float(p.getX()), float(p.getCentreY()) - 9, float(stageW), 18);
				g.setColour(col::accent.withAlpha(0.12f));
				g.fillRoundedRectangle(badge, 9.0f);
				g.setColour(col::accent.withAlpha(0.6f));
				g.drawRoundedRectangle(badge.reduced(0.5f), 9.0f, 1.0f);
				g.setColour(col::accent);
				g.setFont(stageFont);
				g.drawText(stage, badge, juce::Justification::centred, false);
			}
		} else if (machineW() > b.getWidth()) {
			size = 11.0f;
		}
		g.setColour(col::ink);
		g.setFont(mono(size));
		g.drawText(machine, b.removeFromLeft(juce::jmin(machineW(), b.getWidth())), juce::Justification::centredLeft, true);

		if (m_flash.isNotEmpty()) {
			g.setColour(col::ok);
			g.setFont(mono(12.0f));
			g.drawText(utf8("\xe2\x9c\x93 ") + m_flash, b, juce::Justification::centredLeft, true);
		} else if (!m_without.empty()) {
			const auto &r = m_without.front();
			const juce::String mode = (r.mode.isNotEmpty() ? r.mode : "Without " + r.name).toUpperCase();
			const auto badgeFont = mono(11.0f, true).withExtraKerningFactor(0.08f);
			const float bw = float(juce::GlyphArrangement::getStringWidthInt(badgeFont, mode)) + 18;
			const juce::Rectangle<float> badge(float(b.getX()), float(b.getCentreY()) - 11, bw, 22);
			g.setColour(col::warn.withAlpha(0.12f));
			g.fillRoundedRectangle(badge, 11.0f);
			g.setColour(col::warn.withAlpha(0.6f));
			g.drawRoundedRectangle(badge.reduced(0.5f), 11.0f, 1.0f);
			g.setColour(col::warn);
			g.setFont(badgeFont);
			g.drawText(mode, badge, juce::Justification::centred, false);
			b.removeFromLeft(int(bw) + 12);
			g.setColour(col::muted);
			g.setFont(mono(12.0f));
			g.drawText("Without its " + r.what + ": " + r.without, b, juce::Justification::centredLeft, true);
		}
	}

	void resized() override
	{
		if (m_pixel) {
			layoutPixel();
			return;
		}
		auto b = getLocalBounds().reduced(6, 0);
		auto place = [&](Pill &p) {
			if (!p.isVisible())
				return;
			const int w = p.idealWidth();
			p.setBounds(b.removeFromRight(w).withSizeKeepingCentre(w, 24));
			b.removeFromRight(8);
		};
		place(m_about);
		place(m_state);
		place(m_roms);
		place(m_update);
		m_buttonsLeft = b.getRight();
	}

	void mouseMove(const juce::MouseEvent &e) override
	{
		if (m_pixel)
			setHit(hitAt(e.getPosition()));
	}
	void mouseExit(const juce::MouseEvent &) override
	{
		if (m_pixel)
			setHit(Hit::None);
	}
	void mouseDown(const juce::MouseEvent &e) override
	{
		if (!m_pixel)
			return;
		switch (hitAt(e.getPosition())) {
		case Hit::Prev: stepPreset(-1); break;
		case Hit::Next: stepPreset(1); break;
		case Hit::Field:
		case Hit::Browse: showPresetPage(); break;
		case Hit::Save: quickSave(); break;
		case Hit::Init: askInit(); break;
		case Hit::Tips:
			lemus::panel::setHoverHelp(!lemus::panel::hoverHelpRef());
			notice(lemus::panel::hoverHelpRef() ? "HOVER HELP ON" : "HOVER HELP OFF");
			if (auto *top = getTopLevelComponent())
				top->repaint();
			break;
		case Hit::Update: m_onWhatsNew(); break;
		case Hit::Menu: showMainMenu(); break;
		case Hit::None: break;
		}
	}

private:
	void changeListenerCallback(juce::ChangeBroadcaster *) override
	{
		showRelease();
	}

	struct ThanksTimer final : juce::Timer {
		std::function<void()> tick;
		void timerCallback() override { if (tick) tick(); }
	};
	ThanksTimer m_thanksTimer, m_marqueeTimer;
	juce::uint32 m_thanksStart = 0;
	int m_thanksMs = -1;

	void timerCallback() override
	{
		stopTimer();
		m_flash.clear();
		m_flashBad = false;
		repaint();
	}

	void showRelease()
	{
		m_release = lemus::updates::newer(); // news from the author's Dropbox file (Updates.cpp)
		m_update.setButtonText(juce::String(JucePlugin_Name) + " " + m_release.version + " is out");
		m_update.setVisible(!m_pixel && m_release.version.isNotEmpty());
		resized();
		repaint();
	}

	// The call-out is the bar's own, in the editor. Not launchAsynchronously into the host's window:
	// JUCE's AU wrapper deletes everything left in its window when it closes, and that box is a member
	// of its callback, not an object of its own, so deleting it aborted the host's plugin process.
	void launchAt(std::unique_ptr<juce::Component> content, juce::Rectangle<int> area)
	{
		closeCallOut();
		auto *editor = getParentComponent();
		m_callOutContent = std::move(content);
		m_callOut = std::make_unique<juce::CallOutBox>(*m_callOutContent, editor->getLocalArea(this, area), editor);
		m_callOut->setLookAndFeel(&m_look.get());
		m_callOut->setArrowSize(0.0f);
		// Dismissed (a click outside, Escape, dismiss()): deleted after the message that closed it.
		m_callOut->enterModalState(true, juce::ModalCallbackFunction::create([safe = juce::Component::SafePointer<Bar>(this)](int) {
			                           juce::MessageManager::callAsync([safe] {
				                           if (safe != nullptr)
					                           safe->closeCallOut();
			                           });
		                           }),
		                           false);
	}
	void closeCallOut()
	{
		m_callOut.reset();
		m_callOutContent.reset();
	}

	void showAbout()
	{
		// The ROMs it runs without.
		juce::StringArray notes{m_info.credits, m_proc.romNote()}; // credits first (recordings the model is fitted to)
		notes.removeEmptyStrings();
		// Scrolls when the plugin is too short to show all of it, so nothing is cut off.
		launchAt(std::make_unique<Scroller>(std::make_unique<AboutBox>(m_info, notes.joinIntoString("\n\n")), getParentHeight() - getHeight() - 40), anchorOf(m_about));
	}
	void showRoms()
	{
		// Within the editor: below the bar, inside the call-out's border.
		launchAt(std::make_unique<Scroller>(std::make_unique<RomsPopover>(m_proc, m_onReloaded), getParentHeight() - getHeight() - 60), anchorOf(m_roms));
	}
	void showState() { launchAt(std::make_unique<StatePopover>(m_proc), anchorOf(m_state)); }

	// Where a call-out points: the pill, or the 303 bar's MENU button, which opens them.
	juce::Rectangle<int> anchorOf(juce::Component &pill) const { return m_pixel ? m_r.menu : getLocalArea(&pill, pill.getLocalBounds()); }

	// ---- the TB-303's bar: black, pixel letters. A preset field with arrows, save and browse on the
	// left; the notice (or the without-ROM warning) after them; UPDATE and MENU on the right. ----
	static constexpr int kUnit = 2;
	enum class Hit { None, Prev, Field, Next, Save, Browse, Init, Tips, Update, Menu };
	struct Rects {
		juce::Rectangle<int> prev, field, next, save, browse, init, tips, update, menu, status;
	};
	enum Command { kSave = 1, kSaveAs, kRename, kDelete, kImport, kFolder, kNewFolder, kState = 20, kRoms, kAbout, kUpdate, kSkin, kSkinFlip = 90, kSkinBase = 100, kPresetBase = 1000 };

	// Room for 17 letters at the full size; a longer name ends in dots (and is told whole in the status area on hover),
	// never in smaller letters.
	static constexpr int kFieldWidth = 280;
	void layoutPixel()
	{
		namespace px = lemus::pixel;
		const int y = 2, h = 26, gap = 4;
		int x = 6;
		auto take = [&](int w) {
			const juce::Rectangle<int> r(x, y, w, h);
			x += w + gap;
			return r;
		};
		m_r.prev = take(22);
		m_r.field = take(kFieldWidth);
		m_r.next = take(22);
		m_r.save = take(26);
		m_r.browse = take(26);
		m_r.init = take(26); // INIT: the sound back to the original 303 settings
		m_r.tips = take(26); // the light bulb: hover help on or off
		int right = getWidth() - 6;
		const int menuW = px::textWidth("MENU", kUnit, true) + 16;
		m_r.menu = {right - menuW, y, menuW, h};
		right = m_r.menu.getX() - gap;
		m_r.update = {};
		if (m_release.version.isNotEmpty()) {
			const int w = px::textWidth("UPDATE", kUnit, true) + 20; // stout: just room for the round ends
			m_r.update = {right - w, y, w, h};
			right = m_r.update.getX() - gap;
		}
		m_r.status = {x + 8, y, juce::jmax(0, right - x - 16), h};
	}

	void paintPixel(juce::Graphics &g)
	{
		namespace px = lemus::pixel;
		g.fillAll(px::black);
		px::drawDots(g, 0, getHeight() - kUnit, getWidth(), kUnit, px::white);
		auto box = [&](juce::Rectangle<int> r, Hit h, px::Icon icon) {
			px::drawBox(g, r, kUnit, m_hit == h ? px::hover : px::black, px::white);
			px::drawIcon(g, icon, r, kUnit, px::white);
		};
		box(m_r.prev, Hit::Prev, px::Icon::Left);
		box(m_r.next, Hit::Next, px::Icon::Right);
		box(m_r.save, Hit::Save, px::Icon::Save);
		box(m_r.browse, Hit::Browse, px::Icon::Grid);
		{ // INIT: a black square with a red I in it
			const bool hot = m_hit == Hit::Init;
			px::drawBox(g, m_r.init, kUnit, hot ? px::hover : px::black, px::white); // the same black box as its neighbours
			px::drawFit(g, "I", m_r.init, kUnit, true, hot ? juce::Colour(0xffff4a3a) : juce::Colour(0xffe02a1e), true); // with a red I
		}

		{ // HOVER HELP: a pixel light bulb, yellow while the tooltips are on, black with a white outline when off
			const bool on = lemus::panel::hoverHelpRef(), hot = m_hit == Hit::Tips;
			px::drawBox(g, m_r.tips, kUnit, hot ? px::hover : px::black, px::white);
			static const char *bmp[12] = {"...###...", "..#####..", ".#######.", ".#######.", ".#######.", "..#####..", "...###...", "...###...", "...#.#...", "...###...", "....#....", "........."};
			const int cell = kUnit, w = 9 * cell, h = 11 * cell;
			const int ox = m_r.tips.getCentreX() - w / 2, oy = m_r.tips.getCentreY() - h / 2;
			const juce::Colour glass = juce::Colour(hot ? 0xffffe45a : 0xffffd23a);
			auto solid = [&](int r, int c) { return r >= 0 && r < 11 && c >= 0 && c < 9 && bmp[r][c] == '#'; };
			for (int r = 0; r < 11; ++r)
				for (int c = 0; c < 9; ++c) {
					if (!solid(r, c))
						continue;
					const bool edge = !solid(r - 1, c) || !solid(r + 1, c) || !solid(r, c - 1) || !solid(r, c + 1);
					if (on)
						g.setColour(r < 7 ? glass : px::white); // lit: a yellow bulb
					else
						g.setColour(edge || r >= 7 ? px::white : (hot ? px::hover : px::black)); // off: blank like the bar, a white outline
					g.fillRect(ox + c * cell, oy + r * cell, cell, cell);
				}
			if (on) { // little rays
				g.setColour(juce::Colour(0xffffd23a));
				g.fillRect(ox - cell, oy + 3 * cell, cell, cell);
				g.fillRect(ox + w, oy + 3 * cell, cell, cell);
				g.fillRect(ox + 4 * cell, oy - cell, cell, cell);
			}
		}
		px::drawBox(g, m_r.field, kUnit, m_hit == Hit::Field ? px::hover : px::black, px::white);
		const auto name = m_proc.presetName();
		const auto nameArea = m_r.field.withTrimmedLeft(10).withTrimmedRight(32);
		const auto shown = px::cutToFit(name.isEmpty() ? juce::String("UNSAVED") : name, nameArea.getWidth(), kUnit, true);
		px::drawFit(g, shown, nameArea, kUnit, true, name.isEmpty() ? px::grey : px::white);
		px::drawIcon(g, px::Icon::Down, {m_r.field.getRight() - 28, m_r.field.getY(), 22, m_r.field.getHeight()}, kUnit, px::white);

		if (!m_r.update.isEmpty()) {
			// A Dr. Mario style capsule in chunky 8-bit pixels: round ends, an orange half and a white half, a shine on each.
			const int cell = 4, cols = m_r.update.getWidth() / cell, rows = m_r.update.getHeight() / cell;
			const juce::Rectangle<int> r = m_r.update;
			const int ox = r.getX() + (r.getWidth() - cols * cell) / 2, oy = r.getY() + (r.getHeight() - rows * cell) / 2;
			const bool hov = m_hit == Hit::Update;
			const juce::Colour orange(hov ? 0xffffa23c : 0xffff8412), cream(hov ? 0xfffff4e8 : 0xffffffff), edge(0xffb34a00), shineOrange(0xffffd9ae), shineWhite(0xffe2e2e2);
			const int mid = cols / 2;
			auto rowSpan = [&](int row, int shrink, int &c0, int &c1) { // the round ends, a cell at a time
				const float half = rows * 0.5f - float(shrink), dy = float(row) + 0.5f - rows * 0.5f;
				if (std::abs(dy) >= half)
					return false;
				const int inset = juce::roundToInt(float(shrink) + half - std::sqrt(half * half - dy * dy));
				c0 = inset;
				c1 = cols - inset;
				return c1 > c0;
			};
			auto cellsAt = [&](int row, int c0, int c1, juce::Colour c) {
				if (c1 > c0) {
					g.setColour(c);
					g.fillRect(ox + c0 * cell, oy + row * cell, (c1 - c0) * cell, cell);
				}
			};
			for (int row = 0; row < rows; ++row) {
				int c0 = 0, c1 = 0;
				if (rowSpan(row, 0, c0, c1))
					cellsAt(row, c0, c1, edge); // the outline
				if (rowSpan(row, 1, c0, c1)) {
					cellsAt(row, c0, juce::jmin(mid, c1), orange);
					cellsAt(row, juce::jmax(mid, c0), c1, cream);
					if (row == 1) {
						cellsAt(row, 2, 3, shineOrange);
						cellsAt(row, mid + 1, mid + 2, shineWhite);
					}
				}
			}
			px::drawFit(g, "UPDATE", r, kUnit, true, juce::Colour(0xff1a0c00), true);
		}
		g.setColour(m_hit == Hit::Menu ? px::warn.brighter(0.25f) : px::warn);
		g.fillRect(m_r.menu);
		px::drawFit(g, "MENU", m_r.menu, kUnit, true, px::black, true);

		if (m_hit == Hit::Update && m_release.version.isNotEmpty()) {
			// Hovering UPDATE: what changed, scrolling past in the status area like an arcade marquee.
			juce::String text = "NEW " + m_release.version + ":  ";
			for (const auto &c : m_release.changes)
				for (const auto &n : c.notes)
					text << n.toUpperCase() << "   *   ";
			if (m_release.changes.empty())
				text << "CLICK TO SEE WHAT'S NEW   *   ";
			const int tw = px::textWidth(text, kUnit, true);
			const auto area = m_r.status;
			juce::Graphics::ScopedSaveState keep(g);
			g.reduceClipRegion(area);
			if (tw <= area.getWidth()) {
				px::drawText(g, text, area.getX(), area.getCentreY() - 7, kUnit, true, px::white);
			} else {
				const int off = int((juce::Time::getMillisecondCounter() / 25) % juce::uint32(tw));
				px::drawText(g, text, area.getX() - off, area.getCentreY() - 7, kUnit, true, px::white);
				px::drawText(g, text, area.getX() - off + tw, area.getCentreY() - 7, kUnit, true, px::white);
			}
		} else if (m_hit == Hit::Tips) {
			px::drawFit(g, lemus::panel::hoverHelpRef() ? "HOVER HELP IS ON: CLICK TO TURN IT OFF" : "HOVER HELP IS OFF: CLICK TO TURN IT ON", m_r.status, kUnit, true, px::white);
		} else if (m_hit == Hit::Field && shown != name && name.isNotEmpty()) { // a name cut short in the box, whole
			px::drawFit(g, name, m_r.status, kUnit, true, px::white);
		} else if (m_hit == Hit::Init) {
			px::drawFit(g, "INIT: DEFAULT 303 SOUND, ALL MODS OFF", m_r.status, kUnit, true, px::white);
		} else if (m_thanksMs >= 0 && m_thanksMs < kThanksLength) {
			// Arcade style: white pixel letters pop in one by one, then a twinkling pixel star on each side.
			const juce::String text = "THANK YOU!";
			const int typed = juce::jmin(text.length(), m_thanksMs / 80 + 1);
			const int unit = 2;
			int x = m_r.status.getX() + 4;
			const int baseY = m_r.status.getCentreY() - (7 * unit) / 2;
			auto star = [&](int cx, int frame) { // 4 frames of a twinkling star, 5 rows high
				static const char *f[4][5] = {{"..#..", ".###.", "#####", ".###.", "..#.."},
				                              {"..#..", "..#..", "#####", "..#..", "..#.."},
				                              {"#...#", ".#.#.", "..#..", ".#.#.", "#...#"},
				                              {"..#..", "..#..", ".###.", "..#..", "..#.."}};
				g.setColour(px::white);
				for (int r = 0; r < 5; ++r)
					for (int c = 0; c < 5; ++c)
						if (f[frame][r][c] == '#')
							g.fillRect(cx + c * unit, baseY + r * unit, unit, unit);
			};
			const bool done = typed == text.length();
			const int frame = (m_thanksMs / 110) % 4;
			if (done)
				star(x, frame);
			x += done ? 5 * unit + 6 : 0;
			for (int i = 0; i < typed; ++i) {
				const auto ch = text.substring(i, i + 1);
				const int age = m_thanksMs - i * 80; // a letter drops in from above, then settles
				const int drop = age < 120 ? (120 - age) / 8 : 0;
				px::drawText(g, ch, x, baseY - drop, unit, true, px::white);
				x += px::textWidth(ch, unit, true) + unit;
			}
			if (done)
				star(x + 6, (frame + 2) % 4);
			} else if (m_flash.isNotEmpty()) {
			px::drawFit(g, m_flash, m_r.status, kUnit, false, m_flashBad ? px::warn : px::white);
		} else if (!m_without.empty()) {
			const auto &r = m_without.front();
			const juce::String mode = r.mode.isNotEmpty() ? r.mode : "Without " + r.name;
			px::drawFit(g, mode + "  -  WITHOUT ITS " + r.what + ": " + r.without, m_r.status, kUnit, false, px::warn);
		}
	}

	Hit hitAt(juce::Point<int> p) const
	{
		if (m_r.prev.contains(p)) return Hit::Prev;
		if (m_r.field.contains(p)) return Hit::Field;
		if (m_r.next.contains(p)) return Hit::Next;
		if (m_r.save.contains(p)) return Hit::Save;
		if (m_r.browse.contains(p)) return Hit::Browse;
		if (m_r.init.contains(p)) return Hit::Init;
		if (m_r.tips.contains(p)) return Hit::Tips;
		if (m_r.update.contains(p)) return Hit::Update;
		if (m_r.menu.contains(p)) return Hit::Menu;
		return Hit::None;
	}

	void setHit(Hit h)
	{
		if (h == m_hit)
			return;
		m_hit = h;
		if (h == Hit::Update) { // the hover text scrolls: repaint steadily while it shows
			m_marqueeTimer.tick = [this] { repaint(); };
			m_marqueeTimer.startTimerHz(30);
		} else {
			m_marqueeTimer.stopTimer();
		}
		setMouseCursor(h == Hit::None ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
		repaint();
	}

	// The "thank you!" after a save: the bar repaints about 30 times a second for a couple of seconds.
	static constexpr int kThanksLength = 2600;
	void startThanks()
	{
		if (!m_pixel)
			return;
		m_thanksStart = juce::Time::getMillisecondCounter();
		m_thanksMs = 0;
		m_thanksTimer.tick = [this] {
			m_thanksMs = int(juce::Time::getMillisecondCounter() - m_thanksStart);
			if (m_thanksMs >= kThanksLength) {
				m_thanksMs = -1;
				m_thanksTimer.stopTimer();
			}
			repaint();
		};
		m_thanksTimer.startTimerHz(30);
	}

	// A line in the bar for a few seconds: what was just done, or what went wrong.
	void notice(const juce::String &text, bool bad = false)
	{
		m_flash = text;
		m_flashBad = bad;
		repaint();
		startTimer(4000);
	}

	// ---- the menus ----

	// Shows a list under `anchor` (a rectangle in the bar); `onChoose` gets the chosen row's id, after
	// the list has closed. Nothing is called if the bar has gone by then.
	void openMenu(std::vector<PixelMenu::Item> items, juce::Rectangle<int> anchor, bool alignRight, std::function<void(int)> onChoose)
	{
		auto *editor = getParentComponent();
		if (editor == nullptr)
			return;
		closeCallOut();
		m_menu.reset();
		const auto a = editor->getLocalArea(this, anchor);
		m_menu = std::make_unique<PixelMenu>(std::move(items), a.getWidth(), juce::jmax(80, editor->getHeight() - a.getBottom() - 8));
		const int x = alignRight ? a.getRight() - m_menu->getWidth() : a.getX();
		editor->addAndMakeVisible(*m_menu);
		m_menu->setTopLeftPosition(juce::jlimit(0, juce::jmax(0, editor->getWidth() - m_menu->getWidth()), x), a.getBottom() + 2);
		m_menu->enterModalState(true,
		                        juce::ModalCallbackFunction::create([safe = juce::Component::SafePointer<Bar>(this), onChoose = std::move(onChoose)](int) {
			                        juce::MessageManager::callAsync([safe, onChoose] {
				                        if (safe == nullptr)
					                        return;
				                        const int id = safe->m_menu != nullptr ? safe->m_menu->chosen() : -1;
				                        safe->m_menu.reset();
				                        if (id >= 0)
					                        onChoose(id);
			                        });
		                        }),
		                        false);
	}

	static constexpr int kMpe = 30, kTuning = 31, kTips = 32, kHistory = 33; // MENU > MPE (a machine that plays MPE), MENU > TUNING (one that can be retuned)

	void showMainMenu()
	{
		namespace px = lemus::pixel;
		const bool hasRoms = !m_info.roms.empty() || m_info.artwork.name.isNotEmpty();
		std::vector<PixelMenu::Item> items;
		items.push_back({"STATE...", kState});
		items.push_back({m_without.empty() ? juce::String("ROMS...") : "ADD " + m_without.front().what.toUpperCase() + "...", kRoms, hasRoms});
		items.push_back({juce::String("SKINS: ") + px::kSkins[px::skinIndex()].name + (px::flipped() ? " INV" : "") + "  >", kSkin});
		if (auto *mpe = dynamic_cast<lemus::MpeClient *>(m_proc.machineProcessor()))
			items.push_back({juce::String("MPE: ") + (mpe->mpeOn() ? "ON" : "OFF"), kMpe});
		if (auto *tc = dynamic_cast<lemus::TuningClient *>(m_proc.machineProcessor()))
			items.push_back({"TUNING: " + tc->tuningName().substring(0, 18) + "...", kTuning});
		items.push_back({"SOUND TIPS", kTips});
		items.push_back({"ACID HISTORY", kHistory});
		items.push_back({"ABOUT", kAbout});
		openMenu(std::move(items), m_r.menu, true, [this, bar = this](int id) {
			switch (id) {
			case kHistory:
				launchAt(std::make_unique<Scroller>(std::make_unique<TipsBox>(TipsBox::historyText()), getParentHeight() - getHeight() - 40), anchorOf(m_about));
				break;
			case kTips:
				launchAt(std::make_unique<Scroller>(std::make_unique<TipsBox>(), getParentHeight() - getHeight() - 40), anchorOf(m_about));
				break;
			case kTuning:
				m_tuneChooser = std::make_unique<juce::FileChooser>("Load a tuning (.scl or .tun)", juce::File(), "*.scl;*.tun");
				m_tuneChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
				                           [safe = juce::Component::SafePointer<Bar>(bar)](const juce::FileChooser &fc) {
					                           if (safe == nullptr || !fc.getResult().existsAsFile())
						                           return;
					                           if (auto *tc = dynamic_cast<lemus::TuningClient *>(safe->m_proc.machineProcessor())) {
						                           const auto err = tc->loadTuningFile(fc.getResult());
						                           safe->notice(err.isEmpty() ? "TUNING LOADED: " + tc->tuningName() : err.toUpperCase(), err.isNotEmpty());
					                           }
				                           });
				break;
			case kSkin: showSkinMenu(); break;
			case kMpe:
				if (auto *client = dynamic_cast<lemus::MpeClient *>(m_proc.machineProcessor())) {
					client->setMpe(!client->mpeOn());
					notice(client->mpeOn() ? "MPE ON: NOTES ON CHANNELS 2-16 BEND, SLIDE AND PRESS SEPARATELY" : "MPE OFF");
				}
				break;
			case kState: showState(); break;
			case kRoms: showRoms(); break;
			case kAbout: showAbout(); break;
			default: break;
			}
		});
	}

	// The SKINS list: the current one ticked; choosing one applies it to every open window at once.
	void showSkinMenu()
	{
		namespace px = lemus::pixel;
		std::vector<PixelMenu::Item> items;
		items.push_back({"INVERT ALL SKINS", kSkinFlip, true, px::flipRef()});
		for (int i = 0; i < px::kSkinCount; ++i)
			items.push_back({px::kSkins[i].name, kSkinBase + i, true, i == px::skinIndex()});
		openMenu(std::move(items), m_r.menu, true, [this](int id) {
			if (id == kSkinFlip) {
				px::setFlip(!px::flipRef());
				if (auto *top = getTopLevelComponent())
					top->repaint();
				repaint();
				return;
			}
			if (id < kSkinBase || id >= kSkinBase + px::kSkinCount)
				return;
			px::setSkin(id - kSkinBase);
			if (auto *top = getTopLevelComponent())
				top->repaint();
			repaint();
		});
	}

	// ---- preset labels: one small text file next to the presets, "name<TAB>CATEGORY" per line. ----
	juce::File categoryFile() const { return presetFolder().getChildFile("categories.txt"); }

	std::map<juce::String, juce::String> readCategories() const
	{
		std::map<juce::String, juce::String> out;
		for (const auto &line : juce::StringArray::fromLines(categoryFile().loadFileAsString())) {
			const int tab = line.indexOfChar('\t');
			if (tab > 0)
				out[line.substring(0, tab)] = line.substring(tab + 1).trim();
		}
		return out;
	}

	void writeCategories(const std::map<juce::String, juce::String> &cats) const
	{
		juce::String text;
		for (const auto &[name, cat] : cats)
			if (cat.isNotEmpty())
				text << name << "\t" << cat << "\n";
		presetFolder().createDirectory();
		categoryFile().replaceWithText(text);
	}

	void setCategory(const juce::String &name, const juce::String &cat) const
	{
		auto cats = readCategories();
		if (cat.isEmpty())
			cats.erase(name);
		else
			cats[name] = cat;
		writeCategories(cats);
	}

	void moveCategory(const juce::String &from, const juce::String &to) const
	{
		auto cats = readCategories();
		const auto it = cats.find(from);
		if (it == cats.end())
			return;
		const auto cat = it->second;
		cats.erase(it);
		if (to.isNotEmpty())
			cats[to] = cat;
		writeCategories(cats);
	}

// ---- favourites: favorites.txt next to the presets, one preset name per line. ----
juce::File favFile() const { return presetFolder().getChildFile("favorites.txt"); }
juce::StringArray readFavs() const { return juce::StringArray::fromLines(favFile().loadFileAsString()); }
void setFav(const juce::String &name, bool on) const
{
	auto f = readFavs();
	f.removeEmptyStrings();
	f.removeString(name);
	if (on)
		f.add(name);
	presetFolder().createDirectory();
	favFile().replaceWithText(f.joinIntoString("\n") + "\n");
}

// A menu of the categories for the current preset (or NO LABEL).
	void askLabel()
	{
		const auto name = m_proc.presetName();
		if (name.isEmpty()) {
			notice("SAVE OR LOAD A PRESET FIRST", true);
			return;
		}
		const auto current = readCategories()[name];
		std::vector<PixelMenu::Item> items;
		int id = 1;
		for (auto *c : kCategories)
			items.push_back({c, id++, true, catHas(current, c)});
		items.push_back({{}, 0, false, false, true});
		items.push_back({"NO LABEL", 99, true, current.isEmpty()});
		openMenu(std::move(items), m_r.field, false, [this, name](int pick) {
			if (pick == 99 || pick < 1 || pick > int(sizeof(kCategories) / sizeof(kCategories[0]))) {
				if (pick == 99)
					setCategory(name, {});
				notice(pick == 99 ? "LABELS REMOVED" : "LABELS UNCHANGED");
			} else {
				const auto now = catToggle(readCategories()[name], kCategories[pick - 1]); // ticks add or remove: a preset can have several labels
				setCategory(name, now);
				notice(now.isEmpty() ? juce::String("LABELS REMOVED") : "LABELLED " + catShow(now));
			}
			showPresetPage(m_pageFilter, true);
		});
	}

	// The preset page: names, labels, category filter and the actions. A preset clicked is loaded
	// and the page stays open, so a run of presets can be tried one after another.
	void showPresetPage(const juce::String &filter = {}, bool keepView = false)
	{
		auto *editor = getParentComponent();
		if (editor == nullptr)
			return;
		closeCallOut();
		m_menu.reset();
		m_page.reset();
const auto cats = readCategories();
const auto favs = readFavs();
std::vector<PresetPage::Entry> entries;
		for (const auto &n : presetNames()) {
			const auto it = cats.find(n);
entries.push_back({n, it == cats.end() ? juce::String() : it->second, favs.contains(n)});
		}
		const auto a = editor->getLocalArea(this, m_r.field);
		const int w = juce::jmin(640, editor->getWidth() - 16);
		const int top = a.getBottom() + 4;
		const int h = juce::jlimit(180, 560, editor->getHeight() - top - 8);
		m_page = std::make_unique<PresetPage>(std::move(entries), m_proc.presetName(), filter, w, h);
m_page->onFav = [safe = juce::Component::SafePointer<Bar>(this)](const juce::String &name, bool on) {
	if (safe != nullptr)
		safe->setFav(name, on);
};
m_page->onDrop = [safe = juce::Component::SafePointer<Bar>(this)](const juce::String &name, const juce::String &cat) {
			if (safe != nullptr) {
				safe->setCategory(name, cat);
				safe->notice("LABELLED " + name + " AS " + cat);
			}
		};
		{
			const auto subs = folderNames();
			m_page->setFolders(subs, juce::jmax(0, subs.indexOf(m_proc.presetSubfolder()) + 1));
			m_page->onDropFolder = [safe = juce::Component::SafePointer<Bar>(this), subs](const juce::String &name, int folder) {
				if (safe != nullptr)
					safe->copyPresetTo(name, folder <= 0 || folder > subs.size() ? juce::String() : subs[folder - 1]);
			};
		}
		m_pageOpenedMs = juce::Time::getMillisecondCounter();
		m_page->setSortLabel(m_pageSort);
		if (keepView)
			m_page->restoreView(m_pageQuery, m_pageFirst); // a preset was just clicked: the search and the place in the list stay
		else
			m_pageQuery = {}, m_pageFirst = 0;
		m_pageNames = presetNames();
		editor->addAndMakeVisible(*m_page);
		m_page->setTopLeftPosition(juce::jmax(0, (editor->getWidth() - w) / 2), top);
		m_page->enterModalState(true,
		                        juce::ModalCallbackFunction::create([safe = juce::Component::SafePointer<Bar>(this)](int) {
			                        juce::MessageManager::callAsync([safe] {
				                        if (safe == nullptr || safe->m_page == nullptr)
					                        return;
				                        const int cmd = safe->m_page->chosen();
				                        const int pick = safe->m_page->chosenPreset();
				                        safe->m_pageFilter = safe->m_page->filter();
				                        safe->m_pageSort = safe->m_page->sortLabel();
				                        safe->m_pageQuery = safe->m_page->query();
				                        safe->m_pageFirst = safe->m_page->firstRow();
				                        safe->m_page.reset();
				                        safe->onPageResult(cmd, pick);
			                        });
		                        }),
		                        false);
	}

	void onPageResult(int cmd, int pick)
	{
		if (cmd < 0)
			return;
		if (cmd >= PresetPage::kFolderBase && cmd < PresetPage::kLoadBase) { // a folder tab
			const auto subs = folderNames();
			const int i = cmd - PresetPage::kFolderBase;
			m_proc.setPresetSubfolder(i <= 0 || i > subs.size() ? juce::String() : subs[i - 1]);
			m_pageFilter = {};
			showPresetPage();
			return;
		}
		if (cmd >= PresetPage::kDeleteBase) { // the X on a row
			const int i = cmd - PresetPage::kDeleteBase;
			if (i < m_pageNames.size())
				askDelete(m_pageNames[i], [this] { showPresetPage(m_pageFilter, true); });
			else
				showPresetPage(m_pageFilter, true);
			return;
		}
		if (pick >= 0) {
			if (pick < m_pageNames.size())
				loadPreset(m_pageNames[pick]);
			showPresetPage(m_pageFilter, true);
			return;
		}
		switch (cmd) {
		case PresetPage::kSave: quickSave(); break;
		case PresetPage::kSaveAs: askSaveAs(); break;
		case PresetPage::kLabel: askLabel(); break;
		case PresetPage::kRename: askRename(); break;
		case PresetPage::kDelete: askDelete(); break;
		case PresetPage::kImport: askImport(); break;
		case PresetPage::kFolder: showFolder(); break;
		case PresetPage::kNewFolder: askNewFolder(); break;
		case PresetPage::kMove: askMove(); break;
		case PresetPage::kRandom: { // a random preset from what the page is showing (the label or FAVES chosen, else all)
			const auto cats = readCategories();
			const auto favs = readFavs();
			juce::StringArray pool;
			for (const auto &n : m_pageNames) {
				const auto c = cats.find(n);
				const bool ok = m_pageFilter.isEmpty() || (m_pageFilter == kFavFilter ? favs.contains(n) : (c != cats.end() && catHas(c->second, m_pageFilter)));
				if (ok && n != m_proc.presetName())
					pool.add(n);
			}
			if (pool.isEmpty())
				notice("NO OTHER PRESET TO PICK HERE", true);
			else
				loadPreset(pool[juce::Random::getSystemRandom().nextInt(pool.size())]);
			showPresetPage(m_pageFilter, true);
			break;
		}
		default: break;
		}
	}

	void showPresetMenu()
	{
		const auto names = presetNames();
		const auto current = m_proc.presetName();
		const bool named = current.isNotEmpty();
		std::vector<PixelMenu::Item> items;
		for (int i = 0; i < names.size(); ++i)
			items.push_back({names[i], kPresetBase + i, true, names[i] == current});
		if (names.isEmpty())
			items.push_back({"NO PRESETS YET", 0, false});
		items.push_back({{}, 0, false, false, true});
		items.push_back({"SAVE", kSave, named});
		items.push_back({"SAVE AS...", kSaveAs});
		items.push_back({"RENAME...", kRename, named});
		items.push_back({"DELETE...", kDelete, named});
		items.push_back({{}, 0, false, false, true});
		items.push_back({"IMPORT FILE...", kImport});
		items.push_back({"SHOW PRESET FOLDER", kFolder});
		items.push_back({"NEW FOLDER...", kNewFolder});
		openMenu(std::move(items), m_r.field, false, [this, names](int id) {
			if (id >= kPresetBase) {
				if (id - kPresetBase < names.size())
					loadPreset(names[id - kPresetBase]);
				return;
			}
			switch (id) {
			case kSave: quickSave(); break;
			case kSaveAs: askSaveAs(); break;
			case kRename: askRename(); break;
			case kDelete: askDelete(); break;
			case kImport: askImport(); break;
			case kFolder: showFolder(); break;
			case kNewFolder: askNewFolder(); break;
			default: break;
			}
		});
	}

	// ---- the presets: one file each, in ~/Library/Application Support/Lemus/Presets/<machine>/.
	// A preset file is the same bytes the State pop-up's "Save to file" writes and a DAW project
	// keeps: every control, and the 303's whole pattern memory with the sequencer. ----

	// The machine's own preset folder: where the main list lives and the sub-folders hang from.
	juce::File presetRoot() const
	{
		return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
#if JUCE_MAC
		    .getChildFile("Application Support")
#endif
		    .getChildFile("Lemus")
		    .getChildFile("Presets")
		    .getChildFile(m_info.id);
	}

	// The folder the preset bar is working in: the root, or the sub-folder picked on the preset page.
	juce::File presetFolder() const
	{
		const auto sub = m_proc.presetSubfolder();
		if (sub.isNotEmpty()) {
			const auto f = presetRoot().getChildFile(sub);
			if (f.isDirectory())
				return f;
		}
		return presetRoot();
	}

	juce::StringArray folderNames() const
	{
		juce::StringArray names;
		for (const auto &f : presetRoot().findChildFiles(juce::File::findDirectories, false))
			names.add(f.getFileName());
		names.sortNatural();
		return names;
	}

	void askNewFolder()
	{
		promptName("New folder", {}, [this](const juce::String &name) {
			const auto dir = presetRoot().getChildFile(name);
			if (!dir.isDirectory() && dir.createDirectory().failed()) {
				notice("COULDN'T MAKE THE FOLDER", true);
				return;
			}
			m_proc.setPresetSubfolder(name);
			m_pageFilter = {};
			notice("FOLDER " + name.toUpperCase() + " IS READY");
			showPresetPage();
		});
	}

	// MOVE: the current preset (and its label) goes into another folder, which then becomes the active one.
	void askMove()
	{
		const auto name = m_proc.presetName();
		if (name.isEmpty()) {
			notice("SAVE OR LOAD A PRESET FIRST", true);
			return;
		}
		const auto here = m_proc.presetSubfolder();
		const auto subs = folderNames();
		juce::PopupMenu menu;
		menu.addSectionHeader("MOVE " + name.toUpperCase() + " TO");
		if (here.isNotEmpty())
			menu.addItem(1, "MAIN");
		for (int i = 0; i < subs.size(); ++i)
			if (subs[i] != here)
				menu.addItem(2 + i, subs[i].toUpperCase());
		menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this), [safe = juce::Component::SafePointer<Bar>(this), name, subs](int pick) {
			if (safe == nullptr)
				return;
			if (pick == 0) {
				safe->showPresetPage(safe->m_pageFilter, true);
				return;
			}
			safe->moveCurrentTo(name, pick == 1 ? juce::String() : subs[pick - 2]);
		});
	}

	// A preset dragged onto a folder tab: a copy goes into that folder (with its label), so nothing is lost from the list it came from.
	// The page stays open on the folder it was showing.
	void copyPresetTo(const juce::String &name, const juce::String &target)
	{
		const auto from = presetFolder().getChildFile(name + kPresetExt);
		const auto destDir = target.isEmpty() ? presetRoot() : presetRoot().getChildFile(target);
		const auto dest = destDir.getChildFile(name + kPresetExt);
		const auto where = target.isEmpty() ? juce::String("MAIN") : target.toUpperCase();
		if (!from.existsAsFile()) {
			notice("COULDN'T FIND " + name.toUpperCase(), true);
		} else if (dest.existsAsFile()) {
			notice(name.toUpperCase() + " IS ALREADY IN " + where, true);
		} else if (destDir.createDirectory().failed() || !from.copyFileTo(dest)) {
			notice("COULDN'T COPY IT", true);
		} else {
			const auto cat = readCategories()[name];
			if (cat.isNotEmpty()) { // the label goes along: it lives in the target folder's categories.txt
				const auto here = m_proc.presetSubfolder();
				m_proc.setPresetSubfolder(target);
				setCategory(name, cat);
				m_proc.setPresetSubfolder(here);
			}
			notice("COPIED " + name.toUpperCase() + " TO " + where);
		}
		showPresetPage(m_pageFilter, true);
	}

	void moveCurrentTo(const juce::String &name, const juce::String &target)
	{
		const auto from = presetFolder().getChildFile(name + kPresetExt);
		const auto destDir = target.isEmpty() ? presetRoot() : presetRoot().getChildFile(target);
		auto dest = destDir.getChildFile(name + kPresetExt);
		if (!from.existsAsFile()) {
			notice("SAVE THE PRESET FIRST", true);
			return;
		}
		if (dest.existsAsFile()) {
			notice(name.toUpperCase() + " IS ALREADY IN THAT FOLDER", true);
			return;
		}
		const auto cat = readCategories()[name];
		if (destDir.createDirectory().failed() || !from.moveFileTo(dest)) {
			notice("COULDN'T MOVE IT", true);
			return;
		}
		setCategory(name, {});
		m_proc.setPresetSubfolder(target);
		if (cat.isNotEmpty())
			setCategory(name, cat); // the label goes along (it now lives in the new folder's categories.txt)
		m_pageFilter = {};
		notice("MOVED " + name.toUpperCase() + " TO " + (target.isEmpty() ? juce::String("MAIN") : target.toUpperCase()));
		showPresetPage();
	}

	juce::StringArray presetNames() const
	{
		juce::StringArray names;
		for (const auto &f : presetFolder().findChildFiles(juce::File::findFiles, false, "*" + kPresetExt))
			names.add(f.getFileNameWithoutExtension());
		names.sortNatural();
		return names;
	}

	// A name that is safe as a file name and that the bar's letters can draw: ASCII letters, digits,
	// spaces and - _ ( ) # +.
	static juce::String cleanName(const juce::String &raw)
	{
		juce::String out;
		for (auto c : raw.trim()) {
			if ((c < 128 && juce::CharacterFunctions::isLetterOrDigit(c)) || c == ' ' || c == '-' || c == '_' || c == '(' || c == ')' || c == '#' || c == '+')
				out += juce::String::charToString(c);
		}
		return out.trim().substring(0, 48).trim();
	}

	void loadPreset(const juce::String &name)
	{
		const auto file = presetFolder().getChildFile(name + kPresetExt);
		if (!file.existsAsFile()) {
			notice("PRESET NOT FOUND: " + name, true);
			return;
		}
		const auto error = m_proc.loadStateFrom(file);
		if (error.isNotEmpty()) {
			notice(error, true);
			return;
		}
		m_proc.setPresetName(name);
		notice("LOADED " + name);
	}

	void stepPreset(int dir)
	{
		const auto names = presetNames();
		if (names.isEmpty()) {
			notice("NO PRESETS YET - USE THE SAVE BUTTON");
			return;
		}
const auto current = m_proc.presetName();
int i = names.indexOf(current);
const auto cats = readCategories();
const auto it = cats.find(current);
const juce::String cat = (i >= 0 && it != cats.end()) ? it->second : juce::String();
if (cat.isNotEmpty()) { // stay in this label: NEXT/PREVIOUS visit presets of the same kind, round and round (never a dead end)
	const auto mine = juce::StringArray::fromTokens(cat, ",", "");
	auto shares = [&](const juce::String &other) { // a preset with two labels ("ACID,SEQ") belongs to both
		for (const auto &l : juce::StringArray::fromTokens(other, ",", ""))
			if (mine.contains(l.trim(), true))
				return true;
		return false;
	};
	for (int step = 1; step < names.size(); ++step) {
		const int j = ((i + dir * step) % names.size() + names.size()) % names.size();
		const auto c = cats.find(names[j]);
		if (c != cats.end() && shares(c->second)) {
			loadPreset(names[j]);
			return;
		}
	}
	// nothing else carries this label: step through all the presets instead
}
i = i < 0 ? (dir > 0 ? 0 : names.size() - 1) : (i + dir + names.size()) % names.size();
loadPreset(names[i]);
	}

	void savePreset(const juce::String &name, bool promptLabel = true)
	{
		const auto dir = presetFolder();
		if (dir.createDirectory().failed()) {
			notice("CAN'T MAKE THE PRESET FOLDER", true);
			return;
		}
		const bool isNew = !dir.getChildFile(name + kPresetExt).existsAsFile();
		const auto previous = m_proc.presetName();
		m_proc.setPresetName(name); // so the file carries its own name
		const auto error = m_proc.saveStateTo(dir.getChildFile(name + kPresetExt));
		if (error.isNotEmpty()) {
			m_proc.setPresetName(previous);
			notice(error, true);
			return;
		}
		notice("SAVED " + name);
		startThanks();
		if (promptLabel && isNew && readCategories().count(name) == 0)
			juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Bar>(this)] {
				if (safe != nullptr)
					safe->askLabel(); // a new preset: pick its label now (Escape to skip)
			});
	}

	// INIT: every knob and switch of the sound goes back to its factory value, the settings the 303 originally had, with every DNA mod off.
	// The clock, the volume, the sequencer mode and track, the random buttons, SMOOTH, the hardware calibration (TRIM) and the patterns are left alone, and the preset name is cleared so that the next
	// SAVE can never overwrite the preset that was loaded.
	void askInit()
	{
		confirm("Initialize the sound?", "Every knob and switch goes back to the original TB-303 settings, with all the DNA mods off. Your patterns are not touched. The current sound is lost unless you saved it.", "Init", [safe = juce::Component::SafePointer<Bar>(this)] {
			if (safe == nullptr)
				return;
			if (auto *mp = safe->m_proc.machineProcessor()) {
				static const juce::StringArray keep{"tempo", "sync", "volume", "genrandom", "genwild", "gensafe", "patchrandom", "selectrandom", "smooth", "patscale", "microtune", "arpmode", "arplatch", "arptwo", "scalelock", "seqtwo", "mode", "track", "tm1", "tm2", "tm3", "tm4", "tm5", "tm6", "fullcutoff"};
				for (auto *prm : mp->getParameters())
					if (auto *pid = dynamic_cast<juce::AudioProcessorParameterWithID *>(prm))
						if (!keep.contains(pid->paramID))
							pid->setValueNotifyingHost(pid->getDefaultValue());
			}
			safe->m_proc.setPresetName({});
			safe->notice("SOUND INITIALIZED");
			safe->repaint();
		});
	}

	void quickSave()
	{
		const auto name = m_proc.presetName();
		if (name.isEmpty())
			askSaveAs();
		else if (presetFolder().getChildFile(name + kPresetExt).existsAsFile()) // a stray click must not overwrite a patch
			confirm("Are you sure?", "Save over \"" + name + "\"? The saved preset will be replaced by the sound and patterns as they are now.", "Save", [this, name] { savePreset(name); });
		else
			savePreset(name);
	}

	void askSaveAs()
	{
		// The pixel window asks for the name and what kind of sound it is, together.
		const auto current = m_proc.presetName();
		PixelDialog::Options o;
		o.title = "Save preset as";
		o.message = "Name it, then pick what kind of sound it is (one label or several).";
		o.okLabel = "SAVE";
		o.name = current;
		o.withName = o.withCats = true;
		o.folders = folderNames(); // the user's own folders are places to save into
		o.withFolders = !o.folders.isEmpty();
		o.folder = m_proc.presetSubfolder();
		if (current.isNotEmpty()) {
			const auto cats = readCategories();
			const auto it = cats.find(current);
			if (it != cats.end())
				o.cat = it->second;
		}
		showDialog(o, [this, current, wasFolders = o.withFolders](const juce::String &rawName, const juce::String &cat) {
			const auto name = cleanName(rawName);
			if (name.isEmpty()) {
				notice("THAT NAME HAS NO LETTERS OR DIGITS", true);
				return;
			}
			if (wasFolders && m_dialogFolder != m_proc.presetSubfolder())
				m_proc.setPresetSubfolder(m_dialogFolder); // saves (and labels) go to the folder picked
			auto finish = [this, name, cat] {
				if (cat.isNotEmpty())
					setCategory(name, cat);
				savePreset(name, cat.isNotEmpty()); // a kind already picked: no second question
			};
			if (name != current && presetFolder().getChildFile(name + kPresetExt).existsAsFile())
				confirm("Replace preset", "A preset called \"" + name + "\" already exists. Replace it with the current sound and patterns?", "Replace", finish);
			else
				finish();
		});
	}

	void askRename()
	{
		const auto old = m_proc.presetName();
		if (old.isEmpty())
			return;
		promptName("Rename preset", old, [this, old](const juce::String &name) {
			if (name == old)
				return;
			const auto dir = presetFolder();
			const auto from = dir.getChildFile(old + kPresetExt), to = dir.getChildFile(name + kPresetExt);
			if (to.existsAsFile()) {
				notice("A PRESET CALLED " + name + " ALREADY EXISTS", true);
				return;
			}
			if (from.existsAsFile() && !from.moveFileTo(to)) {
				notice("COULDN'T RENAME IT", true);
				return;
			}
			moveCategory(old, name);
			if (readFavs().contains(old)) {
				setFav(old, false);
				setFav(name, true);
			}
			m_proc.setPresetName(name);
			notice("RENAMED TO " + name);
		});
	}

	void askDelete(juce::String name = {}, std::function<void()> then = {})
	{
		if (name.isEmpty())
			name = m_proc.presetName();
		if (name.isEmpty())
			return;
		confirm("Delete preset", "Move the preset \"" + name + "\" to the Trash? The instrument keeps its current sound and patterns.", "Delete", [this, name, then] {
			const auto file = presetFolder().getChildFile(name + kPresetExt);
			if (file.existsAsFile() && !file.moveToTrash()) {
				notice("COULDN'T DELETE IT", true);
				return;
			}
			moveCategory(name, {});
			setFav(name, false);
			if (m_proc.presetName() == name)
				m_proc.setPresetName({});
			notice("DELETED " + name);
			if (then)
				then();
		});
	}

	void askImport()
	{
		m_chooser = std::make_unique<juce::FileChooser>("Import a preset or a saved state", juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*");
		m_chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
		                       [safe = juce::Component::SafePointer<Bar>(this)](const juce::FileChooser &fc) {
			                       if (safe != nullptr && fc.getResult() != juce::File())
				                       safe->importFile(fc.getResult());
		                       });
	}

	// Copies a state file into the preset folder and loads it; a file that isn't this machine's
	// state is refused by the load and the copy removed.
	void importFile(const juce::File &src)
	{
		auto name = cleanName(src.getFileNameWithoutExtension());
		if (name.isEmpty())
			name = "IMPORTED";
		const auto dir = presetFolder();
		if (dir.createDirectory().failed()) {
			notice("CAN'T MAKE THE PRESET FOLDER", true);
			return;
		}
		auto dest = dir.getChildFile(name + kPresetExt);
		for (int n = 2; dest.existsAsFile(); ++n)
			dest = dir.getChildFile(name + " " + juce::String(n) + kPresetExt);
		if (!src.copyFileTo(dest)) {
			notice("COULDN'T COPY THE FILE", true);
			return;
		}
		const auto error = m_proc.loadStateFrom(dest);
		if (error.isNotEmpty()) {
			dest.deleteFile();
			notice(error, true);
			return;
		}
		m_proc.setPresetName(dest.getFileNameWithoutExtension());
		notice("IMPORTED " + dest.getFileNameWithoutExtension());
	}

	void showFolder()
	{
		const auto dir = presetFolder();
		if (dir.createDirectory().failed() || !dir.startAsProcess())
			notice("COULDN'T OPEN THE PRESET FOLDER", true);
	}

	// A small window asking for a name; `done` gets the cleaned name, and only while the bar is still
	// there.
	void showDialog(PixelDialog::Options o, std::function<void(const juce::String &, const juce::String &)> done)
	{
		auto *editor = getParentComponent();
		if (editor == nullptr)
			return;
		closeCallOut();
		m_menu.reset();
		m_dialog = std::make_unique<PixelDialog>(std::move(o), editor->getWidth() - 16);
		editor->addAndMakeVisible(*m_dialog);
		m_dialog->setTopLeftPosition(juce::jmax(0, (editor->getWidth() - m_dialog->getWidth()) / 2),
		                             juce::jmax(8, (editor->getHeight() - m_dialog->getHeight()) / 3));
		m_dialog->enterModalState(true,
		                          juce::ModalCallbackFunction::create([safe = juce::Component::SafePointer<Bar>(this), done = std::move(done)](int) {
			                          juce::MessageManager::callAsync([safe, done] {
				                          if (safe == nullptr || safe->m_dialog == nullptr)
					                          return;
				                          const bool ok = safe->m_dialog->accepted();
				                          const auto name = safe->m_dialog->name(), cat = safe->m_dialog->cat();
				                          safe->m_dialogFolder = safe->m_dialog->folder();
				                          safe->m_dialog.reset();
				                          if (ok)
					                          done(name, cat);
			                          });
		                          }),
		                          false);
		m_dialog->grabKeyboardFocus();
	}

	void promptName(const juce::String &title, const juce::String &initial, std::function<void(const juce::String &)> done)
	{
		if (m_pixel && getParentComponent() != nullptr) {
			PixelDialog::Options o;
			o.title = title;
			o.message = "Letters, numbers, spaces and - _ ( ) # + are kept.";
			o.name = initial;
			o.withName = true;
			showDialog(o, [this, done = std::move(done)](const juce::String &raw, const juce::String &) {
				const auto name = cleanName(raw);
				if (name.isEmpty())
					notice("THAT NAME HAS NO LETTERS OR DIGITS", true);
				else
					done(name);
			});
			return;
		}
		auto *w = new juce::AlertWindow(title, "Letters, numbers, spaces and - _ ( ) # + are kept.", juce::MessageBoxIconType::NoIcon, getTopLevelComponent());
		w->addTextEditor("name", initial, "Name");
		w->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
		w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
		w->enterModalState(true,
		                   juce::ModalCallbackFunction::create([safe = juce::Component::SafePointer<Bar>(this),
		                                                        window = juce::Component::SafePointer<juce::AlertWindow>(w), done = std::move(done)](int result) {
			                   if (result != 1 || safe == nullptr || window == nullptr)
				                   return;
			                   const auto name = cleanName(window->getTextEditorContents("name"));
			                   if (name.isEmpty())
				                   safe->notice("THAT NAME HAS NO LETTERS OR DIGITS", true);
			                   else
				                   done(name);
		                   }),
		                   true);
	}

	void confirm(const juce::String &title, const juce::String &message, const juce::String &action, std::function<void()> done)
	{
		if (m_pixel && getParentComponent() != nullptr) {
			PixelDialog::Options o;
			o.title = title;
			o.message = message;
			o.okLabel = action;
			showDialog(o, [done = std::move(done)](const juce::String &, const juce::String &) { done(); });
			return;
		}
		juce::AlertWindow::showAsync(juce::MessageBoxOptions()
		                                 .withIconType(juce::MessageBoxIconType::WarningIcon)
		                                 .withTitle(title)
		                                 .withMessage(message)
		                                 .withButton(action)
		                                 .withButton("Cancel")
		                                 .withAssociatedComponent(getTopLevelComponent()),
		                             [safe = juce::Component::SafePointer<Bar>(this), done = std::move(done)](int result) {
			                             if (result == 1 && safe != nullptr)
				                             done();
		                             });
	}

	LemusProcessor &m_proc;
	const lemus::MachineInfo &m_info;
	const bool m_pixel; // the TB-303 gets the pixel-style preset bar; the other machines keep theirs
	std::vector<lemus::RomSpec> m_without;
	juce::String m_flash;
	bool m_flashBad = false;
	std::function<void(const juce::String &)> m_onReloaded;
	std::function<void()> m_onWhatsNew;
	Pill m_about{"About"};
	Pill m_state{"State"};
	Pill m_roms{"ROMs"};
	Pill m_update{"Update", Pill::Kind::Outline, col::accent};
	int m_buttonsLeft = 0;
	Rects m_r;
	Hit m_hit = Hit::None;
	std::unique_ptr<PixelMenu> m_menu;
	std::unique_ptr<juce::FileChooser> m_tuneChooser;
	std::unique_ptr<PresetPage> m_page;
	// A click anywhere outside the open preset page (the instrument, the bar) closes it, whatever the host does with the click.
	struct OutsideClick final : juce::MouseListener {
		explicit OutsideClick(Bar &b) : bar(b) {}
		void mouseDown(const juce::MouseEvent &e) override
		{
			// The click that opened the page (on PRESETS or the browse button) reaches this listener after the page exists: it must not close it again.
			if (juce::Time::getMillisecondCounter() - bar.m_pageOpenedMs < 300)
				return;
			if (bar.m_page != nullptr && e.eventComponent != bar.m_page.get() && !bar.m_page->isParentOf(e.eventComponent))
				bar.m_page->exitModalState(0);
		}
		Bar &bar;
	} m_outside{*this};
	std::unique_ptr<PixelDialog> m_dialog;
	juce::String m_pageFilter;
	juce::String m_pageQuery;
	juce::uint32 m_pageOpenedMs = 0;
	int m_pageFirst = 0;
	bool m_pageSort = false; // BY LABEL / A-Z survives the page reopening after each preset click
	juce::String m_dialogFolder; // the folder picked in the last Save As window
	juce::StringArray m_pageNames;
	std::unique_ptr<juce::FileChooser> m_chooser;
	juce::SharedResourcePointer<LemusLook> m_look;
	juce::SharedResourcePointer<lemus::updates::Checker> m_checker;
	lemus::updates::Release m_release;
	std::unique_ptr<juce::Component> m_callOutContent; // outlives the box that shows it
	std::unique_ptr<juce::CallOutBox> m_callOut;
};

//==============================================================================
void LemusEditor::Constrainer::checkBounds(juce::Rectangle<int> &bounds, const juce::Rectangle<int> &previous,
                                           const juce::Rectangle<int> &limits, bool top, bool left, bool bottom, bool right)
{
	auto *inner = m_editor.m_inner != nullptr ? m_editor.m_inner->getConstrainer() : nullptr;
	if (inner == nullptr) {
		ComponentBoundsConstrainer::checkBounds(bounds, previous, limits, top, left, bottom, right);
		return;
	}
	auto area = bounds.withTrimmedTop(kBarHeight);
	inner->checkBounds(area, previous.withTrimmedTop(kBarHeight), limits.isEmpty() ? limits : limits.withTrimmedTop(kBarHeight), top, left,
	                   bottom, right);
	bounds = area.withTop(area.getY() - kBarHeight);
}

//==============================================================================
// JUCE (8.0.15) forgets a processor's open editor only through editorBeingDeleted(), as a plugin
// wrapper calls it: the machine's editor this window deletes must be let go of the same way, or the
// machine's next createEditorIfNeeded() gives nothing and the window falls back to a generic editor.
// Retired machines stay alive (LemusProcessor::m_retired), so the editor's processor is still there.
static void deleteMachineEditor(std::unique_ptr<juce::AudioProcessorEditor> &editor)
{
	if (editor != nullptr)
		editor->processor.editorBeingDeleted(editor.get());
	editor.reset();
}

LemusEditor::LemusEditor(LemusProcessor &p) : AudioProcessorEditor(&p), m_proc(p)
{
	lemus::panel::useKeyboardLayout();
	setConstrainer(&m_constrainer);
	m_proc.addChangeListener(this);
	showCurrentMachine();
}

LemusEditor::~LemusEditor()
{
	m_proc.removeChangeListener(this);
	if (m_inner != nullptr)
		m_inner->removeComponentListener(this);
	deleteMachineEditor(m_inner);
}

void LemusEditor::changeListenerCallback(juce::ChangeBroadcaster *)
{
	showCurrentMachine();
}

void LemusEditor::showCurrentMachine()
{
	auto *machine = m_proc.machineProcessor();
	if (machine != nullptr && machine == m_innerFor) {
		if (m_proc.artworkVersion() != m_innerArtwork)
			showMachineEditor(); // its artwork changed: the panel is drawn again
		return;
	}
	if (m_inner != nullptr)
		m_inner->removeComponentListener(this);
	deleteMachineEditor(m_inner);
	m_whatsNew.reset();
	m_prompt.reset();
	m_bar.reset();
	m_picker.reset();
	m_innerFor = machine;

	if (machine == nullptr) {
		// The picker's buttons call back into this editor, which replaces the picker; the
		// processor's change message does that, after the click has finished.
		m_picker = std::make_unique<Picker>(m_proc, [this] { refresh(); });
		addAndMakeVisible(*m_picker);
		setResizable(false, false);
		m_constrainer.setSizeLimits(kPickerWidth, kPickerHeight, kPickerWidth, kPickerHeight);
		setSize(kPickerWidth, kPickerHeight);
		resized();
		return;
	}

	m_innerArtwork = m_proc.artworkVersion();
	m_inner.reset(machine->createEditorIfNeeded());
	if (m_inner == nullptr)
		m_inner = std::make_unique<juce::GenericAudioProcessorEditor>(*machine);
	const auto left = m_flashUntil - juce::Time::currentTimeMillis();
	const auto flash = [safe = juce::Component::SafePointer<LemusEditor>(this)](const juce::String &text) {
		if (safe != nullptr) {
			safe->m_flash = text;
			safe->m_flashUntil = juce::Time::currentTimeMillis() + 8000;
		}
	};
	m_bar = std::make_unique<Bar>(m_proc, left > 0 ? m_flash : juce::String(), int(left), flash, [this] { showWhatsNew(); });
	addAndMakeVisible(*m_bar);
	addAndMakeVisible(*m_inner);
	m_inner->addComponentListener(this);
	if (!m_proc.romsWithout().empty() && !lemus::romPromptAnswered(m_proc.machine()->id)) {
		// Closed after the click that answered it has finished.
		m_prompt = std::make_unique<RomPrompt>(m_proc, flash, [safe = juce::Component::SafePointer<LemusEditor>(this)] {
			juce::MessageManager::callAsync([safe] {
				if (safe != nullptr)
					safe->m_prompt.reset();
			});
		});
		addAndMakeVisible(*m_prompt);
	}

	if (auto *c = m_inner->getConstrainer())
		m_constrainer.setSizeLimits(c->getMinimumWidth(), c->getMinimumHeight() + kBarHeight, c->getMaximumWidth(),
		                            c->getMaximumHeight() + kBarHeight);
	setResizable(m_inner->isResizable(), false);
	setSize(m_inner->getWidth(), m_inner->getHeight() + kBarHeight);
	resized();
}

void LemusEditor::showMachineEditor()
{
	// The same machine, its editor built again (behind the bar's pop-ups and the prompts).
	auto *machine = m_proc.machineProcessor();
	m_innerArtwork = m_proc.artworkVersion();
	if (m_inner != nullptr)
		m_inner->removeComponentListener(this);
	deleteMachineEditor(m_inner);
	m_inner.reset(machine->createEditorIfNeeded());
	if (m_inner == nullptr)
		m_inner = std::make_unique<juce::GenericAudioProcessorEditor>(*machine);
	addAndMakeVisible(*m_inner, 0);
	m_inner->addComponentListener(this);
	resized();
}

void LemusEditor::showWhatsNew()
{
	// Not over the ROM prompt (it waits for the next time), nor twice.
	const auto release = lemus::updates::newer();
	if (release.version.isEmpty() || m_prompt != nullptr || m_whatsNew != nullptr)
		return;
	// Closed after the click that answered it has finished.
	m_whatsNew = std::make_unique<WhatsNew>(release, [safe = juce::Component::SafePointer<LemusEditor>(this)] {
		juce::MessageManager::callAsync([safe] {
			if (safe != nullptr)
				safe->m_whatsNew.reset();
		});
	});
	addAndMakeVisible(*m_whatsNew);
	resized();
}

bool LemusEditor::isInterestedInFileDrag(const juce::StringArray &files)
{
	if (m_inner == nullptr || m_proc.machine() == nullptr || m_proc.machine()->roms.empty())
		return false;
	for (const auto &f : files) { // the drawer takes .wav / .scl / .tun itself
		const juce::File file(f);
		if (!(file.hasFileExtension("wav") || file.hasFileExtension("scl") || file.hasFileExtension("tun")))
			return true;
	}
	return false;
}

void LemusEditor::filesDropped(const juce::StringArray &files, int, int)
{
	const auto *info = m_proc.machine();
	if (info == nullptr)
		return;
	auto say = [this, ed = this](const juce::String &text) {
		m_flash = text;
		m_flashUntil = juce::Time::currentTimeMillis() + 8000;
		juce::MessageManager::callAsync([safe = juce::Component::SafePointer<LemusEditor>(ed)] {
			if (safe != nullptr)
				safe->showCurrentMachine();
		});
	};
	const auto roms = m_proc.romsWithout();
	if (roms.empty())
		return say("ALL ROMS ARE ALREADY LOADED");
	auto hasAny = [&roms](const juce::File &folder) {
		auto r = roms;
		std::vector<lemus::RomSpec> missing;
		lemus::romfolder::load(folder, r, &missing);
		return missing.size() < r.size();
	};
	for (const auto &path : files) {
		const juce::File file(path);
		if (file.isDirectory()) { // a folder that has it becomes the ROM folder
			if (hasAny(file)) {
				changeRomFolder(*info, file);
				return say(m_proc.reloadWithRoms() ? "ROM FOLDER SET: " + file.getFileName().toUpperCase() + ". THE ROM IS LOADED; YOUR SETTINGS ARE KEPT"
				                                   : "FOUND IN THAT FOLDER, BUT IT DIDN'T LOAD. TRY ROMS... > RESCAN");
			}
			continue;
		}
		if (!file.existsAsFile())
			continue;
		const auto check = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("lemus-rom", "");
		const bool ok = check.createDirectory() && file.copyFileTo(check.getChildFile(file.getFileName())) && hasAny(check);
		check.deleteRecursively();
		if (!ok)
			continue;
		const auto folder = lemus::romfolder::location(info->id);
		auto target = folder.getChildFile(file.getFileName());
		if (target.exists() && !target.hasIdenticalContentTo(file))
			target = folder.getNonexistentChildFile(file.getFileNameWithoutExtension(), file.getFileExtension());
		if (!target.exists() && !(folder.createDirectory() && file.copyFileTo(target)))
			return say("COULDN'T COPY THE ROM INTO " + shortPath(folder).toUpperCase());
		return say(m_proc.reloadWithRoms() ? "ROM ADDED AND LOADED; YOUR SETTINGS ARE KEPT"
		                                   : "ROM COPIED, BUT IT DIDN'T LOAD. TRY ROMS... > RESCAN");
	}
	say("THAT FILE ISN'T THE ROM THIS NEEDS (CHECKSUM DOESN'T MATCH)");
}

void LemusEditor::refresh()
{
	// After the click that asked for it has finished: the picker is replaced.
	juce::MessageManager::callAsync([safe = juce::Component::SafePointer<LemusEditor>(this)] {
		if (safe != nullptr && !safe->m_proc.retryMissing()) // the session's machine, if it can load now
			safe->showCurrentMachine();
	});
}

void LemusEditor::componentMovedOrResized(juce::Component &c, bool, bool wasResized)
{
	// The machine editor resized itself (its own corner): follow it.
	if (wasResized && !m_layingOut && &c == m_inner.get())
		setSize(c.getWidth(), c.getHeight() + kBarHeight);
}

void LemusEditor::paint(juce::Graphics &g)
{
	g.fillAll(col::ground);
}

void LemusEditor::resized()
{
	const juce::ScopedValueSetter<bool> layingOut(m_layingOut, true);
	auto b = getLocalBounds();
	if (m_picker != nullptr)
		m_picker->setBounds(b);
	if (m_bar != nullptr)
		m_bar->setBounds(b.removeFromTop(kBarHeight));
	if (m_inner != nullptr)
		m_inner->setBounds(b);
	if (m_prompt != nullptr)
		m_prompt->setBounds(getLocalBounds());
	if (m_whatsNew != nullptr)
		m_whatsNew->setBounds(getLocalBounds());
}
