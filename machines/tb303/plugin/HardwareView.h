#pragma once

#include "PluginProcessor.h"
#include "host/PanelFrame.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>
#include <map>
#include <memory>

class TB303ModsPanel;

// The TB-303's top panel, drawn from the measured layout (docs/panel.json -> PanelData.h) at
// 4 px/mm, with a slim plugin bar underneath. Knobs drag vertically (shift for fine, double
// click resets), the rotary switches click or drag between detents, keys press and release
// like the real ones, and the LEDs show the firmware's matrix. The computer keyboard plays
// the panel keys; '?' lists them.
//
// SERVICE on the bar takes the panel off (HardwareService.cpp): the boards as the service notes
// draw them, every part where the board has it; the six trimmers turn on the board or from their
// controls on the right, where the one picked lights up on the board and the scope, counter and
// meter hook onto its check point. Under them, PARTS: VR3, CUT OFF's pot, whose law units differ
// in (how high full CUT OFF reaches), turned from its row there; the dot on SERVICE shows a
// trimmer or the part off the factory's.
class HardwareView : public juce::Component, private juce::Timer {
public:
	// The key list (?) shown or not: the editor's --keys snapshot.
	void showKeys(bool on, int page = 0)
	{
		m_showHelp = on;
		m_helpPage = page;
		repaint();
	}
	static constexpr float kPxPerMm = 4.0f;
	static constexpr int kPanelHeight = 568;
	static constexpr int kBarHeight = 40;
	static constexpr int kWidth = 1200, kHeight = kPanelHeight + kBarHeight;
	// The MODS surface is a drawer below the bar, not a pop-up over the panel: opening it grows
	// the editor window and leaves the whole front panel visible.
	static constexpr int kDrawerHeight = 472;

	explicit HardwareView(TB303Processor &);

	int desiredHeight() const { return kHeight + (m_modsOpen ? kDrawerHeight : 0); }
	bool modsOpen() const { return m_modsOpen; }
	void setModsOpen(bool open);
	void setModsPage(int page);
	// Called by the editor after the drawer opens or closes, so the window can take its new height.
	std::function<void()> onModsToggled;
	~HardwareView() override;

	void paint(juce::Graphics &) override;
	// The view is sized by the editor to include the drawer when it is open. Keep the drawer
	// attached to the bottom edge of the view on every layout, rather than using a height
	// captured when the drawer was constructed.
	void resized() override;
	// The window is being resized (the editor scales the view). The panel and the boards are
	// cached as images at the screen's scale; while resizing goes on the old ones are stretched,
	// and they are redrawn once it has stopped: a redraw takes 35-160 ms, too long for every step.
	void resizing() { m_resizedAt = juce::Time::getMillisecondCounter(); }
	void mouseMove(const juce::MouseEvent &) override;
	void mouseExit(const juce::MouseEvent &) override;
	void mouseDown(const juce::MouseEvent &) override;
	void mouseDrag(const juce::MouseEvent &) override;
	void mouseUp(const juce::MouseEvent &) override;
	void mouseDoubleClick(const juce::MouseEvent &) override;
	void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;
	bool keyPressed(const juce::KeyPress &) override;
	bool keyStateChanged(bool isKeyDown) override;
	void focusLost(FocusChangeType) override;

private:
	struct Knob {
		int element;
		const char *param;
	};
	static bool isBarKnob(const Knob &k); // the SPREAD knobs, which sit in the bar
	struct Switch {
		int element;
		const char *param;
		std::vector<float> detentsDeg;
	};
	struct Key {
		int element;
		int key; // Machine::Key, or -1 for RUN/STOP
	};
	struct Led {
		int element;
		tb303::Machine::Led led;
	};
	// TrimRow and TrimSlider: index 0-5 a trimmer's control, kPart the part's (PARTS, under them).
    enum class HitKind { None, PatchRandom, BarPatch, BarSelect, BarMidi, BarDeclick, VoiceCount, TimeDiv, DriveSwitch, BarUnison, BarSmooth, Random, RandomWild, RandomSafe, ControlText, Knob, Switch, Key, Waveform, VelocityDestination, FilterMode, FilterSlope, SubOctave, SubSync, Quality, Drone, Sid, UserWave, FilterType, Voices, AttackDest, SweepSpeed, AccentSweepMode, ResonanceRange, LfoDestination, Lfo2Destination, Lfo2Wave, Lfo2Mode, LfoWave, LfoMode, Trimmer, TrimRow, TrimSlider, BarSync, BarService, BarMods, BarHelp };
	// The bar's items, left to right.
	enum class BarItem { Sync, Service, Mods, Help };
	juce::Rectangle<float> barRect(BarItem) const;
	bool offFactory() const; // a trimmer off the factory's trim, or the part off its default: the dot on SERVICE
	struct Hit {
		HitKind kind = HitKind::None;
		int index = -1;
	};

