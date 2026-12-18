#pragma once

#include "midi.h"
#include "oversampler.h"
#include "solver_stats.h"
#include "wavetable.h"

#include <memory>
#include <cstdint>
#include <vector>

namespace tb303 {

// Front-panel knobs as pot rotations, 0 (fully anticlockwise) to 1.
struct Controls {
	double tuning = 0.5;
	double cutoff = 0.5;
	double resonance = 0.5;
	double feedback = 0.0; // Additional filter feedback; 0 = unchanged
	double auxAttack = 0.15; // Auxiliary envelope attack, normalized
	double auxDecay = 0.45; // Auxiliary envelope decay, normalized
	double auxFilter = 0.0; // Bipolar auxiliary filter modulation depth
	double auxVca = 0.0; // Bipolar auxiliary amplitude modulation depth
	double auxVelocity = 0.0; // MIDI velocity sensitivity
	int velocityDestination = 0; // 0 = Off, 1 = VCA, 2 = VCF, 3 = Both
	double velocityDepth = 0.0; // External MIDI velocity modulation depth
    bool extendedResonance = false;
	double envMod = 0.5;
    double envRange = 0.5;
	double slideTime = 0.0; // 0 = stock, 1 = six times longer
	double softAttack = 0.0;
	double vcaRelease = 0.0; // VCA release time, 0 to 3 seconds // 0 = stock VCA attack; above 0 adds 0.3 ms to 30 ms shaping
    double filterFm = 0.0; // Audio-rate oscillator-to-filter FM; 0 = off
    double fmWaveMorph = 0.0; // 0 = sine, 1/3 = saw, 2/3 = square, 1 = pulse
        double keyTrack = 0.0; // Filter keyboard tracking; 0 = off, 1 = full octave tracking
    double pitchEnv = 0.0; // Oscillator pitch follows the main (decay) envelope: bipolar, +-2 octaves at full; 0 = off
    double overdrive = 0.0; // DIST: how hard the signal is driven into the saturator, 0 = off (the stage is skipped, bit-identical to no stage), up to 1 drive, 1 to 2 it breaks up
    int driveShape = 0;     // the saturation curve: 0 TUBE, 1 TRANSISTOR, 2 ASYM, 3 FOLD, 4 OD, 5 FUZZ, 6 AMP
    bool envInvert = false; // ENV INVERT: the filter envelope closes the filter from where the knobs set it, instead of opening it
    bool drivePost = false; // the saturator sits after the filter (false: before it, on the filter's input)
    double driveTight = 0.0; // a high-pass ahead of the saturator that keeps the bass clear: 0 off, 1 about 600 Hz
    int unisonVoices = 1;    // UNISON: how many saws are stacked on the main oscillator (1 = off, up to 7)
    double unisonSpread = 0.0; // SPREAD: how far the stacked saws are detuned, 0..1 (about 70 cents at full)
    double mutate = 0.0; // Slow, correlated circuit-control drift; 0 = unchanged
	double decay = 0.5;
    double accentDecay = 0.0;
	double accent = 0.5;
	double volume = 0.7;

bool square = false;
    int waveformMode = 0; // 0 = saw, 1 = SUB only, 2 = square
    double subLevel = 0.0; // normalized; zero preserves the stock oscillator
    int subOctave = 0; // -2..+2 octaves relative to the main VCO
    double subFineTune = 0.5; // normalized bipolar control; 0.5 = unison
    double subWaveMorph = 0.0; // 0 = sine, 1/3 = saw, 2/3 = square, 1 = pulse
    bool subSync = false;   // the SUB is synced to the main oscillator...
    bool softSync = false;  // ...softly (it is turned round at each main cycle) instead of hard (reset to zero)
    bool userWave = false;                // the user's wavetable is mixed in as a layer with the SAW, SUB or SQR
    double userPos = 0.0;                 // which frame of it, 0..1
    int userPosLfo = 0;                   // 0 = none, 1 = LFO 1, 2 = LFO 2 moves the frame (by the LFO's own depth)
    double userLevel = 0.5;               // how loud the user wave layer is mixed in with the SAW / SUB / SQR (0..1)
    const WaveTable *userTable = nullptr; // owned by the processor, which keeps it alive while it can be read
    double subPitchEnv = 0.0; // the SUB's own pitch envelope (the filter decay envelope), bipolar, +-2 octaves; 0 = off
    bool sid = false;       // main oscillator: C64 SID (6581-style) saw / pulse instead of the analog ramp / shaper
    double sidPulseWidth = 0.5; // SID pulse width, 0..1 (12-bit on the chip)
    double lfoRate = 0.25;       // Normalized rate control
    int lfoWave = 0; // 0 sine, 1 triangle, 2 saw, 3 square, 4 random, 5 noise      // Triangle to saw to square to sample-and-hold
    double lfoDepth = 0.0;      // Zero preserves existing sound
    int lfoMode = 0;            // 0 = Free, 1 = Sync
    int lfoDestination = 0;     // 0 = VCF, 1 = VCO, 2 = VCA, 3 = SUB
    double lfo2Rate = 0.25;     // LFO 2: the same as LFO 1 - rate, wave, FREE/SYNC mode, depth, destination
    double lfo2Depth = 0.0;     // zero = off (and not computed)
    int lfo2Destination = 1;    // 0 = VCF, 1 = VCO, 2 = VCA, 3 = SUB
    int lfo2Wave = 0;           // as lfoWave
    int lfo2Mode = 0;           // 0 = Free, 1 = Sync
    // LFO 3 (the aux LFO): its own rate, wave, mode and depth; one destination: 0 PITCH (main oscillator), 1 FM (amount), 2 ENV LOOP
    // (each cycle starts the envelopes again; the processor does that), 3 VCA, 4 VCO (wave shape: SID pulse width, user-wave position),
    // 5 SUB (pitch), 6 LFO 1 RATE, 7 LFO 2 RATE
    bool declick = false; // DECLICK (a patch setting): the VCA opens over ~0.7 ms and shuts over ~1.5 ms instead of at once, and the LFOs' hard corners are rounded over ~1.5 ms
    double lfo3Rate = 0.25, lfo3Depth = 0.0;
    int lfo3Wave = 0, lfo3Mode = 0, lfo3Destination = 0;
    // ENV 2: a second one-shot envelope with its own route. Depth 0 turns it off (nothing is worked out).
    // Destination: 0 VCA, 1 VCF, 2 LFO 1 RATE, 3 LFO 2 RATE, 4 FM, 5 VCO (the wave's shape)
    double env2Attack = 0.05, env2Decay = 0.4, env2Depth = 0.0;
    int env2Destination = 1;