	void timerCallback() override;
	void layoutModsDrawer(); // keeps the drawer on the view's bottom edge after a resize
	Hit hitTest(juce::Point<float> p) const;
	juce::Point<float> toMm(juce::Point<float> p) const { return p / kPxPerMm; }

	void renderStatic(juce::Graphics &);
	void drawElement(juce::Graphics &, int index);
	void drawKnob(juce::Graphics &, const Knob &, float value01, bool hover);
	void drawSwitch(juce::Graphics &, const Switch &, int position, bool hover);
	void drawKey(juce::Graphics &, const Key &, bool down);
	bool ledOnSharpBand(juce::Point<float> c) const;
    void drawLed(juce::Graphics &, const Led &, float level);
	void drawWaveformSwitch(juce::Graphics &, int position);
    void drawVelocityDestinationSwitch(juce::Graphics &, int position);
    void drawFilterModeSwitch(juce::Graphics &, int position);
	void drawFilterSlopeSwitch(juce::Graphics &, int position);
    void drawSweepSpeedSwitch(juce::Graphics &, int position);
    void drawAccentSweepModeSwitch(juce::Graphics &, int position);
    void drawResonanceRangeSwitch(juce::Graphics &, int position);
	void drawLfoDestinationSwitch(juce::Graphics &, int position);
	void drawLfo2DestinationSwitch(juce::Graphics &, int position);
	void drawLfo2WaveSwitch(juce::Graphics &, int position);
	void drawLfo2ModeSwitch(juce::Graphics &, int position);
	void drawLfoWaveSwitch(juce::Graphics &, int position);
	void drawLfoModeSwitch(juce::Graphics &, int position);
    void drawSubOctaveSwitch(juce::Graphics &, int position);
    void drawSubSyncSwitch(juce::Graphics &, int position); // 0 OFF, 1 SOFT, 2 HARD
    void drawQualitySwitch(juce::Graphics &, int position);
    void drawDroneSwitch(juce::Graphics &, bool on);
    void drawSidSwitch(juce::Graphics &, bool on);
    void drawUserWaveSwitch(juce::Graphics &, bool on);
    void drawCritter(juce::Graphics &);
    void drawFilterTypeSwitch(juce::Graphics &, int position);
    void drawVoicesSwitch(juce::Graphics &, bool poly);
    void drawVoiceCountSwitch(juce::Graphics &, int count, bool poly);
    void drawTimeDivSwitch(juce::Graphics &, int position);
    void drawDriveSwitch(juce::Graphics &, bool post);
    int filterModePosition() const;
    void drawPatternGlow(juce::Graphics &);
    void drawMeter(juce::Graphics &); // the thin stereo level meter between the badge and the panel's left edge
    float m_meterShown[2] {0.0f, 0.0f};
    void drawAttackDestSwitch(juce::Graphics &, int position);
    void drawQualityTip(juce::Graphics &);
	void drawBar(juce::Graphics &);
	void drawBarScope(juce::Graphics &, int x);
	int scopeBarX() const;
	juce::Rectangle<int> smoothPillRect() const; // the blue SMOOTH pill, right of MODS (where the status text starts)
	juce::Rectangle<int> unisonPillRect() const; // the orange UNISON pill, left of EXPORT MIDI
	juce::Rectangle<int> declickPillRect() const; // DECLICK (a patch setting), between REVERB and RANDOM SELECT
	juce::Rectangle<int> midiPillRect() const;  // EXPORT MIDI, left of RANDOM SELECT
	juce::Rectangle<int> selectPillRect() const; // the red RANDOM SELECT pill, left of RANDOM PATCH
	std::unique_ptr<juce::FileChooser> m_midiChooser;
	void exportMidi();
	juce::Rectangle<int> patchPillRect() const; // the RANDOM PATCH pill, left of the scope
	static constexpr int kScopeW = 76, kScopeH = 26;
	void drawHelp(juce::Graphics &);
	void releaseTextFocus();
	void drawTooltip(juce::Graphics &);
	void drawKeyGaps(juce::Graphics &g, float phys);