    int sweepSpeed = 1; // 0 = Fast, 1 = Normal, 2 = Slow
    int accentSweepMode = 2; // 0 = Off/High Resonance, 1 = Sweep/High Resonance, 2 = Sweep/Normal Resonance
    int filterSlope = 1; // 0 = 12 dB/oct, 1 = 24 dB/oct, 2 = 48 dB/oct
int filterMode = 0; // 0 = Lowpass, 1 = Bandpass, 2 = SEM BP, 3 = High-pass (12 dB/oct)
int vcaAttackDest = 0; // 0 = VCA, 1 = filter, 2 = both
double vcfAttack = 0.0; // VCF ATTACK in seconds; 0 = the 303's own filter envelope
int controlDiv = 1; // ECO: the envelope circuit runs once every this many host samples (1: every one, exact)
bool lite = false; // POLY: leave out work whose result is not heard (see render)
double vcaAttack = 0.0; // VCA ATTACK in seconds; 0 = the 303's own envelope
bool drone = false; // DRONE: the VCA is held open for ever
int filterType = 0; // 0 = 303 diode ladder, 1 = OTA ladder, 2 = Moog ladder (low-pass only)
// Live performance offsets (pitch wheel, MPE): all zero leaves the sound exactly as it was.
double pitchBend = 0.0;  // semitones; the voice smooths it so a stepped stream of bend messages glides
double mpeCutoff = 0.0;  // added to the CUT OFF knob (0..1 scale), MPE slide
double mpeEnvMod = 0.0;  // added to the ENV MOD knob (0..1 scale), MPE pressure
};

// Unit-to-unit and calibration constants: the trimmers and the parts whose values the
// schematic leaves open. Defaults are a calibrated unit (docs/circuit.md, docs/model.md).
struct Calibration {
	double vcfRingHz = 500;     // TM3: ring frequency at cutoff centre, res max (service notes 400-667)
	double q21Beta = 300;       // sets the in-loop high-pass of the C25/C27 output coupling (data-sheet typical)
	double q21TailmA = 0.52;    // Q20 tail current: output amp gain and limiting (the bias network, SPICE)
	double vcoScale = 1.0;      // TM5 WIDTH (1.000 = exactly 1 V/oct)
	double tuneCents = 0;       // TM4 offset
	double tuningRangeCents = 700; // TUNING knob end to end /2 (service notes: about a fifth)
	double megPeakV = 10.0;     // MEG output at the top of the attack
	double decayPotOhms = 1e6;  // VR6 DECAY end to end (1M A)
	double megCapUF = 1.0;      // C62, the MEG's hold capacitor (1 uF electrolytic)
	double taperAMid = 0.15;    // CUT OFF and ENV MOD (one part, 50k A): share of the track at mid rotation
	double taperAShape = 0;     // their law: 0 exponential, 1 two straight segments meeting at mid
	double cutoffTaperMid = 0;  // CUT OFF's own share at mid when > 0 (a unit whose CUT OFF pot differs:
	                            // with TM3 holding cutoff centre, it sets how high full CUT OFF reaches)
	double envModTaperMid = 0;  // ENV MOD's own share at mid when > 0 (a unit whose ENV MOD pot differs)
	double decayTaperMid = 0.15; // DECAY (1M A): the same
	double decayTaperShape = 0;
	double pin1ShiftV = 0;      // the BA662's I_ABC input (pin 1) against Q31's V_EB, from nominal: how deep Q31
	                            // starts each note in saturation, which sets how fast the VCA opens
	double vcaSwing = 1;        // the BA662 output's swing either side of its bias, against the reverse-engineered chip's
	double c13UF = 1.0;         // C13, the accent sweep's capacitor (1 uF electrolytic)
	double vr4bOhms = 50e3;     // VR4-B, RESONANCE's second gang in the accent sweep (50k B)
	// The knobs against their dials: each pot's track runs from <knob>DialLow to <knob>DialHigh of
	// the knob's turn (0 and 1: the dial is the track), before its law (taperA, taperB).
	double cutoffDialLow = 0, cutoffDialHigh = 1, resDialLow = 0, resDialHigh = 1;
	double envModDialLow = 0, envModDialHigh = 1, decayDialLow = 0, decayDialHigh = 1;
	double accentDialLow = 0, accentDialHigh = 1;
	// The top of the range. ladderIMax: where Q11's saturation soft-limits the ladder current (its
	// collector nearing node E, ~0.65 mA estimated). resLossI: a loss in the resonance loop growing
	// with the ladder current, the loop's gain over 1 + (I / resLossI)^2 (0: none).
	double ladderIMax = 0.65e-3, resLossI = 0;
	double r72Ohms = 100e3;     // R72, the accent sweep's wiper into the cutoff summing node
	// The hiss a note carries: the BA662's input noise (nV/sqrt(Hz), white; 0: none). It goes through
	// the VCA with the signal, so it comes and goes with each note.
	double vcaNoiseNv = 0;
};

// The unit Lemus plays: the defaults above with the trims and open part values fitted to a real
// TB-303 (Din Sync's reference recordings, 400 notes; tools/compare/dinsync_fit.py, docs/model.md).
// `model` is the plugin's model version (plugin/PluginProcessor.h): a session keeps the unit it was
// saved with. 1: as fitted 2026-10 (to 0.2.8). 2 (2026-12): the knobs against their dials. From
// model 2 the plugin ships this unit with TM3 at the service notes' 2.0 ms (its factory trims), not at
// the fitted ring below; tb303render --unit is the unit as fitted.
constexpr int kLatestModel = 2;
inline Calibration unitCalibration(int model = kLatestModel)
{
	Calibration c;
	c.vcfRingHz = 400;        // TM3 at a 2.5 ms ring, the slow end of the service tolerance
	c.q21Beta = 385;
	c.megPeakV = 9.3;
	c.decayPotOhms = 860e3;   // within a 1M pot's tolerance
	// The A-taper pots as two straight segments: CUT OFF and ENV MOD 21.5 % of the track at mid
	// rotation, DECAY 14 %.
	c.taperAMid = 0.215;
	c.taperAShape = 1;
	c.decayTaperMid = 0.14;
	c.decayTaperShape = 1;
	// Pin 1 80 mV lower against Q31's V_EB (both within their spreads): the VCA opens within
	// ~1.5 ms of the sound starting, as on Din Sync's and acidvoice.com's units, not over ~8 ms.
	c.pin1ShiftV = -0.08;
	// The VCA's output saturates ~1 V either side of its bias, a fifth of the reverse-engineered
	// chip's swing: both real units flatten their loudest accents so (plain notes don't reach it).
	c.vcaSwing = 0.2;
	// VR4-B, RESONANCE's second gang, 25 % under its 50k (a carbon track's tolerance): the accent
	// sweep charges C13 faster and reaches as high as acidvoice.com's unit's (it was 1.3-2.3
	// semitones short), and Din Sync's accented notes' first 150 ms come closer too.
	c.vr4bOhms = 37.5e3;
	if (model >= 2) {
		// Every knob against its dial, fitted to both measured units (docs/model.md, "The knobs
		// against their dials"): CUT OFF's, RESONANCE's and ACCENT's tracks start ~16-18 % into the
		// knob's turn, DECAY's at once (ENV MOD's: below); RESONANCE's and ACCENT's end at 90 and 84 %.
		// Refitted with them (Din Sync's 400 notes, score 4.89 -> 3.75): CUT OFF's law (and ENV MOD's
		// until its own, below), DECAY's, and TM3 at a 2.65 ms ring at the knob's centre (#275000: 2.7 ms).
		c.vcfRingHz = 376.7;
		c.taperAMid = 0.2424;
		c.decayTaperMid = 0.178;
		c.cutoffDialLow = 0.18;
		c.resDialLow = 0.18;
		c.resDialHigh = 0.90;
		c.accentDialLow = 0.16;
		c.accentDialHigh = 0.84;
		// The resonance near the top of the range: both measured units' whistle at 10-16 kHz (every
		// knob 100 %) stands 4-6 dB under the schematic's, which SPICE and the model agree on, while
		// at low cutoffs full RESONANCE matches within 0.1 dB. Fitted to Din Sync's note (score
		// 3.75 -> 3.69); mechanism not known.
		c.resLossI = 1.1e-3;
		// The accent at CUT OFF 0, too dark on all three real units: refitted with Din Sync's 400 notes
		// and both units' accents (score 3.69 -> 3.64, the accent's brightness 13.9 -> 12.7 dB RMS):
		// the sweep's R72 14 % under its 100k, the MEG's peak 9.58 V. What is left (its 30-120 ms, 10-18 dB dark) no part on the schematic gives.
		c.r72Ohms = 86e3;
		c.megPeakV = 9.583;
		// The hiss a note carries: both units' notes hiss white, 14 dB over the recordings' floor between
		// notes (#275000; the VCA lets it through with the note), at the same level against the note on
		// both (within 1 dB at 2-16 kHz) with 16 nV/sqrt(Hz) at the BA662's input.
		c.vcaNoiseNv = 16;
		// ENV MOD against its dial, apart from CUT OFF's (Din Sync's plain notes at full RESONANCE rang 3-4.5
		// semitones high at ENV MOD 25-50 % and every knob near half was 4-8 dB too bright at 0.6-3.2 kHz on
		// Din Sync's and ADSR Sounds' units): fitted to the A/B scan's measures on Din Sync's and #275000's
		// scenes, its track starts 16 % into the knob's turn and ends at 90 %, as CUT OFF's, RESONANCE's and
		// ACCENT's do, with the A law's printed 15 % at mid.
		c.envModTaperMid = 0.15;
		c.envModDialLow = 0.16;
		c.envModDialHigh = 0.90;
		// The accent sweep at high RESONANCE, too high on both measured units with model 1's VR4-B
		// (Din Sync's accents at RESONANCE 100 % 5.5-7.5 semitones over the recording in their first
		// 50 ms): VR4-B back at its printed 50k and C13 20 % over its 1 uF (an electrolytic's
		// tolerance) bring them to 2.2-4 semitones, and #275000's from 4-6.5 to 1.5-4.
		c.vr4bOhms = 50e3;
		c.c13UF = 1.2;
	}
	return c;
}

// How high CUT OFF reaches with calibration c: the ladder's ring at full CUT OFF, at rest (no env
// mod, MEG or accent), TM3 set as c calibrates it. The plugin's probe reads the same.
double fullCutOffHz(const Calibration &c);

// The 303's main board from the CPU latch onwards: pitch DAC and slide, VCO and wave
// shaper, VCF, the envelope and accent circuits, VCA and output stage. Runs internally at
// 2, 4 or 8 times the host rate (whichever lands at or above 176.4 kHz) and decimates.
class Voice {
public:
	Voice();
	~Voice();
	// wantStages: the oversampling to start at (-1: the NORMAL quality's for this host rate).
	void prepare(double hostRate, int maxBlockSize, int wantStages = -1);
	static int baseStagesFor(double hostRate);
	void advanceLfo(int n, double bpm);
	void advanceLfoOne(int n, double bpm, int which);
	void reset();
	bool switching() const { return m_switchTo >= 0 || m_fadeIn > 0; } // in the few ms of a change of oversampling
	// SYNC: the LFOs of another voice, at the point they are now (POLY: every voice's LFO keeps the same time).
	void followLfo(const Voice &o, int which)
	{
		if (which == 2) { m_lfo3Phase = o.m_lfo3Phase; m_lfo3Held = o.m_lfo3Held; m_lfo3Random = o.m_lfo3Random; return; }
		(which ? m_lfo2Phase : m_lfoPhase) = which ? o.m_lfo2Phase : o.m_lfoPhase;
		(which ? m_lfo2Held : m_lfoHeld) = which ? o.m_lfo2Held : o.m_lfoHeld;
		(which ? m_lfo2Random : m_lfoRandom) = which ? o.m_lfo2Random : o.m_lfoRandom;
	}
	double lfoPhase(int which) const { return which == 2 ? m_lfo3Phase : which ? m_lfo2Phase : m_lfoPhase; }
	float userPosShown() const { return m_userPosShown; } // the table position actually playing, LFOs included (-1 before any)
	float lfoOut(int which) const { return which == 2 ? m_lfo3Last : which ? m_lfo2Last : m_lfoLast; } // the LFO's value at the end of the last block (-1..1)
	void retrigger() { m_retrigger = true; } // ENV LOOP: the envelopes start again from their attack, the note goes on
	void setControls(const Controls &c) { m_controls = c; }
	const Controls &controls() const { return m_controls; }
	void setCalibration(const Calibration &c);
	const Calibration &calibration() const { return m_cal; }