	// Service (HardwareService.cpp). Positions there are view px, from board mm.
public:
	void setService(bool on); // SERVICE on the bar; kept in the state ("service")
	bool service() const { return m_service; }
	// Standalone self-test (--service-test): clicks and drags through the service view with
	// synthetic mouse events and reports each check ("ok ..." or "FAIL ...").
	juce::StringArray serviceSelfTest();
	// What's picked on the right: 0-5 for TM1-TM6 (lit on the board, the instruments on its check
	// point), kPart for the part under PARTS: VR3, CUT OFF's pot, whose law sets how high full CUT
	// OFF reaches ("fullcutoff"; units differ in it). With the part picked the instruments stay as
	// for TM3, on the filter.
	static constexpr int kPart = 6;
	void setServiceTrim(int trim);
	int serviceTrim() const { return m_trim; }
	juce::String scopeReading() const { return m_scopeReading; }
private:
	void renderServiceStatic(juce::Graphics &);
	bool m_plexiRender = false; // the board is being drawn for PLEXI (no pot housings)
	void drawPlexiBoard(juce::Graphics &g, juce::Rectangle<float> faceMm); // PLEXI: the real board (as SERVICE draws it) under the top half
	void paintService(juce::Graphics &);
	Hit hitTestService(juce::Point<float> p) const;
	juce::Point<float> servicePos(int element) const;    // a knob's pot, a switch, an LED
	juce::Point<float> trimmerPos(int i) const;          // TM1-TM6
	juce::Point<float> waveformPos() const;              // S1, the WAVEFORM switch
	juce::Rectangle<float> serviceKey(int keyIndex) const; // a key's switch on the switch board
	juce::Rectangle<float> trimRow(int i) const;         // a trimmer's control on the right (kPart: the part's)
	juce::Rectangle<float> trimTrack(int i) const;       // its track (0 at the left, fully clockwise at the right)
	static const char *pickId(int i);                    // the parameter a row turns: a trimmer's, or "fullcutoff"
	int scopeTrim() const { return m_trim < kPart ? m_trim : 2; } // the trimmer the instruments are set up for
	void drawServiceParts(juce::Graphics &);
	void drawTrimmer(juce::Graphics &, int index);
	void drawPicked(juce::Graphics &);
	void drawProbes(juce::Graphics &);
	void drawInstruments(juce::Graphics &);
	void drawScope(juce::Graphics &, juce::Rectangle<float> screen);
	void drawTrimmerList(juce::Graphics &);
	void updateScope();
	juce::String trimmerText(int index) const;
	void resetTrim(int index);
	void nudgeTrim(int index, float delta);

	float paramValue(const char *id) const;
	void setParamValue(const char *id, float v);
	juce::String paramText(const char *id) const;
	void pressKey(int keyIndex, bool down);
	void releaseAllKeys();

	TB303Processor &m_proc;
	std::vector<Knob> m_knobs;
	std::vector<Switch> m_switches;
	std::vector<Key> m_keys;
	std::vector<Led> m_leds;
	std::map<std::string, lemus::Mark> m_logos; // by the panel's logo id