	// CPU lines. `triggers` increases when a note starts with GATE raised; if it changed
	// without GATE falling in between, the gate is dropped for one control step so the
	// envelopes restart (two MIDI notes touching end to start).
	void setLines(const CpuLines &lines, unsigned triggers, int velocity = 127, bool midiSource = false);

	// Renders n host-rate samples. Output is the OUTPUT jack voltage / 2.72 V. Given tap buffers
	// (n samples each), also the volts at two check points, one sample per host sample: s1 the
	// WAVEFORM switch's common (the saw at Q28's source, or the square), tp6 the VCF output (AC).
	void render(float *out, int n, float *s1 = nullptr, float *tp6 = nullptr);

	double internalRate() const { return m_rate; }
	int stages() const { return m_switchTo >= 0 ? m_switchTo : m_stages; }
	// The stage count prepare() picked for this host rate (the NORMAL quality).
	int baseStages() const { return m_baseStages; }
	void setStages(int stages, bool fade = true);
	double latencySamples() const;

	// Probes for the editor and tests, updated each render.
	struct Probe {
		double cvVolts = 0, vcoHz = 0, vcfHz = 0, meg = 0, veg = 0, gate = 0, accentSweep = 0;
		// Every iterative solve since prepare(), by solver (solver_stats.h) and all together, and
		// how many times a non-finite output made the voice restart its circuit (render()).
		SolverStats solvers[kSolverCount];
		SolverStats solver;
		long restarts = 0;
	};
	Probe probe() const;

	struct Impl;

private:
	Controls m_controls;
	Calibration m_cal;
	CpuLines m_lines;
	unsigned m_triggers = 0;
	bool m_retrigger = false;
	bool m_needsReset = false;
	// A change of oversampling under way: the new stage count (-1: none) and the fades, in host samples.
	static constexpr int kSwitchSettle = 64;
	int m_switchTo = -1, m_fadeOut = 0, m_fadeIn = 0;
	int fadeLength() const { return int(m_hostRate * 0.002) + 1; }
	void switchStages(int stages);
	void renderCore(float *out, int n, float *s1, float *tp6, int lfoFrom);
	int m_lfoFactor = 4; // the oversampling the LFO buffers were filled at
	long m_restarts = 0;
	double m_hostRate = 44100, m_rate = 176400;
	int m_factor = 4;
	int m_stages = 2, m_baseStages = 2;
	Decimator m_decimators[4];
	std::vector<float> m_work;
	float m_lfoLast = 0.0f, m_lfo2Last = 0.0f, m_lfo3Last = 0.0f;
	float m_userPosShown = -1.0f; // read by the editor (a stale float is harmless)
	float m_lfoSmooth[3] = {0.0f, 0.0f, 0.0f}; // DECLICK: each LFO's rounded value
	std::vector<float> m_lfo3Buffer;
	double m_lfo3Phase = 0.5;
	float m_lfo3Held = 0.0f;
	uint32_t m_lfo3Random = 0x6C078965u;
	std::vector<float> m_lfoBuffer;
	double m_lfoPhase = 0.0;
	float m_lfoHeld = 0.0f;
	uint32_t m_lfoRandom = 0x6D2B79F5u;
	std::vector<float> m_lfo2Buffer;
	double m_lfo2Phase = 0.25;
	float m_lfo2Held = 0.0f;
	uint32_t m_lfo2Random = 0x2545F491u;
	std::unique_ptr<Impl> m_impl;
};

} // namespace tb303