	juce::Image m_static;
	juce::Image m_dnaLogo, m_badge, m_dna303; // the baked-in logo and badge, ready to draw
	float m_staticScale = 0;
	int m_skinSeen = -1; // the skin the panel colours were last set up for
	juce::Image m_swLayer; // the slide switches, drawn once and reused until one moves
	juce::String m_swKey;
	float m_swScale = 0;
	uint32_t m_resizedAt = 0;
	float m_subLevelBefore = -1.0f; // SUB LEVEL before the SUB switch position raised it, or -1
    bool m_staticDraft = false; // the static layer on screen is the quick 1x draft
	uint32_t m_draftAt = 0;
	// Whether a cached image drawn at scale `drawnAt` is to be redrawn for `phys` now.
	bool redrawCache(const juce::Image &image, float drawnAt, float phys) const;

	TB303Processor::Snapshot m_snap;
	Hit m_hover, m_drag;
	float m_dragStartValue = 0;
	juce::Point<float> m_dragStart;
	lemus::panel::Keys m_held; // the keys held by the mouse and the computer keyboard
	lemus::panel::Bar m_bar{kWidth, kPanelHeight, kBarHeight};
	int m_barSync = -1, m_barService = -1, m_barMods = -1;
	std::unique_ptr<TB303ModsPanel> m_modsPanel;
	bool m_modsOpen = false;
	bool m_showHelp = false;
	int m_helpPage = 0; // 0 = keys and mouse, 1 = what is new in this build
	// The "controlled by" line under the tagline: click it, type, Enter.
	bool m_ctlEditing = false;
	bool m_ctlFresh = false; // the line was just reopened: the old name is selected, so the first letter replaces it
	float m_patGlow[4] = {0, 0, 0, 0}; // RANDOM / WILD / SAFE glow, up while pressed, fading after
	juce::Image m_ctlGlowImg;
	juce::String m_ctlGlowKey;
	juce::String m_ctlBuffer;
	void drawControlText(juce::Graphics &);
	void commitControlText();
	static constexpr float kCtlX0 = 173.5f, kCtlX1 = 254.5f, kCtlEndX = 236.4f, kCtlRuleCentreX = 208.1f, kCtlRuleX0 = 179.8f, kCtlRuleX1 = 236.4f, kCtlY0 = 52.2f, kCtlY1 = 58.6f; // in mm
	juce::String m_randomMsg; // what RANDOM did, shown in the bottom bar for a few seconds
	juce::uint32 m_randomUntil = 0;
	static constexpr float kRandomX = 8.6f, kRandomY = 61.8f; // the RANDOM button, in mm
	static constexpr float kPatchX = 5.0f, kPatchY = 15.3f;  // PATCH RANDOM (green), left of the dna logo
	static constexpr float kWildX = 16.2f, kSafeX = 23.8f;   // WILD and SAFE sit to its right
	void drawPatternButton(juce::Graphics &, float cx, bool hover, bool pressed, juce::uint32 colour, const juce::String &label, float labelX, float cyIn = -1.0f);
	void drawRandomButton(juce::Graphics &);

	// Service
	bool m_service = false;
	int m_trim = 3;          // what's picked: TM1-TM6 as 0-5, or kPart
	std::array<std::vector<std::pair<float, float>>, 6> m_specBands; // each trimmer's travel in spec, 0-1
	std::array<double, 6> m_specBandsFor{};                           // the trims they were worked out for
	juce::Image m_serviceStatic;
	float m_serviceStaticScale = 0;
	struct Trace {
		juce::Path path;
		int age;
	};
	std::vector<Trace> m_traces; // the scope's persistence, newest last
	juce::String m_scopeReading; // what the scope measures on the trace
	float m_tp6Div = 0.1f;       // TP6's volts per division (it ranges itself)
	std::vector<float> m_scopeBuf, m_scopeTrig;
	std::vector<std::pair<double, double>> m_heldNotes; // (CV volts, VCO Hz) of the last notes held

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HardwareView)
};
