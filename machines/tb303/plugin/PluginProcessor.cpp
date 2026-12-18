#include "../core/factorywaves.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BrandArt.h"
#include "../core/randompattern.h"


#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <cmath>
#include <utility>

namespace {
juce::String knobText(float v) { return juce::String(v * 10.0f, 2); }

// POWER SW, ganged with VOLUME: it clicks on just clockwise of OFF, so VOLUME under this is off.
constexpr float kPowerOnFrom = 0.005f;

// FULL CUT OFF (SERVICE, PARTS: VR3's law): how high the cutoff reaches at full CUT OFF (the ring at
// full RESONANCE, no env mod), 1.2 to 3 kHz, as a unit whose CUT OFF pot has the share of its
// track at mid rotation that gets there (TM3 still holds cutoff centre). Real units spread upwards
// from Din Sync's ~1.4 kHz (the measured unit's own law); the pot's printed
// law (15 % at mid) gives ~2.4 kHz, Whittle's typical unit ~2.5. It ships at 2.3 kHz (decided
// 2026-12-07): about where the recorded units' own pots land once calibrated to the service notes'
// 2.0 ms (2.0-2.7 kHz), and where model 1 shipped. The measured unit's own law gives kUnitTopHz at the
// factory's TM3; the measured units themselves, trimmed slower, reach 1.4-1.5 kHz.
constexpr float kTopLowHz = 1200, kTopHighHz = 3000, kTopDefaultHz = 2300, kUnitTopHz = 1848;

// The pot law against the top it gives, at each model's unit: (log Hz, log share at mid), Hz
// rising. Worked out once, on the message thread (the parameter layout asks first).
const std::vector<std::pair<double, double>> &topLaw(int model)
{
	static const auto laws = [] {
		std::array<std::vector<std::pair<double, double>>, TB303Processor::kModelVersion> all;
		for (int m = 1; m <= TB303Processor::kModelVersion; ++m) {
			auto c = tb303::unitCalibration(m);
			if (m >= 2) // at the factory's TM3 (model 1: the unit's own ring)
				c.vcfRingHz = tb303::trims::tm3RingHz(TB303Processor::trimDefaults(m).tm3);
			std::vector<double> mids{c.taperAMid}; // the unit's own law exactly, and a grid around it
			for (double x = 0.6; x > 0.003; x *= 0.94)
				if (std::abs(x / c.taperAMid - 1) > 0.01)
					mids.push_back(x);
			std::sort(mids.begin(), mids.end(), std::greater<>());
			auto &pts = all[size_t(m - 1)];
			for (double x : mids) {
				c.cutoffTaperMid = x;
				pts.push_back({std::log(tb303::fullCutOffHz(c)), std::log(x)});
			}
		}
		return all;
	}();
	return laws[size_t(std::clamp(model, 1, TB303Processor::kModelVersion) - 1)];
}

double potMidForTop(double hz, int model)
{
	const auto &law = topLaw(model);
	const double x = std::log(hz);
	if (x <= law.front().first)
		return std::exp(law.front().second);
	for (size_t i = 1; i < law.size(); ++i)
		if (x <= law[i].first) {
			const double t = (x - law[i - 1].first) / (law[i].first - law[i - 1].first);
			return std::exp(law[i - 1].second + t * (law[i].second - law[i - 1].second));
		}
	return std::exp(law.back().second);
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout TB303Processor::createLayout()
{
	using namespace juce;
	auto number = [](const String &t) { return t.retainCharacters("-+.0123456789").getFloatValue(); };
	auto knob = [number](const char *id, const String &name, float def) {
		return std::make_unique<AudioParameterFloat>(
			ParameterID{id, 1}, name, NormalisableRange<float>(0.0f, 1.0f, 0.0f), def,
			AudioParameterFloatAttributes()
				.withStringFromValueFunction([](float v, int) { return knobText(v); })
				.withValueFromStringFunction([number](const String &t) { return jlimit(0.0f, 1.0f, number(t) / 10.0f); }));
	};
	std::vector<std::unique_ptr<RangedAudioParameter>> p;
	p.push_back(knob("tuning", "Tuning", 0.5f));
	p.push_back(knob("cutoff", "Cut Off Freq", 0.5f));
	p.push_back(knob("resonance", "Resonance", 0.5f));
	p.push_back(knob("envmod", "Env Mod", 0.5f));
    p.push_back(knob("envrange", "ENV Range", 0.5f));
	p.push_back(knob("slidetime", "Slide Time", 0.0f));
	p.push_back(knob("softattack", "Soft Attack", 0.0f));

	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"vcarelease", 1}, "VCA Release",
		NormalisableRange<float>(0.0f, 1.0f, 0.0f), 0.0f,
		AudioParameterFloatAttributes()
			.withStringFromValueFunction([](float v, int) {
				return juce::String(v * 3.0f, 2) + " s";
			})
			.withValueFromStringFunction([number](const String &t) {
				return jlimit(0.0f, 1.0f, number(t) / 3.0f);
			})));
	p.push_back(knob("decay", "Decay", 0.5f));
p.push_back(knob("accentdecay", "Accent Decay", 0.0f));
    p.push_back(knob("filterfm", "Filter FM", 0.0f));
    p.push_back(knob("fmwavemorph", "FM Wave Morph", 0.0f));
    p.push_back(knob("keytrack", "Key Track", 0.0f));
    p.push_back(knob("overdrive", "Overdrive", 0.0f));
    p.push_back(knob("mutate", "Mutate", 0.0f));
    p.push_back(knob("delaytime", "Delay Time", 0.45f));
    p.push_back(knob("delayintensity", "Delay Intensity", 0.5f)); // how hard the sound is driven into the echo (0.5: as before)
    p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"declick", 1}, "Declick", false)); // part of the patch: saved with each preset
    p.push_back(knob("seqprob", "Sequencer Skip", 0.0f)); // PROB: the chance the internal sequencer skips a note (0 = off, nothing runs)
    p.push_back(knob("delayfeedback", "Delay Feedback", 0.35f));
    p.push_back(knob("delaymix", "Delay Mix", 0.0f)); // zero = the delay is off
    p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"delaysync", 1}, "Delay Sync", false)); // SHIFT-click the TIME knob
    p.push_back(knob("userlevel", "User Wave Level", 0.5f)); // how loud the user wavetable layer is mixed in (USER WAVE switch on)
    p.push_back(knob("feedback", "Feedback", 0.0f));
    p.push_back(knob("auxattack", "Aux Attack", 0.15f));
    p.push_back(knob("auxdecay", "Aux Decay", 0.45f));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID{"auxfilter", 1}, "Aux Filter", NormalisableRange<float>(-1.0f, 1.0f, 0.0f), 0.0f));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID{"auxvca", 1}, "Aux VCA", NormalisableRange<float>(-1.0f, 1.0f, 0.0f), 0.0f));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID{"pitchenv", 1}, "Pitch Env", NormalisableRange<float>(-1.0f, 1.0f, 0.0f), 0.0f,
        AudioParameterFloatAttributes()
            .withStringFromValueFunction([](float v, int) { return String(v >= 0.0f ? "+" : "") + String(v * 24.0f, 1) + " st"; })
            .withValueFromStringFunction([](const String &t) { return jlimit(-1.0f, 1.0f, t.getFloatValue() / 24.0f); })));
    p.push_back(knob("auxvelocity", "Aux Velocity", 0.0f));
    p.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID{"velocitydest", 1}, "Velocity Destination",
        StringArray{"Off", "VCA", "VCF", "Both"}, 0));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID{"velocitydepth", 1}, "Velocity Depth",
        NormalisableRange<float>(0.0f, 1.0f, 0.0f), 0.0f));
	p.push_back(knob("accent", "Accent", 0.5f));
p.push_back(std::make_unique<AudioParameterChoice>(
    ParameterID{"sweepspeed", 1}, "Sweep Speed",
    StringArray{"Fast", "Normal", "Slow"}, 1));
    p.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID{"accentsweepmode", 1}, "Accent Sweep",
        StringArray{"Off / High Resonance", "Sweep / High Resonance", "Sweep / Normal Resonance"}, 2));
    p.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID{"filterslope", 1}, "Filter Slope",
        StringArray{"12 dB/oct", "24 dB/oct", "48 dB/oct"}, 1));
    p.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID{"filtermode", 1}, "Filter Mode",
        StringArray{"Lowpass", "Bandpass", "SEM BP"}, 0));
    p.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID{"resonancerange", 1}, "Resonance Range",
        StringArray{"Normal", "Extended"}, 0));
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"volume", 1}, "Volume", NormalisableRange<float>(0.0f, 1.0f, 0.0f), 0.7f,
		AudioParameterFloatAttributes()
			.withStringFromValueFunction([](float v, int) { return v < kPowerOnFrom ? String("Off") : knobText(v); })
			.withValueFromStringFunction([number](const String &t) {
				return t.trim().equalsIgnoreCase("off") ? 0.0f : jlimit(0.0f, 1.0f, number(t) / 10.0f);
			})));
	p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"waveform", 1}, "Waveform", StringArray{"Saw", "SUB", "Square"}, 0));
    p.push_back(knob("sublevel", "SUB Level", 0.0f));
    p.push_back(knob("subwavemorph", "SUB Wave Morph", 0.0f));
    p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"suboctave", 1}, "SUB Octave", StringArray{"-2", "-1", "0", "+1", "+2"}, 2));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID{"subfinetune", 1}, "SUB Fine Tune", NormalisableRange<float>(0.0f, 1.0f, 0.0f), 0.5f,
        AudioParameterFloatAttributes()
            .withStringFromValueFunction([](float v, int) {
                const float cents = (v - 0.5f) * 200.0f;
                return String(cents > 0.0f ? "+" : "") + String(cents, 1) + " cents";
            })
            .withValueFromStringFunction([number](const String &t) {
                return jlimit(0.0f, 1.0f, 0.5f + number(t) / 200.0f);
            })));
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"tempo", 1}, "Tempo", NormalisableRange<float>(0.0f, 1.0f, 0.0f), 0.394f,
		AudioParameterFloatAttributes().withStringFromValueFunction(
			[](float v, int) { return String(tempoBpm(v), 1) + " BPM"; })));
	p.push_back(std::make_unique<AudioParameterChoice>(
		ParameterID{kModeId, 1}, "Mode", StringArray{"Track Write", "Track Play", "Pattern Play", "Pattern Write"}, 2));
	p.push_back(std::make_unique<AudioParameterChoice>(
		ParameterID{kTrackId, 1}, "Track / Patt. Group",
		StringArray{"1 (I)", "2 (I)", "3 (II)", "4 (II)", "5 (III)", "6 (III)", "7 (IV)"}, 0));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"sync", 1}, "Sync to Host", false));
    p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"subsync", 1}, "SUB Sync", false));
    p.push_back(knob("lforate", "LFO Rate", 0.25f));
    p.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID{"lfowave", 1}, "LFO Wave",
        StringArray{"Sine", "Triangle", "Saw", "Square", "Random", "Noise"}, 0));
    p.push_back(knob("lfodepth", "LFO Depth", 0.0f));

    p.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID{"lfomode", 1}, "LFO Mode",
        StringArray{"Free", "Sync"}, 0));

    p.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID{"lfodest", 1}, "LFO Destination",
        StringArray{"VCF", "VCO", "VCA", "SUB"}, 0));
    p.push_back(knob("lfo2rate", "LFO 2 Rate", 0.25f));
    p.push_back(knob("lfo2depth", "LFO 2 Depth", 0.0f));
    p.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID{"lfo2dest", 1}, "LFO 2 Destination",
        StringArray{"VCF", "VCO", "VCA", "SUB"}, 1));
    p.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID{"lfo2wave", 1}, "LFO 2 Wave",
        StringArray{"Sine", "Triangle", "Saw", "Square", "Random", "Noise"}, 0));
    p.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID{"lfo2mode", 1}, "LFO 2 Mode",
        StringArray{"Free", "Sync"}, 0));
    // LFO 3, the aux LFO (MODS > MODULATION): depth zero is off and costs nothing
    p.push_back(knob("lfo3rate", "LFO 3 Rate", 0.3f));
    p.push_back(knob("lfo3depth", "LFO 3 Depth", 0.0f));
    p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"lfo3wave", 1}, "LFO 3 Wave", StringArray{"Sine", "Triangle", "Saw", "Square", "Random", "Noise"}, 0));
    p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"lfo3mode", 1}, "LFO 3 Mode", StringArray{"Free", "Sync"}, 0));
    p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"lfo3dest", 1}, "LFO 3 Destination", StringArray{"Pitch", "FM", "Env Loop", "VCA", "VCO", "Sub", "LFO 1 Rate", "LFO 2 Rate"}, 0));
    // ENV 2: a routable one-shot envelope (DEPTH 0 = off)
    p.push_back(knob("env2attack", "Env 2 Attack", 0.05f));
    p.push_back(knob("env2decay", "Env 2 Decay", 0.4f));
    p.push_back(std::make_unique<AudioParameterFloat>(ParameterID{"env2depth", 1}, "Env 2 Depth", NormalisableRange<float>(-1.0f, 1.0f, 0.0f), 0.0f));
    p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"env2dest", 1}, "Env 2 Destination", StringArray{"VCA", "VCF", "LFO 1 Rate", "LFO 2 Rate", "FM", "VCO"}, 1));
	// The service trimmers (SERVICE on the bar), as rotations; not automatable, as on the board.
	// Each one's text is what it alone sets, from its trimmed value.
	namespace tr = tb303::trims;
	const tr::Trims nominal = trimDefaults();
	auto trim = [](const char *id, const String &name, double def, std::function<String(double)> text) {
		return std::make_unique<AudioParameterFloat>(
			ParameterID{id, 1}, name, NormalisableRange<float>(0.0f, 1.0f, 0.0f), float(def),
			AudioParameterFloatAttributes().withAutomatable(false).withStringFromValueFunction(
				[text](float v, int) { return text(double(v)); }));
	};
	p.push_back(trim("tm1", "TM1 Tempo", nominal.tm1, [](double v) { return String(8.3333 * tr::tempoRScale(v), 2) + " ms"; }));
	p.push_back(trim("tm2", "TM2 Int Clock", nominal.tm2, [](double v) { return String(1e3 * tr::irqSeconds(v), 2) + " ms"; }));
	p.push_back(trim("tm3", "TM3 VCF Freq", nominal.tm3, [](double v) { return String(1e3 / tr::tm3RingHz(v), 2) + " ms"; }));
	p.push_back(trim("tm4", "TM4 Tune", nominal.tm4, [](double v) {
		const double c = 1200 * std::log2(tr::iRef(v, 1) / tr::iRef(tr::kTm4Nominal, 1));
		return (c >= 0 ? "+" : "") + String(c, 1) + " cents";
	}));
	p.push_back(trim("tm5", "TM5 Width", nominal.tm5, [](double v) { return String(1 / tr::width(v), 3) + " V/oct"; }));
	p.push_back(trim("tm6", "TM6 CV", nominal.tm6, [](double v) { return String(5.3333 * tr::cvRef(v), 3) + " V"; }));
	topLaw(kModelVersion);
	NormalisableRange<float> top(kTopLowHz, kTopHighHz);
	top.setSkewForCentre(std::sqrt(kTopLowHz * kTopHighHz)); // even in octaves along the bar
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"fullcutoff", 1}, "Full Cut Off", top, kTopDefaultHz,
		AudioParameterFloatAttributes()
			.withStringFromValueFunction([](float hz, int) { return String(hz / 1000, 2) + " kHz"; })
			.withValueFromStringFunction([](const String &s) {
				// "2.5 kHz", "2500 Hz", "2.5" (kHz below 100): what older scenes and sessions name.
				const double v = s.retainCharacters("0123456789.").getDoubleValue();
				return float(s.containsIgnoreCase("k") || v < 100 ? v * 1000 : v);
			})));
	// DRONE: holds the last note's gate open for as long as it is on (added last, so no older host
	// automation slot moves).
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"drone", 1}, "Drone", false));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"poly", 1}, "Poly", false));
	p.push_back(std::make_unique<AudioParameterChoice>(
		ParameterID{"vcaattackdest", 1}, "VCA Attack Dest", StringArray{"VCA", "VCF", "Both"}, 0));
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"vcaattack", 1}, "VCA Attack", NormalisableRange<float>(0.0f, 1.0f, 0.0f), 0.0f,
		AudioParameterFloatAttributes()
			.withStringFromValueFunction([](float v, int) {
				return v < 0.005f ? juce::String("OFF") : juce::String(0.05f * std::pow(400.0f, v), 2) + " s";
			})
			.withValueFromStringFunction([](const String &t) {
				const float s = t.getFloatValue();
				return s < 0.05f ? 0.0f : jlimit(0.0f, 1.0f, std::log(s / 0.05f) / std::log(400.0f));
			})));
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"vcfattack", 1}, "VCF Attack", NormalisableRange<float>(0.0f, 1.0f, 0.0f), 0.0f,
		AudioParameterFloatAttributes()
			.withStringFromValueFunction([](float v, int) {
				return v < 0.005f ? juce::String("OFF") : juce::String(0.05f * std::pow(400.0f, v), 2) + " s";
			})
			.withValueFromStringFunction([](const String &t) {
				const float s = t.getFloatValue();
				return s < 0.05f ? 0.0f : jlimit(0.0f, 1.0f, std::log(s / 0.05f) / std::log(400.0f));
			})));
	p.push_back(std::make_unique<AudioParameterChoice>(
		ParameterID{"filtertype", 1}, "Filter Type", StringArray{"303", "OTA", "Moog"}, 0));
	// POLY's voice count (4 as before) and the pattern generator's time division (added last, so no older
	// host automation slot moves).
	p.push_back(std::make_unique<AudioParameterChoice>(
		ParameterID{"voices", 1}, "Poly Voices", StringArray{"2", "3", "4"}, 2));
	p.push_back(std::make_unique<AudioParameterChoice>(
		ParameterID{"timediv", 1}, "Time Division", StringArray{"1/2", "2/3", "1", "3/2", "2", "1/4"}, 2)); // 1/4 is added LAST so saved presets keep their meaning; the panel draws it at the slow end
	// Pattern generator triggers: the lane going up through 0.5 writes a new pattern.
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"genrandom", 1}, "Generate Random", false));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"genwild", 1}, "Generate Wild", false));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"gensafe", 1}, "Generate Safe", false));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"patchrandom", 1}, "Randomize Patch", false));
	// Added last, so no older host automation slot moves.
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"selectrandom", 1}, "Random Select", false));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"sid", 1}, "SID Oscillator", false));
	p.push_back(knob("sidpw", "SID Pulse Width", 0.5f));
	// USER WAVE: the main oscillator plays the user's wavetable (loaded in the MODS drawer); WAVE POS picks the frame.
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"userwave", 1}, "User Wavetable", false));
	p.push_back(knob("wavepos", "Wavetable Position", 0.0f));
	// DIST (the "overdrive" parameter, kept so older presets and host automation still find it), its curve, where it sits, and the
	// bass-tightening high-pass ahead of it; and the HP position of the filter-mode switch (a separate parameter, so the saved
	// values of "filtermode" mean what they always did).
	p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"driveshape", 1}, "Distortion Curve", StringArray{"Tube", "Transistor", "Asymmetric", "Fold", "Overdrive", "Fuzz", "Amp"}, 0));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"drivepost", 1}, "Distortion After Filter", false));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"envinvert", 1}, "Envelope Invert", false));
	p.push_back(knob("drivetight", "Distortion Tight", 0.0f));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"filterhp", 1}, "Filter High-pass", false));
	// UNISON: stacks saws on the main oscillator. The button turns it on, the drawer knob picks 2 to 7 voices, SPREAD detunes them.
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"unisonon", 1}, "Unison", false));
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"unisonvoices", 1}, "Unison Voices", NormalisableRange<float>(0.0f, 1.0f, 0.0f), 0.4f,
		AudioParameterFloatAttributes()
			.withStringFromValueFunction([](float v, int) { return String(2 + roundToInt(jlimit(0.0f, 1.0f, v) * 5.0f)) + " voices"; })
			.withValueFromStringFunction([number](const String &t) { return jlimit(0.0f, 1.0f, (number(t) - 2.0f) / 5.0f); })));
	p.push_back(knob("unispread", "Unison Spread", 0.4f));
	p.push_back(knob("stereospread", "Stereo Spread", 0.0f));
	// SOFT SYNC (used while SUB Sync is on): the SUB is turned round at each main cycle instead of reset. The sync
	// switch reads OFF / SOFT / HARD from these two; an old patch with SUB Sync on stays HARD.
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"softsync", 1}, "SUB Sync Soft", false));
	p.push_back(std::make_unique<AudioParameterFloat>(
		ParameterID{"subpitchenv", 1}, "Sub Pitch Env", NormalisableRange<float>(-1.0f, 1.0f, 0.0f), 0.0f,
		AudioParameterFloatAttributes()
			.withStringFromValueFunction([](float v, int) { return String(v >= 0.0f ? "+" : "") + String(v * 24.0f, 1) + " st"; })
			.withValueFromStringFunction([](const String &t) { return jlimit(-1.0f, 1.0f, t.getFloatValue() / 24.0f); })));
	// SMOOTH: one more step of oversampling while a harsh source (SID, hard sync, FOLD distortion, user wave) is running. Added last.
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"smooth", 1}, "Smooth (less aliasing)", false));
	{ // the scale the RANDOM / WILD / SAFE pattern buttons draw their notes from (the first is the original acid minor pentatonic)
		StringArray names;
		for (const auto &sc : tb303::scales())
			names.add(sc.name);
		p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"patscale", 1}, "Pattern Scale", names, 0));
	}
	// ARP: plays the notes you hold, one after another at the sequencer's step speed (tempo and DIV), with no host sequencer needed.
	// ENV LOOP: while a note is held the envelopes start over at this rate (a note value of the tempo), so one note sweeps again and again.
	p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"envloop", 1}, "Envelope Loop", StringArray{"Off", "1/4", "1/8", "1/8 Triplet", "1/16", "1/16 Triplet", "1/32", "LFO 1", "LFO 2"}, 0));
	// SEQ LOCK: the internal sequencer's notes snap to the PATTERN SCALE (off: the pattern plays as written)
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"scalelock", 1}, "Sequencer Scale Lock", false));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"arplatch", 1}, "Arp Latch", false));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"arptwo", 1}, "Arp Two Notes", false));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"seqtwo", 1}, "Sequencer Two Notes", false));
	p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"arpmode", 1}, "Arpeggiator", StringArray{"Off", "Up", "Down", "Up-Down", "Random", "As Played", "Up 2 Oct", "Up 3 Oct", "Random +1 Oct", "Random +2 Oct", "Pendulum"}, 0));
	{ // MICRO TUNING: the built-in tunings, then FILE (a loaded .tun / .scl)
		StringArray names;
		for (const auto &t : tb303::tunings())
			names.add(t.name);
		names.add("FILE (.tun / .scl)");
		p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"microtune", 1}, "Micro Tuning", names, 0));
	}
	p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"delaylfo", 1}, "Delay Time LFO", StringArray{"Off", "LFO 1", "LFO 2"}, 0));
	p.push_back(knob("reverbmix", "Reverb Mix", 0.5f)); // the middle is the plain setting; up to 1 the dry sound fades into the cloud
	p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"reverb", 1}, "Reverb", StringArray{"Off", "Spring", "Plate", "Hall", "Ambient"}, 0));
	p.push_back(std::make_unique<AudioParameterChoice>(ParameterID{"wavelfo", 1}, "Wave Position LFO", StringArray{"Off", "LFO 1", "LFO 2"}, 0));
	return {p.begin(), p.end()};
}

namespace {
lemus::Artwork makeBakedArtwork()
{
	lemus::Artwork art;
	auto add = [](lemus::Artwork &a, const unsigned char *data, size_t size, const char *id) {
		juce::MemoryBlock block(data, size);
		if (auto picture = lemus::Picture::load(block))
			a.addMark({id, {}, std::move(picture)});
	};
	// Mockup placement: DINA-303 branding top-left; alien face bottom-right.
	add(art, brand_art::dina303_png, brand_art::dina303_png_size, "roland");
	add(art, brand_art::alien_png, brand_art::alien_png_size, "alien_custom");
	return art;
}
} // namespace

lemus::Artwork TB303Processor::bakedArtwork() { return makeBakedArtwork(); }


// ---- Sound quality (CPU use): one setting for the whole plugin, kept in a small text file ----
namespace {
juce::File qualityFile()
{
	return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
		.getChildFile("Lemus").getChildFile("dna303-quality.txt");
}
int loadQuality()
{
	const auto f = qualityFile();
	if (f.existsAsFile()) {
		const auto t = f.loadFileAsString().trim();
		if (t.containsOnly("0123"))
			return juce::jlimit(0, 3, t.getIntValue());
	}
	return 1; // NORMAL
}
} // namespace

std::atomic<int> &TB303Processor::qualityAtomic()
{
	static std::atomic<int> q{loadQuality()};
	return q;
}

void TB303Processor::setQuality(int q)
{
	q = juce::jlimit(0, 3, q);
	qualityAtomic().store(q);
	const auto f = qualityFile();
	f.getParentDirectory().createDirectory();
	f.replaceWithText(juce::String(q)); // called from the interface thread only
}

namespace {
juce::File mpeFile()
{
	return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
		.getChildFile("Lemus").getChildFile("dna303-mpe.txt");
}
} // namespace

std::atomic<bool> &TB303Processor::mpeAtomic()
{
	static std::atomic<bool> on{[] {
		const auto f = mpeFile();
		return f.existsAsFile() && f.loadFileAsString().trim() == "1";
	}()};
	return on;
}

void TB303Processor::setMpe(bool on) // interface thread
{
	mpeAtomic().store(on);
	const auto f = mpeFile();
	f.getParentDirectory().createDirectory();
	f.replaceWithText(on ? "1" : "0");
}

int TB303Processor::stagesFor(int quality, int baseStages, bool offline, bool poly)
{
	const int s = stagesForQuality(quality, baseStages, offline);
	// POLY: four voices run at once, so each renders one step lighter than the same setting would
	// for a single voice (never below 2x host rate). Mono is untouched.
	return poly && s > 0 ? std::max(baseStages >= 1 ? 1 : 0, s - 1) : s;
}

int TB303Processor::stagesForQuality(int quality, int baseStages, bool offline)
{
	if (quality == kBounce)
		quality = offline ? kHigh : kNormal;
	if (quality == kEco)
		return baseStages >= 1 ? std::max(1, baseStages - 1) : 0;
	if (quality == kHigh)
		return std::min(3, baseStages + 1);
	return baseStages;
}

TB303Processor::TB303Processor(const juce::MemoryBlock *rom, lemus::Artwork artwork)
	: AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
	  m_params(*this, nullptr, "TB303", createLayout()), m_artwork(std::move(artwork))
{
	// Keep any host artwork, but fill absent brand slots with the baked marks. User artwork with
	// the same id wins; otherwise the panel still has the alien and DINA-303 marks.
	const auto baked = bakedArtwork();
	for (const auto &mark : baked.marks())
		if (m_artwork.find(mark.id) == nullptr)
			m_artwork.addMark(mark);

	auto get = [this](const char *id) { return m_params.getRawParameterValue(id); };
	m_tuning = get("tuning");
	m_cutoff = get("cutoff");
	m_resonance = get("resonance");
	m_envMod = get("envmod");
    m_envRange = get("envrange");
	m_slideTime = get("slidetime");
	m_softAttack = get("softattack");
	m_vcaRelease = get("vcarelease");
	m_decay = get("decay");
    m_accentDecay = get("accentdecay");
    m_filterFm = get("filterfm");
    m_fmWaveMorph = get("fmwavemorph");
    m_keyTrack = get("keytrack");
    m_overdrive = get("overdrive");
    m_mutate = get("mutate");
    m_feedback = get("feedback");
    m_auxAttack = get("auxattack");
    m_auxDecay = get("auxdecay");
    m_auxFilter = get("auxfilter");
    m_auxVca = get("auxvca");
    m_pitchEnv = get("pitchenv");
    m_auxVelocity = get("auxvelocity");
    m_velocityDepth = get("velocitydepth");
    m_velocityDest = get("velocitydest");
	m_accent = get("accent");
	m_volume = get("volume");
	m_tempo = get("tempo");
	m_waveform = get("waveform");
    m_subLevel = get("sublevel");
    m_subOctave = get("suboctave");
    m_subFineTune = get("subfinetune");
    m_subWaveMorph = get("subwavemorph");
    m_subSync = get("subsync");
    m_drone = get("drone");
    m_sid = get("sid");
    m_sidPw = get("sidpw");
    m_softSync = get("softsync");
    m_userWave = get("userwave");
    m_wavePos = get("wavepos");
    m_wavLfo = get("wavelfo");
    m_reverbSel = get("reverb");
    m_reverbMix = get("reverbmix");
    m_dlyLfo = get("delaylfo");
    m_userLevel = get("userlevel");
    m_dlyTime = get("delaytime");
    m_dlyIntensity = get("delayintensity");
    m_declickOn = get("declick");
    m_seqProb = get("seqprob");
    m_dlyFeedback = get("delayfeedback");
    m_dlyMix = get("delaymix");
    m_dlySync = get("delaysync");
    m_driveShape = get("driveshape");
    m_drivePost = get("drivepost");
    m_envInvert = get("envinvert");
    m_smooth = get("smooth");
    m_patScale = get("patscale");
    m_arpMode = get("arpmode");
    m_arpLatch = get("arplatch");
    m_arpTwo = get("arptwo");
    m_seqTwo = get("seqtwo");
    m_scaleLock = get("scalelock");
    m_envLoop = get("envloop");
    m_microTune = get("microtune");
    m_driveTight = get("drivetight");
    m_filterHp = get("filterhp");
    m_unisonOn = get("unisonon");
    m_unisonVoices = get("unisonvoices");
    m_unisonSpread = get("unispread");
    m_stereoSpread = get("stereospread");
    m_subPitchEnv = get("subpitchenv");
    m_filterType = get("filtertype");
    m_poly = get("poly");
    m_voicesParam = get("voices");
    m_timeDivParam = get("timediv");
    m_genParam[0] = get("genrandom");
    m_genParam[1] = get("genwild");
    m_genParam[2] = get("gensafe");
    m_genParam[3] = get("patchrandom");
    m_genParam[4] = get("selectrandom");
    m_vcaAttack = get("vcaattack");
    m_vcaAttackDest = get("vcaattackdest");
    m_vcfAttack = get("vcfattack");
    m_lfoRate = get("lforate");
    m_lfoWave = get("lfowave");
    m_lfoDepth = get("lfodepth");
    m_lfoMode = get("lfomode");
    m_lfoDest = get("lfodest");
    m_lfo2Rate = get("lfo2rate");
    m_lfo2Depth = get("lfo2depth");
    m_lfo2Dest = get("lfo2dest");
    m_lfo2Wave = get("lfo2wave");
    m_lfo2Mode = get("lfo2mode");
    m_lfo3Rate = get("lfo3rate"); m_lfo3Depth = get("lfo3depth"); m_lfo3Wave = get("lfo3wave"); m_lfo3Mode = get("lfo3mode"); m_lfo3Dest = get("lfo3dest");
    m_env2Attack = get("env2attack"); m_env2Decay = get("env2decay"); m_env2Depth = get("env2depth"); m_env2Dest = get("env2dest");
	m_mode = get(kModeId);
	m_track = get(kTrackId);
	m_sync = get("sync");
	for (size_t i = 0; i < m_trims.size(); ++i)
		m_trims[i] = get(kTrimIds[i]);
	m_fullCutOff = get("fullcutoff");
    m_sweepSpeed = get("sweepspeed");
    m_accentSweepMode = get("accentsweepmode");
    m_filterSlope = get("filterslope");
    m_filterMode = get("filtermode");
    m_resonanceRange = get("resonancerange");
	m_lastCal.fill(-1);
	for (auto &c : m_scope)
		c.assign(size_t(kScopeFrames), 0.0f);

	m_romOk = rom != nullptr && m_machine.setRom(static_cast<const uint8_t *>(rom->getData()), rom->getSize());
	m_machine.clearPatterns(); // no factory patterns: a new unit starts with every pattern cleared
	m_machine.powerOn();
	m_queue.reserve(64);
}

void TB303Processor::renderVoice(float *out, int n, int at)
{
	const bool tap = at >= 0;
	float *s1 = tap ? m_tap[ScopeS1].data() + at : nullptr;
	float *tp6 = tap ? m_tap[ScopeTp6].data() + at : nullptr;

	int done = 0;
	float minOut = 0.0f;
	float maxOut = 0.0f;
	bool haveRange = false;

	while (done < n) {
		const int chunk = std::min(n - done, m_lfoBlockSize);
		const int loopSrc = m_envLoop ? juce::roundToInt(m_envLoop->load()) : 0; // 7: LFO 1, 8: LFO 2 (each LFO cycle starts the envelopes again)
		const double lfoBefore = loopSrc >= 7 ? m_voice.lfoPhase(loopSrc - 7) : 0.0;
		const bool lfo3Loop = m_blockControls.lfo3Depth > 0.0 && m_blockControls.lfo3Destination == 2; // LFO 3 > ENV LOOP
		const double lfo3Before = m_voice.lfoPhase(2);
		// LFO SYNC in POLY: every voice's LFO runs with the first one's (one that had slept used to come back out of step)
		if (m_polyOn)
			for (auto &ex : m_extra)
				for (int l = 0; l < 3; ++l)
					if ((l == 2 ? m_blockControls.lfo3Mode : l ? m_blockControls.lfo2Mode : m_blockControls.lfoMode) == 1)
						ex.voice.followLfo(m_voice, l);
		m_voice.advanceLfo(chunk, m_lfoBpm);
		const bool lfoWrapped = (loopSrc >= 7 && m_voice.lfoPhase(loopSrc - 7) < lfoBefore) || (lfo3Loop && m_voice.lfoPhase(2) < lfo3Before);
		if (lfoWrapped && m_voiceGate)
			m_voice.retrigger();

		if (m_asleep && !m_voice.switching()) { // (a voice still settling after a change of oversampling stays awake until done)
			juce::FloatVectorOperations::clear(out + done, chunk);
			if (tap) {
				juce::FloatVectorOperations::clear(s1 + done, chunk);
				juce::FloatVectorOperations::clear(tp6 + done, chunk);
			}
		} else {
			m_voice.render(out + done, chunk,
				tap ? s1 + done : nullptr,
				tap ? tp6 + done : nullptr);

			if (!tap) {
				const auto range = juce::FloatVectorOperations::findMinAndMax(out + done, chunk);
				if (!haveRange) {
					minOut = range.getStart();
					maxOut = range.getEnd();
					haveRange = true;
				} else {
					minOut = std::min(minOut, range.getStart());
					maxOut = std::max(maxOut, range.getEnd());
				}
			}
		}

		// POLY: the other three voices, added in while they sound.
		for (auto &ex : m_extra) {
			if (ex.asleep && !ex.voice.switching())
				continue;
			ex.voice.advanceLfo(chunk, m_lfoBpm);
			if (lfoWrapped && ex.gate)
				ex.voice.retrigger();
			ex.voice.render(m_polyTmp.data(), chunk);
			juce::FloatVectorOperations::add(out + done, m_polyTmp.data(), chunk);
			const auto range = juce::FloatVectorOperations::findMinAndMax(m_polyTmp.data(), chunk);
			if (ex.gate || ex.voice.switching() || std::max(-range.getStart(), range.getEnd()) > 1e-6f) {
				ex.quiet = 0;
			} else {
				const auto pr = ex.voice.probe();
				if (ex.quiet == 0)
					ex.from = pr;
				ex.quiet += chunk;
				if (ex.quiet >= int(0.1 * m_rate)) {
					if ((quality() != kEco && std::abs(pr.meg - ex.from.meg) > 1e-4) || std::abs(pr.accentSweep - ex.from.accentSweep) > 1e-4 ||
						std::abs(pr.veg - ex.from.veg) > 1e-9) {
						ex.from = pr;
						ex.quiet = chunk;
					} else {
						ex.asleep = true;
					}
				}
			}
		}
		if (m_polyOn)
			{ // the voices share the headroom; the gain follows the voice count smoothly
				const float target = polyGain();
				if (m_polyGainNow == target) {
					juce::FloatVectorOperations::multiply(out + done, target, chunk);
				} else {
					const float step = (target - m_polyGainNow) / float(chunk);
					for (int i = 0; i < chunk; ++i) {
						m_polyGainNow += step;
						out[done + i] *= m_polyGainNow;
					}
					m_polyGainNow = target;
				}
			}

		done += chunk;
	}

	if (m_asleep || tap || n <= 0)
		return;

	// Sleep once the gate is closed, the output has stayed under -120 dB for 100 ms, and the
	// envelopes haven't moved in that time: the MEG can take 4 s to empty at full DECAY, and the
	// accent sweep rests at about 3.2 V, not 0. Waking just carries on from the settled state.
	if (m_voiceGate || m_voice.switching() || std::max(-minOut, maxOut) > 1e-6f) {
		m_quietSamples = 0;
		return;
	}

	const auto p = m_voice.probe();

	if (m_quietSamples == 0)
		m_quietFrom = p;

	m_quietSamples += n;

	if (m_quietSamples < int(0.1 * m_rate))
		return;

	// (ECO does not wait for the decay envelope to empty, up to 4 s at full DECAY: the next note starts it afresh)
	if ((quality() != kEco && std::abs(p.meg - m_quietFrom.meg) > 1e-4) || std::abs(p.accentSweep - m_quietFrom.accentSweep) > 1e-4 ||
		std::abs(p.veg - m_quietFrom.veg) > 1e-9) {
		m_quietFrom = p; // still settling: watch the next 100 ms
		m_quietSamples = n;
		return;
	}

	m_asleep = true;
}

double TB303Processor::tempoBpm(double knob, double rScale)
{
	// Period proportional to (R_fixed + R_pot); TEMPO is 1M C-taper (reverse log), CW = fast.
	// R_fixed (R18 + TM1) is trimmed so full CW is 300 BPM; full CCW is 40 BPM.
	constexpr double rFixed = 1e6 * 40.0 / 260.0;
	constexpr double b = 32.11;
	const double x = 1 - std::clamp(knob, 0.0, 1.0);
	const double rPot = 1e6 * (std::pow(b, x) - 1) / (b - 1);
	return 300.0 * rFixed / (rFixed * rScale + rPot);
}

tb303::trims::Trims TB303Processor::trims() const
{
	const auto nominal = trimDefaults(m_modelVersion.load());
	const double def[6] = {nominal.tm1, nominal.tm2, nominal.tm3, nominal.tm4, nominal.tm5, nominal.tm6};
	double v[6];
	for (size_t i = 0; i < 6; ++i)
		v[i] = trimAtFactory(int(i)) ? def[i] : double(m_trims[i]->load());
	return {v[0], v[1], v[2], v[3], v[4], v[5]};
}

bool TB303Processor::trimAtFactory(int i) const
{
	const auto nominal = trimDefaults(m_modelVersion.load());
	const double def[6] = {nominal.tm1, nominal.tm2, nominal.tm3, nominal.tm4, nominal.tm5, nominal.tm6};
	return std::abs(double(m_trims[size_t(i)]->load()) - def[i]) < 1e-4;
}

void TB303Processor::setScopeOn(bool on)
{
	m_scopeOn = on;
}

void TB303Processor::readScope(int channel, float *dst, int n, uint32_t end) const
{
	n = juce::jlimit(0, kScopeFrames / 2, n);
	const auto &ring = m_scope[size_t(channel)];
	for (int i = 0; i < n; ++i)
		dst[i] = ring[size_t((end - uint32_t(n) + uint32_t(i)) & uint32_t(kScopeFrames - 1))];
}

juce::String TB303Processor::hzText(double hz)
{
	return hz >= 1000 ? juce::String(hz / 1000, 2) + " kHz" : juce::String(juce::roundToInt(hz)) + " Hz";
}

bool TB303Processor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
	const auto out = layouts.getMainOutputChannelSet();
	return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

static double delayDivBeatsSec(double t, double bpm) { return TB303Processor::delayDivBeats(TB303Processor::delayDivIndex(float(t))) * 60.0 / bpm; }

bool TB303Processor::harshSource() const
{
	return m_smooth->load() > 0.5f && (m_sid->load() > 0.5f || (m_subSync->load() > 0.5f && m_softSync->load() < 0.5f) ||
	                                  ((juce::roundToInt(m_driveShape->load()) == 3 || juce::roundToInt(m_driveShape->load()) == 5) && m_overdrive->load() > 0.02f * kDistKnee) || m_userWave->load() > 0.5f);
}

void TB303Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	for (auto &b : m_dlyBuf)
		b.assign(size_t(sampleRate * 2.05) + 8, 0.0f); // up to two seconds of echo (a half note at 60 BPM)
	m_dlyPos = 0;
	m_dlyLp[0] = m_dlyLp[1] = 0.0f;
	m_dlyActive = false;
	m_reverb.prepare(sampleRate);
	m_genPrimed.store(false);
	m_rate = sampleRate;
	m_oscStride = std::max(1, juce::roundToInt(sampleRate / 11025.0));
	m_lfoBlockSize = std::max(1, samplesPerBlock);
	for (auto &t : m_tap)
		t.assign(size_t(std::max(samplesPerBlock, 4096)), 0.0f);
	calibrationChanged();
	applyCalibration();
	// The voices start at the oversampling this setting plays at, so nothing has to change once the sound has begun
	// (ECO, HIGH, POLY and a BOUNCE export used to start with half a second of silence).
	if ((m_poly->load() > 0.5f) != m_polyOn) {
		m_polyOn = !m_polyOn;
		m_arpSounding = m_arpSounding2 = -1;
		m_arpCount = m_arpDown = 0;
		m_midi.allNotesOff();
		polyAllOff();
		forgetExtraDrone(0);
		m_midiActive = false;
		m_linesStale = true;
	}
	const int plain = stagesFor(quality(), tb303::Voice::baseStagesFor(sampleRate), isNonRealtime(), m_polyOn);
	const int stages = harshSource() ? std::min(3, plain + 1) : plain;
	m_voice.setControls(currentControls());
	m_voice.prepare(sampleRate, samplesPerBlock, stages);
	{
		auto ec = currentControls();
		for (auto &ex : m_extra) {
			ex.voice.setControls(ec);
			ex.voice.prepare(sampleRate, samplesPerBlock, stages);
			ex.asleep = true;
			ex.gate = false;
		}
		m_polyTmp.assign(size_t(std::max(samplesPerBlock, 4096)), 0.0f);
	}
	wake();
	m_heldFirst = m_heldCount = 0;
	m_samples = 0;
	m_latency = juce::roundToInt(kLatencySeconds * sampleRate);
	setLatencySamples(m_latency);
}

bool TB303Processor::calibrationChanged()
{
	bool changed = false;
	for (size_t i = 0; i < 8; ++i) {
		const float v = i < 6 ? m_trims[i]->load() : i == 6 ? m_fullCutOff->load() : float(m_modelVersion.load());
		changed = changed || v != m_lastCal[i];
		m_lastCal[i] = v;
	}
	return changed;
}

void TB303Processor::applyCalibration()
{
	const int model = m_modelVersion.load();
	tb303::Calibration c = tb303::unitCalibration(model);
	const auto t = trims();
	if (model >= 2 || t.tm3 != trimDefaults(model).tm3) // model 1: at its default TM3 is the unit's ring exactly
		c.vcfRingHz = tb303::trims::tm3RingHz(t.tm3);
	c.vcoScale = tb303::trims::vcoScale(t);
	c.tuneCents = tb303::trims::tuneCents(t);
	// At the measured unit's own top (model 2 on) FULL CUT OFF is the unit's law exactly.
	const float top = m_fullCutOff->load();
	c.cutoffTaperMid = model >= 2 && std::abs(top - kUnitTopHz) < 0.5f ? 0.0 : potMidForTop(top, model);
	m_voice.setCalibration(c);
	for (auto &ex : m_extra)
		ex.voice.setCalibration(c);
	m_machine.setIrqSeconds(tb303::trims::irqSeconds(t.tm2));
}

tb303::Controls TB303Processor::currentControls() const
{
	tb303::Controls c;
	c.tuning = m_tuning->load();
	c.cutoff = m_cutoff->load();
	c.resonance = m_resonance->load();
	c.envMod = m_envMod->load();
    c.envRange = m_envRange->load();
	c.slideTime = m_slideTime->load();
	c.softAttack = m_softAttack->load();
	c.vcaRelease = m_vcaRelease->load() * 3.0;
	c.decay = m_decay->load();
    c.accentDecay = m_accentDecay->load();
    c.filterFm = m_filterFm->load();
    c.fmWaveMorph = m_fmWaveMorph->load();
    c.keyTrack = m_keyTrack->load();
    { // DIST: the first 60 % of the knob is the whole of the old one; above that the sound breaks up
        const double d = double(m_overdrive->load());
        c.overdrive = d <= double(kDistKnee) ? d / double(kDistKnee) : 1.0 + (d - double(kDistKnee)) / (1.0 - double(kDistKnee));
    }
    c.mutate = m_mutate->load();
    c.feedback = m_feedback->load();
    c.auxAttack = m_auxAttack->load();
    c.auxDecay = m_auxDecay->load();
    c.auxFilter = m_auxFilter->load();
    c.auxVca = m_auxVca->load();
    c.pitchEnv = m_pitchEnv->load();
    c.auxVelocity = m_auxVelocity->load();
    c.velocityDepth = m_velocityDepth->load();
    c.velocityDestination = juce::roundToInt(m_velocityDest->load());
	c.accent = m_accent->load();
	c.volume = m_volume->load();
	c.waveformMode = juce::roundToInt(m_waveform->load());
    c.square = c.waveformMode == 2;
    c.subLevel = m_subLevel->load();
    c.subOctave = juce::roundToInt(m_subOctave->load()) - 2;
    c.subFineTune = m_subFineTune->load();
    c.subWaveMorph = m_subWaveMorph->load();
    c.subSync = m_subSync->load() > 0.5f;
    c.lfoRate = m_lfoRate->load();
    c.lfoWave = juce::roundToInt(m_lfoWave->load());
    c.lfoDepth = m_lfoDepth->load();
    c.lfoMode = juce::roundToInt(m_lfoMode->load());
    c.lfoDestination = juce::roundToInt(m_lfoDest->load());
    c.lfo2Rate = m_lfo2Rate->load();
    c.lfo2Depth = m_lfo2Depth->load();
    c.lfo2Destination = juce::roundToInt(m_lfo2Dest->load());
    c.lfo2Wave = juce::roundToInt(m_lfo2Wave->load());
    c.lfo2Mode = juce::roundToInt(m_lfo2Mode->load());
    c.lfo3Rate = m_lfo3Rate->load(); c.lfo3Depth = m_lfo3Depth->load();
    c.declick = m_declickOn != nullptr && m_declickOn->load() > 0.5f;
    c.lfo3Wave = juce::roundToInt(m_lfo3Wave->load()); c.lfo3Mode = juce::roundToInt(m_lfo3Mode->load()); c.lfo3Destination = juce::roundToInt(m_lfo3Dest->load());
    c.env2Attack = m_env2Attack->load(); c.env2Decay = m_env2Decay->load(); c.env2Depth = m_env2Depth->load(); c.env2Destination = juce::roundToInt(m_env2Dest->load());
    c.sweepSpeed = juce::roundToInt(m_sweepSpeed->load());
    c.accentSweepMode = juce::roundToInt(m_accentSweepMode->load());
    c.filterSlope = juce::roundToInt(m_filterSlope->load());
    c.drone = m_drone->load() > 0.5f;
    c.sid = m_sid->load() > 0.5f;
    c.sidPulseWidth = double(m_sidPw->load());
    c.softSync = m_softSync->load() > 0.5f;
    c.userWave = m_userWave->load() > 0.5f;
    c.userPos = double(m_wavePos->load());
    c.userPosLfo = m_wavLfo != nullptr ? juce::roundToInt(m_wavLfo->load()) : 0;
    c.userLevel = double(m_userLevel->load());
    c.userTable = m_tablePtr.load();
    c.subPitchEnv = double(m_subPitchEnv->load());
    c.vcaAttackDest = juce::roundToInt(m_vcaAttackDest->load());
    c.vcaAttack = m_vcaAttack->load() < 0.005f ? 0.0 : 0.05 * std::pow(400.0, double(m_vcaAttack->load()));
    c.vcfAttack = m_vcfAttack->load() < 0.005f ? 0.0 : 0.05 * std::pow(400.0, double(m_vcfAttack->load()));
    c.filterMode = m_filterHp->load() > 0.5f ? 3 : juce::roundToInt(m_filterMode->load());
    c.driveShape = juce::roundToInt(m_driveShape->load());
    c.drivePost = m_drivePost->load() > 0.5f;
    c.envInvert = m_envInvert->load() > 0.5f;
    c.driveTight = double(m_driveTight->load());
    c.unisonVoices = m_unisonOn->load() > 0.5f ? 2 + juce::roundToInt(juce::jlimit(0.0f, 1.0f, m_unisonVoices->load()) * 5.0f) : 1;
    c.unisonSpread = double(m_unisonSpread->load());
    c.filterType = juce::roundToInt(m_filterType->load());
    c.lite = m_polyOn;
    c.controlDiv = quality() != kEco ? 1 : m_rate >= 176000 ? 8 : m_rate >= 88000 ? 4 : 2; // ECO: the envelopes at about 24 kHz
    c.extendedResonance = juce::roundToInt(m_resonanceRange->load()) == 1;
	return c;
}

void TB303Processor::setKey(tb303::Machine::Key k, bool down)
{
	// Which pattern is selected: the rotary picks the group, the white keys 1-8 the pattern and
	// ACCENT / SLIDE the section, when the panel is in a PATTERN mode and not entering notes.
	bool entering = false;
	{
		const juce::SpinLock::ScopedLockType snapLock(m_snapLock);
		entering = m_snap.leds[size_t(tb303::Machine::Led::PitchMode)] > 0.5f || m_snap.leds[size_t(tb303::Machine::Led::TimeMode)] > 0.5f;
	}
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	if (down && !entering && int(m_mode->load()) >= 2) {
		static const int white[13] = {0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6, 7};
		const int i = int(k);
		if (i <= 12 && white[i] >= 0)
			m_selPattern = white[i];
		else if (k == tb303::Machine::Key::Accent)
			m_selSection = 0;
		else if (k == tb303::Machine::Key::Slide)
			m_selSection = 1;
	}
	m_queue.push_back({int(k), down});
}

juce::String TB303Processor::slotName(const std::array<int, 3> &s)
{
	static const char *groups[] = {"I", "II", "III", "IV"};
	return juce::String(groups[juce::jlimit(0, 3, s[0])]) + "-" + (s[1] ? "B" : "A") + "-" + juce::String(s[2] + 1);
}

juce::String TB303Processor::randomizePattern(int style)
{
	std::random_device rd;
	std::mt19937 rng(rd() ^ juce::Time::getMillisecondCounter());
	const int scale = m_patScale != nullptr ? juce::roundToInt(m_patScale->load()) : 0;
	auto steps = style == 1 ? tb303::wildPattern(rng, scale) : style == 2 ? tb303::safePattern(rng, scale) : tb303::randomPattern(rng, scale);
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	// The firmware's own selection (read from its RAM, so right after a preset or session load);
	// the key-press record is only the fallback before the first block has run.
	int sec = m_selSection, pat = m_selPattern;
	if (const int fw = m_fwSelected.load(); fw >= 0) {
		sec = (fw >> 3) & 1;
		pat = fw & 7;
	}
	m_randomSlot = {juce::jlimit(0, 3, int(m_track->load()) / 2), sec, pat};
	m_randomSteps = std::move(steps);
	m_queue.push_back({-2, true});
	return juce::String(style == 1 ? "WILD" : style == 2 ? "SAFE" : "RANDOM") + "  PATTERN " + slotName(m_randomSlot) + "  (SHIFT-CLICK: UNDO)";
}

void TB303Processor::handleAsyncUpdate() // message thread
{
	const int req = m_genRequest.exchange(0);
	for (int i = 0; i < 3; ++i)
		if (req & (1 << i))
			randomizePattern(i); // style: 0 RANDOM, 1 WILD, 2 SAFE
	if (req & 8)
		randomizePatch();
	if (req & 16)
		randomizeSelect();
}

juce::String TB303Processor::pressSelect()
{
	if (m_selectParam == nullptr)
		for (auto *p : getParameters())
			if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(p))
				if (r->paramID == "selectrandom")
					m_selectParam = r;
	if (m_selectParam == nullptr)
		return randomizeSelect(true);
	m_selectFromPanel.store(true);
	m_selectParam->beginChangeGesture();
	m_selectParam->setValueNotifyingHost(1.0f);
	const auto msg = randomizeSelect(true);
	m_selectParam->setValueNotifyingHost(0.0f);
	m_selectParam->endChangeGesture();
	m_selectFromPanel.store(false);
	return msg;
}

void TB303Processor::setTable(std::shared_ptr<const tb303::WaveTable> t)
{
	std::shared_ptr<const tb303::WaveTable> old;
	{
		const juce::SpinLock::ScopedLockType l(m_tableLock);
		old = m_table;
		m_table = t;
		m_tablePtr.store(t.get());
	}
	if (old != nullptr) {
		m_retired.push_back(std::move(old));
		if (m_retired.size() > 8)
			m_retired.erase(m_retired.begin());
	}
}

void TB303Processor::clearWavetable()
{
	setTable(nullptr);
}

// A dropped .wav: mono (the first channel), 2048 samples a frame. A file that is a whole number of 2048-sample frames is read as
// that many frames (up to 64); a shorter one is stretched to a single frame; any other length is one cycle per 2048 samples with
// the remainder dropped. The file is read here (PCM 8 / 16 / 24 / 32-bit or 32 / 64-bit float, any rate, any channel count).
// Heavy (it builds the band-limited copies), so message thread only.
juce::String TB303Processor::loadWavetable(const juce::File &file)
{
	JUCE_ASSERT_MESSAGE_THREAD
	juce::MemoryBlock data;
	if (file.getSize() > 64LL * 1024 * 1024 || !file.loadFileAsData(data))
		return "Couldn't read " + file.getFileName() + ".";
	const auto *d = static_cast<const uint8_t *>(data.getData());
	const size_t size = data.getSize();
	auto u16 = [&](size_t o) { return o + 2 <= size ? unsigned(d[o]) | (unsigned(d[o + 1]) << 8) : 0u; };
	auto u32 = [&](size_t o) { return o + 4 <= size ? unsigned(d[o]) | (unsigned(d[o + 1]) << 8) | (unsigned(d[o + 2]) << 16) | (unsigned(d[o + 3]) << 24) : 0u; };
	if (size < 44 || std::memcmp(d, "RIFF", 4) != 0 || std::memcmp(d + 8, "WAVE", 4) != 0)
		return file.getFileName() + " isn't a .wav file.";
	unsigned tag = 0, channels = 0, bits = 0;
	size_t dataAt = 0, dataLen = 0;
	int clmFrame = 0; // a Serum-style "clm " chunk names the frame length ("<!>2048 ...")
	for (size_t o = 12; o + 8 <= size;) {
		const unsigned len = u32(o + 4);
		if (std::memcmp(d + o, "clm ", 4) == 0 && len >= 8 && o + 8 + 8 <= size && std::memcmp(d + o + 8, "<!>", 3) == 0)
			clmFrame = std::atoi(std::string(reinterpret_cast<const char *>(d + o + 11), std::min<size_t>(5, size - (o + 11))).c_str());
		if (std::memcmp(d + o, "fmt ", 4) == 0 && len >= 16) {
			tag = u16(o + 8);
			channels = u16(o + 10);
			bits = u16(o + 22);
			if (tag == 0xfffe && len >= 26)
				tag = u16(o + 32); // extensible: the sub-format's first word
		} else if (std::memcmp(d + o, "data", 4) == 0) {
			dataAt = o + 8;
			dataLen = std::min<size_t>(len, size - dataAt);
			break;
		}
		o += 8 + size_t(len) + (len & 1u);
	}
	const bool isFloat = tag == 3;
	if ((tag != 1 && tag != 3) || channels < 1 || dataAt == 0 || !(bits == 8 || bits == 16 || bits == 24 || bits == 32 || (isFloat && bits == 64)))
		return file.getFileName() + " is a kind of .wav I can't read (use 16 or 24-bit PCM, or float).";
	const size_t bytes = bits / 8, frameBytes = bytes * channels;
	const size_t len = dataLen / frameBytes;
	if (len < 16 || len > size_t(64) * 2048 * 8)
		return file.getFileName() + " is " + (len < 16 ? "too short" : "too long (the limit is 64 frames of 2048 samples)") + ".";
	std::vector<float> x(len);
	for (size_t i = 0; i < len; ++i) {
		const uint8_t *p = d + dataAt + i * frameBytes; // the first channel
		float v = 0.0f;
		if (isFloat) {
			if (bits == 32) { float f; std::memcpy(&f, p, 4); v = f; }
			else { double f; std::memcpy(&f, p, 8); v = float(f); }
		} else if (bits == 8) v = (float(p[0]) - 128.0f) / 128.0f;
		else if (bits == 16) v = float(int16_t(p[0] | (p[1] << 8))) / 32768.0f;
		else if (bits == 24) v = float((int32_t(p[0]) << 8 | int32_t(p[1]) << 16 | int32_t(p[2]) << 24) >> 8) / 8388608.0f;
		else v = float(int32_t(uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24))) / 2147483648.0f;
		x[i] = std::isfinite(v) ? v : 0.0f;
	}
	// The frame length: named by a "clm " chunk, else 2048 when the file is whole frames of that, else the largest common size
	// (4096, 1024, 512, 256) it divides into, else 2048 with the remainder dropped. A file shorter than a frame is one cycle.
	// Every frame is resampled to 2048 samples.
	auto pow2 = [](size_t n) { return n >= 64 && n <= 8192 && (n & (n - 1)) == 0; };
	size_t frameLen = 2048;
	if (pow2(size_t(clmFrame)) && len >= size_t(clmFrame))
		frameLen = size_t(clmFrame);
	else if (len < 2048)
		frameLen = len;
	else if (len % 2048 != 0)
		for (const size_t f : {size_t(4096), size_t(1024), size_t(512), size_t(256)})
			if (len % f == 0 && len / f >= 2) {
				frameLen = f;
				break;
			}
	const size_t frames = std::max<size_t>(1, std::min<size_t>(tb303::WaveTable::kMaxFrames, len / frameLen));
	std::vector<float> s(frames * size_t(tb303::WaveTable::kSize));
	for (size_t f = 0; f < frames; ++f)
		tb303::WaveTable::resampleFrame(x.data() + f * frameLen, int(frameLen), s.data() + f * size_t(tb303::WaveTable::kSize));
	auto t = std::make_shared<const tb303::WaveTable>(tb303::WaveTable::build(s, file.getFileNameWithoutExtension().toStdString()));
	if (!t->valid())
		return file.getFileName() + " holds no usable wave.";
	setTable(t);
	return {};
}

int TB303Processor::factoryCount() { return tb303::factorywaves::kCount; }
juce::String TB303Processor::factoryName(int index) { return juce::String(tb303::factorywaves::name(index)); }

void TB303Processor::loadFactoryTable(int index)
{
	index = (index % tb303::factorywaves::kCount + tb303::factorywaves::kCount) % tb303::factorywaves::kCount;
	auto t = std::make_shared<const tb303::WaveTable>(tb303::WaveTable::build(tb303::factorywaves::generate(index), tb303::factorywaves::name(index)));
	if (t->valid())
		setTable(t);
}

int TB303Processor::factoryIndex() const
{
	const auto table = wavetable();
	if (table == nullptr || !table->valid())
		return -1;
	for (int i = 0; i < tb303::factorywaves::kCount; ++i)
		if (table->name() == tb303::factorywaves::name(i))
			return i;
	return -1;
}

juce::String TB303Processor::pressPatch(int style)
{
	if (m_patchParam == nullptr)
		for (auto *p : getParameters())
			if (auto *r = dynamic_cast<juce::RangedAudioParameter *>(p))
				if (r->paramID == "patchrandom")
					m_patchParam = r;
	juce::String msg;
	auto work = [this, &msg, style] { msg = randomizePatch(style); };
	auto quietly = [this, &work] {
		if (runQuietly)
			runQuietly(work);
		else
			work();
	};
	if (m_patchParam == nullptr) {
		quietly();
		return msg;
	}
	m_patchFromPanel.store(true);
	m_patchParam->beginChangeGesture();
	m_patchParam->setValueNotifyingHost(1.0f);
	quietly();
	m_patchParam->setValueNotifyingHost(0.0f);
	m_patchParam->endChangeGesture();
	return msg;
}

juce::String TB303Processor::randomizePatch(int style) // style: 0 REGULAR, 1 WILD (extreme), 2 SAFE (conservative)
{
	std::random_device rd;
	std::mt19937 rng(rd() ^ juce::Time::getMillisecondCounter());
	auto U = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };
	auto set = [this](const char *id, float v01) { // a value 0..1 across the parameter's own range
		if (auto *prm = m_params.getParameter(id))
			prm->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v01));
	};
	auto pick = [&](const char *id, std::initializer_list<float> weights) -> int { // a choice, weighted; returns its index
		auto *prm = m_params.getParameter(id);
		if (prm == nullptr)
			return 0;
		const int n = int(weights.size());
		std::discrete_distribution<int> d(weights.begin(), weights.end());
		const int i = d(rng);
		prm->setValueNotifyingHost(n > 1 ? float(i) / float(n - 1) : 0.0f);
		return i;
	};
	// REGULAR keeps each range as written. WILD stretches it well past both ends, SAFE squeezes it toward the middle and caps the harsh ones.
	auto K = [&](float lo, float hi) {
		const float mid = 0.5f * (lo + hi), half = 0.5f * (hi - lo) * (style == 1 ? 2.5f : style == 2 ? 0.45f : 1.0f);
		return U(juce::jmax(0.0f, mid - half), juce::jmin(1.0f, mid + half));
	};
	auto KC = [&](float lo, float hi, float safeCap) { return style == 2 ? juce::jmin(K(lo, hi), safeCap) : K(lo, hi); };
	// knobs: a range each that stays musical (a full sweep of everything at once is mostly noise)
	set("cutoff", style == 1 ? U(0.12f, 1.0f) : K(0.3f, 0.95f)); // never so low that the filter shuts the sound
	set("resonance", KC(0.0f, 0.92f, 0.55f));
	set("envmod", K(0.0f, 1.0f));
	set("envrange", K(0.2f, 1.0f));
	set("decay", K(0.0f, 1.0f));
	set("accent", K(0.0f, 1.0f));
	set("accentdecay", K(0.0f, 0.6f));
	set("slidetime", K(0.0f, 0.5f));
	set("softattack", juce::jmin(K(0.0f, 0.35f), 0.2f)); // no long attack: a random patch must speak at once
	set("vcarelease", juce::jmin(K(0.0f, 0.4f), 0.3f));
	set("velocitydepth", K(0.0f, 0.7f));
	const float subLevel = K(0.0f, 1.0f);
	set("subwavemorph", K(0.0f, 1.0f));
	set("subfinetune", K(0.4f, 0.6f));
	set("fmwavemorph", K(0.0f, 1.0f));
	set("filterfm", KC(0.0f, 0.5f, 0.12f));
	set("keytrack", K(0.0f, 1.0f));
	// DIST: kept gentle, a random patch must never startle the listener (WILD tops out lower than it used to, FOLD is rare and lower still)
	const int driveShape = pick("driveshape", {3, 3, 2, 0.5f, 2, 1, 1.5f});
	set("overdrive", kDistKnee * juce::jmin(KC(0.0f, 0.6f, 0.15f), style == 1 ? 0.4f : 0.3f, driveShape == 3 || driveShape == 5 ? 0.2f : 1.0f));
	set("mutate", 0.0f); // MUTATE is retired from the panel: random patches leave it off
	set("feedback", KC(0.0f, 0.5f, 0.15f));
	// The aux envelopes (ENV and ENV 2) belong to WILD alone: SAFE and REGULAR leave both neutral, so they don't touch the sound
	if (style == 1) {
		set("auxattack", juce::jmin(K(0.0f, 1.0f), 0.25f)); // a slow aux attack would hold the note back
		set("auxdecay", K(0.0f, 1.0f));
		set("auxvelocity", K(0.0f, 1.0f));
		set("auxfilter", K(0.25f, 0.75f)); // bipolar: 0.5 is centre
		// ENV 2: about two patches in three, to anything but the VCA (as AUX VCA, a jump in the volume clicks)
		const bool use2 = U(0.0f, 1.0f) < 0.65f;
		set("env2attack", juce::jmin(U(0.0f, 1.0f), 0.3f));
		set("env2decay", U(0.1f, 0.8f));
		set("env2depth", use2 ? (U(0.0f, 1.0f) < 0.5f ? U(0.2f, 0.45f) : U(0.55f, 0.85f)) : 0.5f); // bipolar: 0.5 is off; never the very ends
		set("env2dest", float(juce::jlimit(1, 5, 1 + int(U(0.0f, 5.0f)))) / 5.0f);
	} else {
		set("auxfilter", 0.5f);
		set("env2depth", 0.5f);
	}
	set("auxvca", 0.5f); // AUX VCA is not randomised (it made notes click): always neutral, no change to the volume
	{ // LFO 3 is used only now and then (about one patch in seven), and gently; otherwise it is left off
		const bool use3 = U(0.0f, 1.0f) < 0.15f;
		set("lfo3depth", use3 ? U(0.1f, 0.35f) : 0.0f);
		if (use3) {
			set("lfo3rate", U(0.15f, 0.6f));
			set("lfo3wave", float(juce::jlimit(0, 4, int(U(0.0f, 5.0f)))) / 5.0f); // not NOISE
			set("lfo3dest", float(juce::jlimit(0, 7, int(U(0.0f, 8.0f)))) / 7.0f);
		}
	}
	// The pitch envelopes stay at their normal state, exactly zero (0.5 is the centre of the bipolar knob), in SAFE and REGULAR. WILD may
	// bend them: each one about half the time, a moderate amount either way.
	auto pitchEnv = [&]() { return style == 1 && U(0.0f, 1.0f) < 0.5f ? 0.5f + (U(0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f) * U(0.08f, 0.3f) : 0.5f; };
	set("pitchenv", pitchEnv());
	set("subpitchenv", pitchEnv());
	set("lforate", K(0.0f, 1.0f));
	float lfoDepth = KC(0.0f, 0.6f, 0.25f);
	set("lfo2rate", K(0.0f, 1.0f));
	float lfo2Depth = KC(0.0f, 0.5f, 0.25f);
	// switches: the classic 303 setting most of the time
	const int wave = pick("waveform", {1, 0.3f, 1});
	set("sublevel", wave == 1 ? U(0.75f, 1.0f) : subLevel); // SUB wave picked: the sub level is up, or there is no sound
	pick("suboctave", {1, 2, 4, 1, 1});
	pick("filtertype", {6, 1.5f, 1.5f});
	set("filterhp", 0.0f);
	if (pick("filtermode", {7, 1.5f, 1.5f}) != 0)
		set("cutoff", U(0.35f, 0.65f)); // BP / SEM sweep the whole spectrum: keep the band where a bass note has harmonics
	pick("filterslope", {1, 4, 1});
	pick("resonancerange", {4, 1});
	pick("lfowave", {1, 1, 1, 1, 1, 0.5f});
	pick("lfomode", {3, 1});
	if (pick("lfodest", {1, 1, 1, 1}) == 2)
		lfoDepth = std::min(lfoDepth, 0.3f); // on the VCA a deep LFO would mute it
	if (pick("lfo2dest", {1, 1, 1, 1}) == 2)
		lfo2Depth = std::min(lfo2Depth, 0.3f);
	set("lfodepth", lfoDepth);
	set("lfo2depth", lfo2Depth);
	pick("lfo2wave", {1, 1, 1, 1, 1, 0.5f});
	pick("lfo2mode", {3, 1});
	pick("sweepspeed", {1, 3, 1});
	pick("accentsweepmode", {1, 1, 3});
	pick("velocitydest", {1, 1, 1, 1});
	pick("vcaattackdest", {1, 1, 1});
	// More of the sound: the attack times stay short (a long one would swallow short notes), the distortion's TIGHT follows the drive, and the
	// sub sync is mostly off (SAFE: always). Left alone on purpose: tuning, volume, tempo / sync / pattern divider, poly / voices / drone, unison
	// and spread, the delay, the user wave switch / level / position, and the full cut-off range (all are set-up, not sound design).
	set("vcaattack", style == 2 ? 0.0f : juce::jmin(K(0.0f, 0.12f), 0.08f));
	set("vcfattack", style == 2 ? 0.0f : juce::jmin(K(0.0f, 0.25f), 0.15f));
	set("drivetight", m_params.getParameter("overdrive") != nullptr && m_params.getParameter("overdrive")->getValue() > 0.1f * kDistKnee ? K(0.0f, 0.7f) : 0.0f);
	set("sidpw", K(0.2f, 0.8f));
	if (auto *prm = m_params.getParameter("sid")) // the C64 SID oscillator: now and then (SAFE 1 in 10, REGULAR 1 in 5, WILD 2 in 5); otherwise off
		prm->setValueNotifyingHost(U(0.0f, 1.0f) < (style == 2 ? 0.1f : style == 1 ? 0.4f : 0.2f) ? 1.0f : 0.0f);
	if (auto *prm = m_params.getParameter("drivepost"))
		prm->setValueNotifyingHost(style != 2 && U(0.0f, 1.0f) < 0.2f ? 1.0f : 0.0f);
	{
		const int w2 = std::discrete_distribution<int>({7.0f, 1.0f, 1.0f})(rng);
		const int pos = style == 2 ? 0 : w2; // 0 OFF, 1 SOFT, 2 HARD
		if (auto *on = m_params.getParameter("subsync")) on->setValueNotifyingHost(pos > 0 ? 1.0f : 0.0f);
		if (auto *soft = m_params.getParameter("softsync")) soft->setValueNotifyingHost(pos == 1 ? 1.0f : 0.0f);
	}
	if (wavetable() != nullptr) // a loaded table: wander through its frames (the USER WAVE switch itself is left as it is)
		set("wavepos", K(0.0f, 1.0f));
	// FILTER ENVELOPE: mostly NORMAL. INVERTED (the envelope pulls the cut-off down) comes up now and then in REGULAR and often in WILD,
	// never in SAFE; with it the cut-off is kept high and the envelope depth moderate so the note is not shut off.
	if (pick("envinvert", style == 2 ? std::initializer_list<float>{1.0f, 0.0f} : style == 1 ? std::initializer_list<float>{1.0f, 1.0f} : std::initializer_list<float>{2.0f, 1.0f}) == 1) {
		if (auto *prm = m_params.getParameter("cutoff"))
			if (prm->getValue() < 0.55f)
				prm->setValueNotifyingHost(U(0.55f, 0.95f));
		if (auto *prm = m_params.getParameter("envmod"))
			if (prm->getValue() > 0.6f)
				prm->setValueNotifyingHost(U(0.15f, 0.6f));
	}
	return style == 1 ? "WILD PATCH" : style == 2 ? "SAFE PATCH" : "PATCH RANDOMIZED";
}

juce::String TB303Processor::exportPatternMidi(const juce::File &file, juce::String &info)
{
	int sec = m_selSection, pat = m_selPattern;
	if (const int fw = m_fwSelected.load(); fw >= 0) {
		sec = (fw >> 3) & 1;
		pat = fw & 7;
	}
	const int group = juce::jlimit(0, 3, int(m_track->load()) / 2);
	uint8_t nib[32];
	m_machine.getPatternNibbles(group, sec, pat, nib);
	struct Note { int start, len, key, velocity; bool slide; };
	std::vector<Note> notes;
	int steps = 16;
	for (int i = 0; i < 16; ++i)
		if (nib[i] == 0xe) {
			steps = i;
			break;
		}
	for (int i = 0; i < steps; ++i) {
		const int p = nib[i];
		if (p > 12) // F is a rest (D marks triplet mode in step 15: its time base is not exported)
			continue;
		const int flags = nib[16 + i];
		const bool prevSlide = !notes.empty() && notes.back().start + notes.back().len == i && notes.back().slide;
		if (prevSlide && notes.back().key == p + 36 + ((flags & 2) ? 12 : 0) - ((flags & 1) ? 12 : 0)) { // a tie: the same note goes on
			notes.back().len += 1;
			notes.back().slide = (flags & 8) != 0;
			continue;
		}
		notes.push_back({i, 1, 36 + p + ((flags & 2) ? 12 : 0) - ((flags & 1) ? 12 : 0), (flags & 4) ? 127 : 90, (flags & 8) != 0});
	}
	if (notes.empty() || steps == 0)
		return "THIS PATTERN IS EMPTY";
	constexpr int kPpq = 480, kStep = kPpq / 4; // a step is a sixteenth
	juce::MidiMessageSequence seq;
	const double bpm = juce::jlimit(20.0, 300.0, snapshot().bpm);
	seq.addEvent(juce::MidiMessage::tempoMetaEvent(int(60000000.0 / bpm)), 0);
	seq.addEvent(juce::MidiMessage::timeSignatureMetaEvent(4, 4), 0);
	seq.addEvent(juce::MidiMessage::textMetaEvent(3, "DNA-303 " + slotName({group, sec, pat})), 0);
	for (size_t n = 0; n < notes.size(); ++n) {
		const auto &nt = notes[n];
		const int on = nt.start * kStep;
		int off = (nt.start + nt.len) * kStep;
		if (nt.slide && n + 1 < notes.size() && notes[n + 1].start == nt.start + nt.len)
			off += kStep / 8; // SLIDE: the note runs on past the next one's start, so a synth glides (legato)
		else
			off -= kStep * 2 / 5; // a normal note: gate closes before the next step
		seq.addEvent(juce::MidiMessage::noteOn(1, nt.key, uint8_t(nt.velocity)), on);
		seq.addEvent(juce::MidiMessage::noteOff(1, nt.key), off);
	}
	seq.addEvent(juce::MidiMessage::endOfTrack(), steps * kStep);
	seq.updateMatchedPairs();
	juce::MidiFile mf;
	mf.setTicksPerQuarterNote(kPpq);
	mf.addTrack(seq);
	file.deleteFile();
	juce::FileOutputStream out(file);
	if (!out.openedOk() || !mf.writeTo(out))
		return "CAN'T WRITE THE FILE";
	info = juce::String(int(notes.size())) + " NOTES, PATTERN " + slotName({group, sec, pat});
	return {};
}

juce::String TB303Processor::undoRandom()
{
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	if (!m_haveUndo)
		return "NOTHING TO UNDO";
	m_queue.push_back({-3, true});
	return "UNDO  PATTERN " + slotName(m_undoSlot) + " PUT BACK";
}

// Audio thread, m_queueLock held.
void TB303Processor::applyRandom()
{
	{
		const auto sp = m_machine.selectedSectionPattern();
		m_randomSlot[1] = sp[0];
		m_randomSlot[2] = sp[1];
	}
	m_machine.getPatternNibbles(m_randomSlot[0], m_randomSlot[1], m_randomSlot[2], m_undoNibbles.data());
	m_undoSlot = m_randomSlot;
	m_haveUndo = true;
	m_machine.writePattern(m_randomSlot[0], m_randomSlot[1], m_randomSlot[2], m_randomSteps);
}

void TB303Processor::applyUndo()
{
	if (!m_haveUndo)
		return;
	m_machine.putPatternNibbles(m_undoSlot[0], m_undoSlot[1], m_undoSlot[2], m_undoNibbles.data());
	m_haveUndo = false;
}

void TB303Processor::toggleRun()
{
	const juce::SpinLock::ScopedLockType lock(m_queueLock);
	m_queue.push_back({-1, true});
}

void TB303Processor::writePattern(int group, int section, int pattern, const std::vector<tb303::Machine::Step> &steps)
{
	m_machine.writePattern(group, section, pattern, steps);
	m_machine.powerOn();
}

// POLY: deal a note to a voice. A held note of the same pitch retriggers its own voice; otherwise the
// voice that has been free longest, and with none free the oldest-started one is taken over.
void TB303Processor::polyNoteOn(int note, int velocity)
{
	int pick = -1;
	const int nv = polyVoiceCount();
	for (int i = 0; i < nv && pick < 0; ++i)
		if (m_slotNote[i] == note)
			pick = i;
	if (pick < 0) {
		for (int i = 0; i < nv; ++i)
			if (m_slotNote[i] < 0 && (pick < 0 || m_slotAge[i] < m_slotAge[pick]))
				pick = i;
	}
	if (pick < 0) {
		pick = 0;
		for (int i = 1; i < nv; ++i)
			if (m_slotAge[i] < m_slotAge[pick])
				pick = i;
	}
	if (m_polyMidi[pick].lines().gate) // still sounding (held, or on the pedal): it ends here, so the new note is struck, not slid to
		m_polyMidi[pick].drop();
	m_polyMidi[pick].noteOn(note, velocity);
	m_slotNote[pick] = note;
	m_slotCh[pick] = m_pendingCh;
	m_slotAge[pick] = ++m_polyClock;
}

// SEQ 2 NOTES: the second voice of a sequencer step lives in slot 1 to 3 (slot 0 is the main voice, which plays the sequencer).
void TB303Processor::seqSecondSet(int want)
{
	if (want == m_seqSecNote)
		return;
	if (m_seqSecNote >= 0) {
		polyNoteOff(m_seqSecNote);
		m_seqSecNote = -1;
	}
	if (want < 0)
		return;
	const int nv = polyVoiceCount();
	int pick = -1;
	for (int i = 1; i < nv; ++i)
		if (m_slotNote[i] < 0 && (pick < 0 || m_slotAge[i] < m_slotAge[pick]))
			pick = i;
	if (pick < 0)
		pick = 1;
	if (m_polyMidi[pick].lines().gate) // still sounding (held, or on the pedal): it ends here, so the new note is struck, not slid to
		m_polyMidi[pick].drop();
	m_polyMidi[pick].noteOn(want, 100);
	m_slotNote[pick] = want;
	m_slotCh[pick] = m_pendingCh;
	m_slotAge[pick] = ++m_polyClock;
	m_seqSecNote = want;
}

void TB303Processor::polyNoteOff(int note)
{
	for (int i = 0; i < 4; ++i)
		if (m_slotNote[i] == note) {
			m_polyMidi[i].noteOff(note);
			m_slotNote[i] = -1;
			m_slotAge[i] = ++m_polyClock; // free since now: the longest-free voice is dealt first
			return;
		}
}

// DRONE's memory of the extra voices' last notes, from voice `from` on: dropped when those voices go out of use.
void TB303Processor::forgetExtraDrone(int from)
{
	for (int k = std::max(0, from); k < 3; ++k)
		m_extraDroneValid[k] = false;
}

void TB303Processor::polyAllOff()
{
	m_seqSecNote = -1;
	for (int i = 0; i < 4; ++i) {
		m_polyMidi[i].allNotesOff();
		m_slotNote[i] = -1;
	}
}

// The three extra voices take their lines from their own drivers.
void TB303Processor::updateExtras()
{
	for (size_t k = 0; k < 3; ++k) {
		auto &d = m_polyMidi[k + 1];
		auto &ex = m_extra[k];
		auto lines = d.lines();
		if (lines.gate) {
			m_extraDroneNote[k] = lines.note;
			m_extraDroneValid[k] = true;
		}
		if (m_droneOn && !lines.gate && m_extraDroneValid[k]) { // DRONE: this voice holds its last note
			lines.gate = true;
			lines.note = m_extraDroneNote[k];
			lines.accent = lines.slide = false;
		}
		ex.voice.setLines(lines, d.triggers(), d.velocity(), true);
		ex.gate = lines.gate;
		if (lines.gate) {
			ex.asleep = false;
			ex.quiet = 0;
		}
	}
}

// Each voice's controls: this block's, plus what the pitch wheel / the note's own MPE channel says.
void TB303Processor::applyMpe()
{
	// (a voice keeps its last note's micro tuning while it rings out, so letting go of a key never bends it)
	const bool mpe = mpeOn();
	auto make = [&](int channel, int note) {
		auto c = m_blockControls;
		float bend = m_masterBend + (m_seqPlaying ? m_xposeSemis : 0.0f), slide = 0.0f, press = 0.0f; // + the pattern's transposition from MIDI
		if (note >= 0)
			bend += tuningCents(note) * 0.01f; // micro tuning: each note's own offset (MPE bends and the wheel add on top)
		if (mpe && channel >= 2 && channel <= 16) {
			bend += m_chBend[channel];
			slide = m_chSlide[channel];
			press = m_chPress[channel];
		}
		c.pitchBend = bend;
		c.mpeCutoff = double(slide) * 0.35;
		c.mpeEnvMod = double(press) * 0.35;
		return c;
	};
	int ch0 = m_monoCh;
	if (m_polyOn) {
		ch0 = m_slotCh[0];
	} else {
		const auto &l = m_midi.lines();
		if (l.gate && l.note >= 0 && l.note < 128)
			m_monoCh = ch0 = m_noteCh[l.note];
	}
	m_voice.setControls(make(ch0, m_voiceNote));
	for (size_t k = 0; k < 3; ++k)
		m_extra[k].voice.setControls(make(m_polyOn ? m_slotCh[k + 1] : 0, m_polyOn ? m_polyMidi[k + 1].lines().note : -1));
}

void TB303Processor::arpNoteOn(int n)
{
	if (m_polyOn)
		polyNoteOn(n, 100);
	else
		m_midi.noteOn(n, 100);
}

void TB303Processor::arpNoteOff(int n)
{
	if (m_polyOn)
		polyNoteOff(n);
	else
		m_midi.noteOff(n);
}

void TB303Processor::arpStop()
{
	if (m_arpSounding >= 0)
		arpNoteOff(m_arpSounding);
	if (m_arpSounding2 >= 0)
		arpNoteOff(m_arpSounding2);
	m_arpSounding = m_arpSounding2 = -1;
	m_arpPos = -1;
	m_arpDir = 1;
}

// The run of notes: the held keys (sorted, except AS PLAYED), over 1 to 3 octaves.
void TB303Processor::arpStep()
{
	const int mode = arpMode();
	if (m_arpCount == 0)
		return;
	int keys[16], n = m_arpCount;
	for (int i = 0; i < n; ++i)
		keys[i] = m_arpHeld[i];
	if (mode != 5)
		std::sort(keys, keys + n);
	const int octs = mode == 6 || mode == 8 ? 2 : mode == 7 || mode == 9 ? 3 : 1; // RANDOM +1 / +2: random over two or three octaves
	int run[48], total = 0;
	for (int o = 0; o < octs; ++o)
		for (int i = 0; i < n; ++i)
			if (keys[i] + 12 * o < 128)
				run[total++] = keys[i] + 12 * o;
	if (total == 0)
		return;
	int pos = m_arpPos;
	if (mode == 10) { // PENDULUM: back and forth, each end note played twice (1 2 3 3 2 1 1 2 ...)
		if (pos < 0 || pos >= total) { pos = 0; m_arpDir = 1; }
		else {
			pos += m_arpDir;
			if (pos >= total) { pos = total - 1; m_arpDir = -1; }
			else if (pos < 0) { pos = 0; m_arpDir = 1; }
		}
	} else if (mode == 4 || mode == 8 || mode == 9) {
		m_arpRng = m_arpRng * 1664525u + 1013904223u;
		pos = int((m_arpRng >> 8) % uint32_t(total));
	} else if (mode == 2) {
		pos = pos <= 0 ? total - 1 : pos - 1;
	} else if (mode == 3) {
		if (total == 1) {
			pos = 0;
		} else {
			if (pos < 0) { pos = 0; m_arpDir = 1; }
			else {
				pos += m_arpDir;
				if (pos >= total) { pos = total - 2; m_arpDir = -1; }
				else if (pos < 0) { pos = 1; m_arpDir = 1; }
			}
		}
	} else {
		pos = pos + 1 >= total ? 0 : pos + 1;
	}
	m_arpPos = pos;
	if (m_arpSounding >= 0)
		arpNoteOff(m_arpSounding);
	if (m_arpSounding2 >= 0)
		arpNoteOff(m_arpSounding2);
	m_arpSounding2 = -1;
	m_arpSounding = run[pos];
	arpNoteOn(m_arpSounding);
	// 2 NOTES: only the last step of each run through the arpeggio gets its second note (the next note of the run, or a fifth above
	// with one key held), so the cycle ends on a chord
	if (total != m_arpRunTotal) { m_arpRunTotal = total; m_arpRunStep = 0; }
	const bool lastOfRun = (m_arpRunStep % total) == total - 1;
	++m_arpRunStep;
	if (m_polyOn && m_arpTwo != nullptr && m_arpTwo->load() > 0.5f && lastOfRun) {
		const int other = total > 1 ? run[(pos + 1) % total] : run[pos] + 7;
		if (other != m_arpSounding && other >= 0 && other < 128) {
			m_arpSounding2 = other;
			arpNoteOn(other);
		}
	}
}

void TB303Processor::xposePush(int note)
{
	if (m_xposeNote[note])
		xposeRemove(note);
	if (m_xposeCount < 32)
		m_xposeStack[m_xposeCount++] = note;
	m_xposeNote[note] = true;
	m_xposeSemis = float(note - 60); // middle C = as written
}

void TB303Processor::xposeRemove(int note)
{
	m_xposeNote[note] = false;
	int j = 0;
	for (int i = 0; i < m_xposeCount; ++i)
		if (m_xposeStack[i] != note)
			m_xposeStack[j++] = m_xposeStack[i];
	m_xposeCount = j;
	m_xposeSemis = m_xposeCount > 0 ? float(m_xposeStack[m_xposeCount - 1] - 60) : 0.0f;
}

float TB303Processor::tuningCents(int note) const
{
	if (note < 0 || note > 127)
		return 0.0f;
	if (m_mtsOn.load(std::memory_order_relaxed))
		return m_mtsTune[note].load(std::memory_order_relaxed);
	const int t = m_microTune ? juce::roundToInt(m_microTune->load()) : 0;
	if (t == tb303::tuningCount())
		return m_fileLoaded.load(std::memory_order_relaxed) ? m_fileTune[note].load(std::memory_order_relaxed) : 0.0f;
	if (t <= 0 || t >= tb303::tuningCount())
		return 0.0f;
	return tb303::tunings()[size_t(t)].cents[note % 12];
}

juce::String TB303Processor::tuningFileName() const
{
	const juce::SpinLock::ScopedLockType l(m_tuneNameLock);
	return m_tuneName;
}

juce::String TB303Processor::tuningName() const
{
	if (m_mtsOn.load())
		return "FROM THE DAW";
	const int t = m_microTune ? juce::roundToInt(m_microTune->load()) : 0;
	if (t == tb303::tuningCount()) {
		const juce::SpinLock::ScopedLockType l(m_tuneNameLock);
		return m_fileLoaded.load() ? m_tuneName : juce::String("NO FILE LOADED");
	}
	return t >= 0 && t < tb303::tuningCount() ? juce::String(tb303::tunings()[size_t(t)].name) : juce::String();
}

juce::String TB303Processor::loadTuningFile(const juce::File &f)
{
	if (!f.existsAsFile() || f.getSize() > 1000000)
		return "That file could not be read.";
	const bool scl = f.hasFileExtension("scl");
	if (!scl && !f.hasFileExtension("tun"))
		return "Choose a .tun or .scl file.";
	std::array<float, 128> t{};
	std::string name = f.getFileNameWithoutExtension().toStdString();
	if (!tb303::parseTuningText(f.loadFileAsString().toStdString(), scl, t, name))
		return "That tuning file was not understood.";
	for (int i = 0; i < 128; ++i)
		m_fileTune[i].store(t[size_t(i)]);
	{
		const juce::SpinLock::ScopedLockType l(m_tuneNameLock);
		m_tuneName = juce::String(name).toUpperCase().substring(0, 40);
		if (m_tuneName.isEmpty())
			m_tuneName = f.getFileNameWithoutExtension().toUpperCase();
	}
	m_fileLoaded.store(true);
	m_mtsOn.store(false);
	if (auto *p = m_params.getParameter("microtune"))
		p->setValueNotifyingHost(1.0f); // FILE is the last choice
	return {};
}

// MIDI Tuning Standard from the DAW: single-note changes (real time), a bulk dump, and the 1- and 2-byte octave tunings.
void TB303Processor::handleSysEx(const juce::MidiMessage &m)
{
	const auto *d = m.getSysExData();
	const int n = m.getSysExDataSize();
	if (n < 4 || d[2] != 8)
		return;
	const bool rt = d[0] == 0x7F, nrt = d[0] == 0x7E;
	if (!rt && !nrt)
		return;
	const int sub = d[3];
	auto setNote = [&](int key, int xx, int yy, int zz) {
		if (key < 0 || key > 127 || (xx == 0x7F && yy == 0x7F && zz == 0x7F))
			return;
		const float semis = float(xx) + float((yy << 7) | zz) / 16384.0f;
		m_mtsTune[key].store((semis - float(key)) * 100.0f);
	};
	auto start = [&] {
		if (!m_mtsOn.load())
			for (int i = 0; i < 128; ++i)
				m_mtsTune[i].store(0.0f);
		m_mtsOn.store(true);
	};
	if (rt && (sub == 2 || sub == 7)) { // single note tuning change (7 has a bank byte)
		const int base = sub == 2 ? 6 : 7; // 4: tuning program, (bank), count
		const int cnt = n > base - 1 ? d[base - 1] : 0;
		start();
		for (int i = 0; i < cnt; ++i) {
			const int o = base + i * 4;
			if (o + 3 >= n) break;
			setNote(d[o], d[o + 1], d[o + 2], d[o + 3]);
		}
	} else if (nrt && sub == 1 && n >= 4 + 1 + 16 + 128 * 3) { // bulk dump reply
		start();
		const int o = 4 + 1 + 16;
		for (int k = 0; k < 128; ++k)
			setNote(k, d[o + k * 3], d[o + k * 3 + 1], d[o + k * 3 + 2]);
	} else if (rt && (sub == 8 || sub == 9) && n >= 7 + (sub == 8 ? 12 : 24)) { // octave tuning, the same for every octave
		start();
		for (int k = 0; k < 128; ++k) {
			const int pc = k % 12;
			const float c = sub == 8 ? float(d[7 + pc] - 64) : float(((d[7 + pc * 2] << 7) | d[8 + pc * 2]) - 8192) * (100.0f / 8192.0f);
			m_mtsTune[k].store(c);
		}
	}
}

void TB303Processor::handleMidi(const juce::MidiMessage &m)
{
	const int ch = m.getChannel(); // 1..16
	if (m.isSysEx()) {
		handleSysEx(m);
		return;
	}
	if (m.isNoteOn() && m_seqPlaying && m_romOk && !m_polyOn && m.getNoteNumber() >= 0 && m.getNoteNumber() < 128) {
		xposePush(m.getNoteNumber()); // the pattern plays from this key as its root; the key itself is not played
	} else if (m.isNoteOff() && m.getNoteNumber() >= 0 && m.getNoteNumber() < 128 && m_xposeNote[m.getNoteNumber()]) {
		xposeRemove(m.getNoteNumber()); // released: back to the pattern as written (or to the key still held)
	} else if (arpMode() > 0 && m.isNoteOn() && m.getNoteNumber() >= 0 && m.getNoteNumber() < 128) {
		m_noteCh[m.getNoteNumber()] = ch;
		const bool latch = m_arpLatch != nullptr && m_arpLatch->load() > 0.5f;
		if (latch && m_arpDown <= 0) { // LATCH: a new chord (all keys were up) replaces the held one
			m_arpCount = 0;
			arpStop();
		}
		++m_arpDown;
		const int nn = m.getNoteNumber();
		for (int i = 0; i < m_arpCount; ++i)
			if (m_arpHeld[i] == nn) { // pressed again: move it to the end
				for (int j = i; j + 1 < m_arpCount; ++j) m_arpHeld[j] = m_arpHeld[j + 1];
				--m_arpCount;
				break;
			}
		if (m_arpCount < 16)
			m_arpHeld[m_arpCount++] = nn;
		if (m_arpCount == 1) { m_arpPos = -1; m_arpDir = 1; m_arpPhase = 1.0; } // the first key starts the run at once
	} else if (arpMode() > 0 && m.isNoteOff()) {
		m_arpDown = std::max(0, m_arpDown - 1);
		if (m_arpLatch != nullptr && m_arpLatch->load() > 0.5f)
			return; // LATCH: the notes go on after the keys are let go
		const int nn = m.getNoteNumber();
		for (int i = 0; i < m_arpCount; ++i)
			if (m_arpHeld[i] == nn) {
				for (int j = i; j + 1 < m_arpCount; ++j) m_arpHeld[j] = m_arpHeld[j + 1];
				--m_arpCount;
				break;
			}
		if (m_arpCount == 0)
			arpStop();
	} else if (m.isNoteOn()) {
		m_pendingCh = ch;
		if (m.getNoteNumber() >= 0 && m.getNoteNumber() < 128)
			m_noteCh[m.getNoteNumber()] = ch;
		if (m_polyOn)
			polyNoteOn(m.getNoteNumber(), m.getVelocity());
		else
			m_midi.noteOn(m.getNoteNumber(), m.getVelocity());
	} else if (m.isNoteOff()) {
		if (m_polyOn)
			polyNoteOff(m.getNoteNumber());
		else
			m_midi.noteOff(m.getNoteNumber());
	} else if (m.isAllNotesOff() || m.isAllSoundOff()) {
		while (m_xposeCount > 0)
			xposeRemove(m_xposeStack[m_xposeCount - 1]);
		m_arpCount = m_arpDown = 0; // the arp stops too
		arpStop();
		if (m_polyOn)
			polyAllOff();
		else
			m_midi.allNotesOff();
	} else if (m.isSustainPedalOn() || m.isSustainPedalOff()) {
		if (m_polyOn)
			for (auto &d : m_polyMidi)
				d.setSustain(m.isSustainPedalOn());
		else
			m_midi.setSustain(m.isSustainPedalOn());
	} else if (m.isPitchWheel()) {
		const float units = float(m.getPitchWheelValue() - 8192) / 8192.0f;
		if (mpeOn() && ch >= 2)
			m_chBend[ch] = units * 48.0f; // a member channel: +-48 semitones, the MPE default
		else
			m_masterBend = units * 2.0f;   // the master channel (or MPE off): the usual +-2
	} else if (m.isChannelPressure()) {
		if (mpeOn() && ch >= 2)
			m_chPress[ch] = float(m.getChannelPressureValue()) / 127.0f;
	} else if (m.isController() && mpeOn() && ch >= 2 && m.getControllerNumber() == 74) {
		m_chSlide[ch] = juce::jlimit(-1.0f, 1.0f, float(m.getControllerValue() - 64) / 63.0f); // MPE slide
	} else if (m.isController()) {
		// Roland's TB-03 / TB-303 software control map.
		const char *id = nullptr;
		switch (m.getControllerNumber()) {
		case 74: id = "cutoff"; break;
		case 71: id = "resonance"; break;
		case 12: id = "envmod"; break;
		case 75: id = "decay"; break;
		case 13: id = "decay"; break; // TB-3 map
		case 16: id = "accent"; break;
		case 104: id = "tuning"; break;
		case 11: id = "volume"; break;
		default: break;
		}
		if (id != nullptr)
			if (auto *p = m_params.getParameter(id))
				p->setValueNotifyingHost(float(m.getControllerValue()) / 127.0f);
	}
}

int TB303Processor::scopeSnapshot(float *out, int n) const
{
	n = juce::jlimit(0, int(kOscSize) / 2, n);
	const uint32_t w = m_oscWrite.load(std::memory_order_acquire);
	for (int i = 0; i < n; ++i)
		out[i] = m_oscRing[(w - uint32_t(n) + uint32_t(i)) & (kOscSize - 1)].load(std::memory_order_relaxed);
	return n;
}

void TB303Processor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	processBlockInner(buffer, midi);
	if (m_declickOn != nullptr && m_declickOn->load() > 0.5f) { // DECLICK (a patch setting): heals steps in the synth's waveform
		// A click is a jump far larger than anything the waveform did in the last ~20 ms (a saw's or square's own edges repeat every
		// cycle, so they set the level and are left alone). At such a jump the output is held continuous with where it was heading,
		// and the difference fades away over about 1.5 ms: the step becomes a quick smooth glide, the sound between clicks untouched.
		const int nn = buffer.getNumSamples();
		const double srr = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;
		const float heal = float(std::exp(-1.0 / (0.0015 * srr))), forget = float(std::exp(-1.0 / (0.02 * srr)));
		for (int ch = 0; ch < std::min(2, buffer.getNumChannels()); ++ch) {
			auto &s = m_declick[size_t(ch)];
			float *x = buffer.getWritePointer(ch);
			for (int i = 0; i < nn; ++i) {
				const float in = x[i];
				const float predicted = 2.0f * s.y1 - s.y2;  // where the waveform was heading
				const float jump = std::abs(in + s.off - predicted);
				s.peak = std::max(jump, s.peak * forget);       // the largest change of the last ~20 ms
				if (jump > 4.0f * s.ref && jump > 0.02f)        // far beyond anything recent: a click
					s.off = predicted - in;                      // continue smoothly from where it was
				s.ref = std::max(s.ref * forget, std::min(jump, s.peak)); // the recent level, set after the test so a click can't hide itself
				const float out = in + s.off;
				s.off *= heal;
				s.y2 = s.y1;
				s.y1 = out;
				x[i] = out;
			}
		}
	}
	{ // the POLY switch's fade, on the synth only (the echoes and the reverb ring on through it)
		const int nn = buffer.getNumSamples();
		const double srr = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;
		const float step = float(1.0 / (0.005 * srr));
		const float goal = m_polyFadeOut ? 0.0f : 1.0f;
		if (m_polyFade != goal || goal < 1.0f)
			for (int i = 0; i < nn; ++i) {
				m_polyFade = goal > m_polyFade ? std::min(goal, m_polyFade + step) : std::max(goal, m_polyFade - step);
				const float g = m_polyFade * m_polyFade * (3.0f - 2.0f * m_polyFade); // an S-curve: no corner at either end
				for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
					buffer.getWritePointer(ch)[i] *= g;
			}
	}
	// The footer scope keeps every few samples of what went out, mono.
	const int n = buffer.getNumSamples();
	if (n <= 0 || buffer.getNumChannels() < 1)
		return;
	// DELAY: a stereo ping-pong echo, voiced after the Korg monotron DELAY's PT2399 echo chip. The sound goes into the left line; each
	// echo is darkened, gently saturated and goes round to the other side. Like the chip's, the repeats grow grainier the higher
	// FEEDBACK is set (a smooth, rounded loss of resolution, not a hard bit-crush, so nothing aliases) and darker the longer the time
	// (the chip's clock slows down). MIX at zero bypasses it.
	{
		juce::ScopedNoDenormals noDenormals; // the fading echoes would otherwise slow the CPU as they die away
		const float mix = m_dlyMix->load();
		const int nCh = juce::jmin(2, buffer.getNumChannels());
		const int len = int(m_dlyBuf[0].size());
		if ((mix < 0.002f && m_dlyMixSm < 0.002f) || len < 16) {
			if (m_dlyActive) {
				for (auto &b : m_dlyBuf)
					std::fill(b.begin(), b.end(), 0.0f);
				m_dlyLp[0] = m_dlyLp[1] = 0.0f;
				m_dlyMixSm = 0.0f;
				m_dlyActive = false;
			}
		} else {
			m_dlyActive = true;
			const double sr = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;
			const double knobT = double(m_dlyTime->load());
			const double bpmNow = juce::jlimit(30.0, 300.0, double(m_lfoBpm));
			const double target = m_dlySync->load() > 0.5f
			                          ? juce::jlimit(0.03, 2.0, delayDivBeatsSec(knobT, bpmNow))   // synced: a note value of the tempo
			                          : 0.04 * std::pow(25.0, knobT); // free: 40 ms to 1 s
			// FEEDBACK: up to 0.92 over most of the knob; the last fifth climbs to just past unity, where the tanh in the loop holds the
			// echoes at a low, steady howl instead of letting them build up and overload
			const float fbK = m_dlyFeedback->load();
			const float fbTarget = fbK < 0.8f ? 0.92f * fbK : 0.736f + (fbK - 0.8f) * 1.42f; // 0.736 at 0.8, 1.02 at the top
			const float smK = float(1.0 - std::exp(-1.0 / (0.005 * sr))); // MIX and FEEDBACK glide over 5 ms: no zipper noise
			// darker past 0.3 s, as the chip's slower clock gives (down to 1.8 kHz at two seconds)
			const double fcNow = juce::jlimit(1800.0, 3500.0, 3500.0 * std::pow(0.3 / juce::jmax(0.05, m_dlyTimeSm), 0.4));
			const float lpK = float(1.0 - std::exp(-6.2831853 * fcNow / sr));
			// GRIT: the resolution the echoes are kept at, from 15 bits at FEEDBACK zero to about 9 at the top (gentle, not prominent)
			const float fbKnob = m_dlyFeedback->load();
			const float step = 2.0f * std::exp2(-(15.0f - 6.0f * fbKnob * std::sqrt(fbKnob)));
			auto grit = [step](float x) { // a staircase with rounded corners (s 0.9): smooth, so no aliasing edges
				return x - 0.9f * step * 0.15915494f * std::sin(6.2831853f * x / step);
			};
			float *l = buffer.getWritePointer(0);
			float *r = nCh > 1 ? buffer.getWritePointer(1) : nullptr;
			// INTENSITY: the send into the echo, from a quarter (faint, clean) through 1 at the middle (as before) to 3 (loud repeats that the
			// loop's tanh saturates like hot tape; the echoes' level is held back so it never overloads)
			const float intensity = m_dlyIntensity != nullptr ? m_dlyIntensity->load() : 0.5f;
			const float drive = intensity < 0.5f ? 0.25f + 1.5f * intensity : 1.0f + 4.0f * (intensity - 0.5f);
			// the echoes' level comes back down as the drive goes up: more saturation and grit, not more volume (never overloads)
			const float makeup = drive > 1.0f ? 1.0f / drive : 1.0f;
			// DELAY TIME MOD: LFO 1 or LFO 2 (by its own DEPTH knob) sweeps the echo time up and down, up to an octave each way. The LFO's value is
			// taken once a block and glided across it.
			const int dlyLfo = m_dlyLfo != nullptr ? juce::roundToInt(m_dlyLfo->load()) : 0;
			const double lfoDepthNow = dlyLfo == 1 ? double(m_lfoDepth->load()) : dlyLfo == 2 ? double(m_lfo2Depth->load()) : 0.0;
			const double lfoEnd = dlyLfo > 0 ? double(m_voice.lfoOut(dlyLfo - 1)) : 0.0;
			const double lfoStart = m_dlyLfoPrev;
			m_dlyLfoPrev = lfoEnd;
			const double maxT = 0.95 * double(len) / sr;
			for (int i = 0; i < n; ++i) {
				{ // glide to a new time like tape: smooth, and never faster than 0.25 s per second (the echoes bend at most about four
				  // semitones while the time moves), so turning or jumping TIME never zips or clicks
					const double maxStep = 0.25 / sr;
					m_dlyTimeSm += juce::jlimit(-maxStep, maxStep, (target - m_dlyTimeSm) * 0.0008);
				}
				double timeNow = m_dlyTimeSm;
				if (lfoDepthNow > 0.0) {
					const double lv = lfoStart + (lfoEnd - lfoStart) * (double(i + 1) / double(n));
					timeNow = std::min(maxT, m_dlyTimeSm * std::exp2(lv * lfoDepthNow));
				}
				m_dlyMixSm += smK * (mix - m_dlyMixSm);
				m_dlyFbSm += smK * (fbTarget - m_dlyFbSm);
				const float fb = m_dlyFbSm;
				double rp = double(m_dlyPos) - timeNow * sr;
				while (rp < 0.0)
					rp += len;
				const int i0 = int(rp) % len, i1 = (i0 + 1) % len;
				const float fr = float(rp - std::floor(rp));
				const float yl = m_dlyBuf[0][size_t(i0)] + fr * (m_dlyBuf[0][size_t(i1)] - m_dlyBuf[0][size_t(i0)]);
				const float yr = m_dlyBuf[1][size_t(i0)] + fr * (m_dlyBuf[1][size_t(i1)] - m_dlyBuf[1][size_t(i0)]);
				m_dlyLp[0] += lpK * (yl - m_dlyLp[0]);
				m_dlyLp[1] += lpK * (yr - m_dlyLp[1]);
				const float in = drive * (r != nullptr ? 0.5f * (l[i] + r[i]) : l[i]);
				if (r != nullptr) { // ping-pong: left feeds right, right feeds back to left
					m_dlyBuf[0][size_t(m_dlyPos)] = in + grit(fb * std::tanh(m_dlyLp[1]));
					m_dlyBuf[1][size_t(m_dlyPos)] = grit(fb * std::tanh(m_dlyLp[0]));
				} else {
					m_dlyBuf[0][size_t(m_dlyPos)] = in + grit(fb * std::tanh(m_dlyLp[0]));
				}
				l[i] += m_dlyMixSm * makeup * yl;
				if (r != nullptr)
					r[i] += m_dlyMixSm * makeup * yr;
				if (++m_dlyPos >= len)
					m_dlyPos = 0;
			}
		}
	}
	// REVERB: SPRING, PLATE or HALL, after the echo. Off, nothing runs and the sound is untouched.
	m_reverb.setType(m_reverbSel != nullptr ? juce::roundToInt(m_reverbSel->load()) : 0);
	m_reverb.setMix(m_reverbMix != nullptr ? m_reverbMix->load() : 0.5f);
	if (m_reverb.active() && buffer.getNumChannels() >= 1) {
		juce::ScopedNoDenormals noDenormals;
		m_reverb.process(buffer.getWritePointer(0), buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr, n);
	}
	// Output safety: a soft clipper. Anything below 0.89 (-1 dBFS) passes through untouched; above it the peaks are rounded off
	// smoothly (the slope is 1 at the knee and falls away) and can never reach 1.0, so a hot patch saturates instead of hard-clipping.
	for (int ch = 0; ch < buffer.getNumChannels(); ++ch) {
		float *x = buffer.getWritePointer(ch);
		for (int i = 0; i < n; ++i) {
			const float a = std::abs(x[i]);
			if (a > 0.89f)
				x[i] = std::copysign(0.89f + 0.11f * std::tanh((a - 0.89f) * (1.0f / 0.11f)), x[i]);
		}
	}
	{ // the level meter beside the badge: each channel's peak since the editor last looked, and its RMS over ~300 ms
		const int chans = juce::jmin(2, buffer.getNumChannels());
		const double k = 1.0 - std::exp(-double(n) / (0.3 * juce::jmax(1.0, getSampleRate())));
		for (int ch = 0; ch < 2; ++ch) {
			const float *x = buffer.getReadPointer(juce::jmin(ch, chans - 1));
			float pk = 0.0f; double sq = 0.0;
			for (int i = 0; i < n; ++i) { const float a = std::abs(x[i]); pk = juce::jmax(pk, a); sq += double(x[i]) * x[i]; }
			m_meterMs[ch] += (sq / juce::jmax(1, n) - m_meterMs[ch]) * k;
			m_meterRms[ch].store(float(std::sqrt(m_meterMs[ch])), std::memory_order_relaxed);
			float old = m_meterPeak[ch].load(std::memory_order_relaxed);
			while (pk > old && !m_meterPeak[ch].compare_exchange_weak(old, pk, std::memory_order_relaxed)) {}
		}
	}
	const float *d = buffer.getReadPointer(0);
	uint32_t w = m_oscWrite.load(std::memory_order_relaxed);
	for (int i = 0; i < n; ++i)
		if (++m_oscCount >= m_oscStride) {
			m_oscCount = 0;
			m_oscRing[w & (kOscSize - 1)].store(d[i], std::memory_order_relaxed);
			++w;
		}
	m_oscWrite.store(w, std::memory_order_release);
}

void TB303Processor::processBlockInner(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
	// The plugin wrappers lock the processor they host: in the Lemus plugins that is the host
	// shell (host/LemusProcessor), which calls this directly. So this processor's own lock
	// (setStateInformation's board) is taken here.
	const juce::ScopedLock sl(getCallbackLock());
	juce::ScopedNoDenormals noDenormals;
	const int n = buffer.getNumSamples();
	// Sound quality: the voice's oversampling follows the plugin-wide setting (and, for BOUNCE,
	// whether the host is rendering offline).
	// SMOOTH: while a harsh source is running (the SID oscillator, hard sync, the FOLD distortion curve, the user wavetable) each voice renders
	// one step further up (never past 8x): fewer aliases, no loss of top end. Off, nothing changes.
	const bool harsh = harshSource();
	auto smoothStages = [harsh](int s) { return harsh ? std::min(3, s + 1) : s; };
	{ // a change of oversampling: one voice per block, each with a fade of a few milliseconds
		bool changed = false;
		auto apply = [&](tb303::Voice &v, int want, bool silent) {
			if (v.stages() == want || changed || v.switching())
				return;
			changed = true;
			v.setStages(want, !silent);
		};
		apply(m_voice, smoothStages(stagesFor(quality(), m_voice.baseStages(), isNonRealtime(), m_polyOn)), m_asleep);
		if (m_polyOn || !m_extra[0].asleep || !m_extra[1].asleep || !m_extra[2].asleep)
			for (auto &ex : m_extra)
				apply(ex.voice, smoothStages(stagesFor(quality(), ex.voice.baseStages(), isNonRealtime(), m_polyOn)), ex.asleep);
	}
	const int channels = buffer.getNumChannels();

	// LFO follows host tempo even while the unit is powered off.
	double lfoBpm = tempoBpm(m_tempo->load(), tb303::trims::tempoRScale(trims().tm1));
	if (auto *ph = getPlayHead()) {
		if (auto pos = ph->getPosition()) {
			if (auto b = pos->getBpm())
				lfoBpm = *b;
		}
	}
	m_lfoBpm = lfoBpm;
	if (calibrationChanged()) {
		applyCalibration();
		wake();
	}
	// The scope taps this block, if it is on, the unit is on and the block fits them.
	const bool scope = m_scopeOn.load() && m_volume->load() >= kPowerOnFrom && n <= int(m_tap[0].size());
	if (scope)
		wake();
	const auto controls = currentControls();
	const auto &was = m_lastControls;
	if (controls.tuning != was.tuning || controls.cutoff != was.cutoff || controls.resonance != was.resonance ||
        controls.envMod != was.envMod || controls.envRange != was.envRange || controls.slideTime != was.slideTime || controls.softAttack != was.softAttack ||
        controls.vcaRelease != was.vcaRelease || controls.decay != was.decay || controls.accentDecay != was.accentDecay || controls.filterFm != was.filterFm || controls.fmWaveMorph != was.fmWaveMorph ||controls.keyTrack != was.keyTrack ||controls.overdrive != was.overdrive || controls.mutate != was.mutate || controls.feedback != was.feedback ||
        controls.auxAttack != was.auxAttack || controls.auxDecay != was.auxDecay ||
        controls.auxFilter != was.auxFilter || controls.auxVca != was.auxVca || controls.pitchEnv != was.pitchEnv ||
        controls.auxVelocity != was.auxVelocity ||
        controls.velocityDepth != was.velocityDepth ||
        controls.velocityDestination != was.velocityDestination ||
        controls.accent != was.accent ||
        controls.volume != was.volume || controls.square != was.square ||
        controls.waveformMode != was.waveformMode || controls.subLevel != was.subLevel ||
        controls.subOctave != was.subOctave || controls.subFineTune != was.subFineTune ||
        controls.subWaveMorph != was.subWaveMorph ||
        controls.subSync != was.subSync || controls.softSync != was.softSync || controls.subPitchEnv != was.subPitchEnv || controls.userWave != was.userWave || controls.userPos != was.userPos || controls.userLevel != was.userLevel || controls.userTable != was.userTable ||
        controls.lfoRate != was.lfoRate ||
        controls.lfoWave != was.lfoWave ||
        controls.lfoDepth != was.lfoDepth ||
        controls.lfoMode != was.lfoMode ||
        controls.lfoDestination != was.lfoDestination ||
        controls.lfo2Rate != was.lfo2Rate || controls.lfo2Depth != was.lfo2Depth || controls.lfo2Destination != was.lfo2Destination || controls.lfo2Wave != was.lfo2Wave || controls.lfo2Mode != was.lfo2Mode ||
        controls.sweepSpeed != was.sweepSpeed ||
        controls.accentSweepMode != was.accentSweepMode ||
        controls.filterSlope != was.filterSlope ||
        controls.filterMode != was.filterMode || controls.driveShape != was.driveShape || controls.drivePost != was.drivePost || controls.envInvert != was.envInvert || controls.driveTight != was.driveTight || controls.unisonVoices != was.unisonVoices || controls.unisonSpread != was.unisonSpread ||
        controls.filterType != was.filterType ||
        controls.lite != was.lite || controls.controlDiv != was.controlDiv ||
        controls.vcaAttackDest != was.vcaAttackDest ||
        controls.vcaAttack != was.vcaAttack ||
        controls.vcfAttack != was.vcfAttack ||
        controls.extendedResonance != was.extendedResonance) {
		m_lastControls = controls;
		wake();
	}
	m_blockControls = controls;
	applyMpe(); // the controls into every voice (DRONE holds every POLY voice), with the pitch wheel and MPE offsets

	// POWER SW: off, the unit is dark and silent and takes no keys or notes; on again, the CPU
	// starts afresh, as at power-on (pattern RAM is battery backed).
	const bool power = controls.volume >= kPowerOnFrom;
	if (power != m_powered) {
		m_powered = power;
		if (power) {
			m_machine.powerOn();
		} else {
			m_internalRun = false;
			m_midi.allNotesOff();
			polyAllOff();
			updateExtras();
			m_midiActive = false;
			auto lines = m_machine.lines();
			lines.gate = lines.accent = lines.slide = false;
			m_voice.setLines(lines, m_machine.strobes());
			m_voiceGate = false;
			wake();
		}
	}
	if (!power) {
		// switched off: the notes held back are dropped, their controls still turn
		for (; m_heldCount > 0; --m_heldCount, m_heldFirst = (m_heldFirst + 1) % int(m_held.size())) {
			const auto &h = m_held[size_t(m_heldFirst)];
			const juce::MidiMessage m(h.data, int(h.size), 0.0);
			if (m.isController())
				handleMidi(m);
		}
		processPoweredOff(buffer, midi);
		m_samples += n;
		return;
	}

	// Panel events
	{
		const juce::SpinLock::ScopedLockType lock(m_queueLock);
		{
			const auto sp = m_machine.selectedSectionPattern();
			m_fwSelected.store(sp[0] * 8 + sp[1]);
		}
		for (const auto &e : m_queue) {
			if (e.key == -1)
				m_internalRun = !m_internalRun;
			else if (e.key == -2)
				applyRandom();
			else if (e.key == -3)
				applyUndo();
			else
				m_machine.setKey(tb303::Machine::Key(e.key), e.down);
		}
		m_queue.clear();
	}
	m_machine.setMode(tb303::Machine::Mode(juce::jlimit(0, 3, int(m_mode->load()))));
	m_machine.setTrack(juce::jlimit(0, 6, int(m_track->load())));

	// Transport: with SYNC on and the host playing, the host is the DIN sync source.
	bool hostPlaying = false;
	const double knobBpm = tempoBpm(m_tempo->load(), tb303::trims::tempoRScale(trims().tm1));
	double ppq = 0, bpm = knobBpm;
	double hostBpm = knobBpm;
	if (auto *ph = getPlayHead()) {
		if (auto pos = ph->getPosition()) {
			hostPlaying = pos->getIsPlaying();
			if (auto p = pos->getPpqPosition())
				ppq = *p;
			if (auto b = pos->getBpm()) {
				hostBpm = *b;
				if (m_sync->load() > 0.5f)
					bpm = *b;
			}
		}
	}
	m_lfoBpm = hostBpm;
	{ // pattern generator triggers from the host (rising edge)
		int req = 0;
		const bool primed = m_genPrimed.exchange(true);
		for (int i = 0; i < kGenParams; ++i) {
			const float v = m_genParam[i] ? m_genParam[i]->load() : 0.0f;
			if (!primed) {
				m_genPrev[i] = v;
				continue;
			}
			if (v > 0.5f && m_genPrev[i] <= 0.5f) {
				if ((i == 4 && m_selectFromPanel.exchange(false)) || (i == 3 && m_patchFromPanel.exchange(false))) { // the panel's own button: it does the work itself
				} else {
					req |= 1 << i;
					m_genFlash[size_t(i)].store(true);
				}
			}
			m_genPrev[i] = v;
		}
		if (req != 0) {
			m_genRequest.fetch_or(req);
			triggerAsyncUpdate();
		}
	}
	const bool synced = m_sync->load() > 0.5f && hostPlaying;
	// TIME DIV: the pattern generator runs at this multiple of the tempo (knob or host): half time, double
	// time and the in-between triplet and dotted feels. The LFOs keep the plain tempo.
	const double timeDiv = timeDivFactor();
	bpm *= timeDiv;
	ppq *= timeDiv;

	// Host DIN-SYNC: model the 303's RUN/clock input timing rather than deriving a raw
	// 50%-duty clock directly from PPQ. The firmware polls at TM2's interrupt period.
	const double perSample = bpm / 60.0 / m_rate; // quarter notes per sample
	const double irqSamples = tb303::trims::irqSeconds(trims().tm2) * m_rate;
	const int syncGap = int(std::ceil(kSyncGap * irqSamples));
	const auto syncRestart = [this, irqSamples] {
		m_syncRun = m_syncClock = m_syncLine = false;
		m_syncLineFor = 1 << 20;
		m_syncStopLeft = std::max(0, int(kSyncStop * irqSamples) - m_runLowSamples);
	};
	if (synced && !m_hostWasPlaying) {
		m_internalRun = false; // host takes over; internal RUN/STOP resumes when SYNC is released
		syncRestart();
	} else if (synced) {
		// A non-grid seek/loop jump is a stop followed by a fresh start. Whole-sixteenth
		// moves retain the clock phase by moving the next expected song-clock index.
		const double moved = ppq - m_syncExpected, in16ths = moved * 4.0;
		if (std::abs(moved) > 0.01) {
			if (std::abs(in16ths - std::round(in16ths)) > 0.02) {
				m_runLowSamples = 0;
				syncRestart();
			} else {
				m_syncNext += 6 * std::llround(in16ths);
			}
		}
	} else {
		m_syncRun = m_syncClock = m_syncLine = false;
		m_syncLineFor = 1 << 20;
	}
	m_syncExpected = ppq + n * perSample;
	m_hostWasPlaying = synced;
	const bool run = synced || m_internalRun;
	// With SYNC selected and the host stopped, DIN's master is idle: do not leak
	// the internal clock onto the DIN input unless the user has started internal RUN.
	const bool masterIdle = m_sync->load() > 0.5f && !hostPlaying && !m_internalRun;

	auto *out = buffer.getWritePointer(0);
	auto midiIt = midi.cbegin();
	int done = 0;
	bool linesDirty = std::exchange(m_linesStale, false); // a loaded board's lines to the voice
	if (polyVoiceCount() != m_polyVoices) { // the voice count changed: everything let go
		m_polyVoices = polyVoiceCount();
		forgetExtraDrone(m_polyVoices - 1);
		linesDirty = true;
		if (m_polyOn) // voices no longer in use let go of their notes (they ring out; nothing is cut)
			for (int i = m_polyVoices; i < 4; ++i)
				if (m_slotNote[i] >= 0) {
					m_polyMidi[i].noteOff(m_slotNote[i]);
					m_slotNote[i] = -1;
					m_slotAge[i] = ++m_polyClock;
				}
	}
	const bool polyWanted = m_poly->load() > 0.5f;
	// first fade the synth out and switch once it is silent; when nothing is sounding the switch is made at once (so notes that
	// arrive with the switch are not lost)
	m_polyFadeOut = polyWanted != m_polyOn && m_polyFade > 0.0f;
	if (m_polyFadeOut) { // notes that arrive while the synth fades out wait for the switch (one block) instead of being cut by it
		for (const auto ev : midi)
			m_polyPendingMidi.addEvent(ev.getMessage(), 0);
		midi.clear();
		midiIt = midi.cbegin();
	} else if (!m_polyPendingMidi.isEmpty()) {
		juce::MidiBuffer merged;
		for (const auto ev : m_polyPendingMidi)
			merged.addEvent(ev.getMessage(), 0);
		for (const auto ev : midi)
			merged.addEvent(ev.getMessage(), ev.samplePosition);
		m_polyPendingMidi.clear();
		midi.swapWith(merged);
		midiIt = midi.cbegin();
	}
	if (polyWanted != m_polyOn && !m_polyFadeOut) { // POLY switched: everything let go
		m_polyOn = !m_polyOn;
		m_arpSounding = m_arpSounding2 = -1; // (the arp's notes go with it; it starts again with the next key)
		m_arpCount = 0;
		m_arpDown = 0;
		m_midi.allNotesOff();
		polyAllOff();
		forgetExtraDrone(0);
		m_midiActive = false;
		linesDirty = true;
	}
	if ((m_drone->load() > 0.5f) != m_droneOn) { // DRONE switched
		m_droneOn = !m_droneOn;
		linesDirty = true;
	}
	for (int i = 0; i < n; ++i) {
		// MIDI at this sample, held back by the latency (the CPU's steps are as late, kLatencySeconds)
		while (midiIt != midi.cend() && (*midiIt).samplePosition <= i) {
			const auto m = (*midiIt).getMessage();
			if (m.getRawDataSize() <= 3 && m_heldCount < int(m_held.size())) {
				auto &h = m_held[size_t((m_heldFirst + m_heldCount++) % int(m_held.size()))];
				h.due = m_samples + i + m_latency;
				h.size = uint8_t(m.getRawDataSize());
				std::copy_n(m.getRawData(), h.size, h.data);
			} else {
				handleMidi(m);
				linesDirty = true;
			}
			++midiIt;
		}
		while (m_heldCount > 0 && m_held[size_t(m_heldFirst)].due <= m_samples + i) {
			const auto &h = m_held[size_t(m_heldFirst)];
			handleMidi(juce::MidiMessage(h.data, int(h.size), 0.0));
			m_heldFirst = (m_heldFirst + 1) % int(m_held.size());
			--m_heldCount;
			linesDirty = true;
		}
		// 24 ppqn clock, high for the first half of each period: the host's as DIN sync, or the
		// internal one, which runs while stopped too (the DIN jack only switches between them).
		const bool internalClock = m_clock.advance(1.0 / m_rate, knobBpm * timeDiv, m_internalRun);
		bool clock = internalClock && !masterIdle;
		if (synced) {
			const double at = ppq + i * perSample;
			const double phase = at * 24.0;
			const int64_t songClock = int64_t(std::floor(phase));
			const bool high = phase - std::floor(phase) < 0.5;
			if (m_syncStopLeft > 0) {
				--m_syncStopLeft;
			} else if (!m_syncRun) {
				m_syncRun = true;
				m_syncSinceRun = 0;
			}
			if (m_syncRun && !m_syncClock) {
				// Start on the first clock of this 16th, unless too late to be reliable.
				const int64_t first = int64_t(std::floor(at * 4.0)) * 6;
				if (m_syncSinceRun >= syncGap && songClock - first >= 0 && songClock - first < kSyncLate) {
					m_syncClock = true;
					m_syncNext = first;
				}
				++m_syncSinceRun;
			}
			if (m_syncClock) {
				m_syncLineFor = std::min(m_syncLineFor + 1, 1 << 20);
				if (!m_syncLine && m_syncNext <= songClock && m_syncLineFor >= syncGap) {
					m_syncLine = true;
					m_syncLineFor = 0;
					++m_syncNext;
				} else if (m_syncLine && m_syncLineFor >= syncGap && (!high || songClock != m_syncNext - 1)) {
					m_syncLine = false;
					m_syncLineFor = 0;
				}
			}
			clock = m_syncClock && m_syncLine;
		}
		{ // ARP: a step every sixteenth at the sequencer's speed; the note is let go at 60% of it so each one is struck again
			const bool arpOn = arpMode() > 0;
			const bool latchNow = m_arpLatch != nullptr && m_arpLatch->load() > 0.5f;
			const bool arpSwitched = arpOn != m_arpWasOn;
			if (arpSwitched || (m_arpLatchWas && !latchNow)) { // switched on / off, or LATCH released: the held notes are dropped
				m_arpWasOn = arpOn;
				m_arpCount = 0;
				m_arpDown = 0;
				arpStop();
				if (arpSwitched && arpOn) { // keys already down belong to the voice, and their release would now go to the arp: let go of them here
					if (m_polyOn)
						polyAllOff();
					else
						m_midi.allNotesOff();
				}
				linesDirty = true;
			}
			m_arpLatchWas = latchNow;
			if (arpOn && m_arpCount > 0) {
				m_arpPhase += bpm / (15.0 * m_rate);
				if (m_arpPhase >= 1.0) {
					m_arpPhase -= std::floor(m_arpPhase);
					arpStep();
					linesDirty = true;
				} else if (m_arpPhase >= 0.6 && m_arpSounding >= 0) {
					arpNoteOff(m_arpSounding);
					if (m_arpSounding2 >= 0)
						arpNoteOff(m_arpSounding2);
					m_arpSounding = m_arpSounding2 = -1;
					linesDirty = true;
				}
			}
		}
		{ // ENV LOOP: while a note is held, the envelopes start over every 1/4, 1/8 ... of a beat
			static const double kBeats[7] = {0.0, 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125};
			const int lmRaw = m_envLoop ? juce::roundToInt(m_envLoop->load()) : 0;
			const int lm = lmRaw > 6 ? 0 : juce::jmax(0, lmRaw); // 7 and 8 (LFO 1, LFO 2) loop in renderVoice, once per LFO cycle
			bool anyGate = m_voiceGate;
			if (m_polyOn)
				for (auto &ex : m_extra)
					anyGate = anyGate || ex.gate;
			if (lm > 0 && anyGate) {
				if (!m_loopWasGate)
					m_loopPhase = 0.0;
				m_loopPhase += bpm / (60.0 * kBeats[lm] * m_rate);
				if (m_loopPhase >= 1.0) {
					m_loopPhase -= std::floor(m_loopPhase);
					if (m_voiceGate)
						m_voice.retrigger();
					if (m_polyOn)
						for (auto &ex : m_extra)
							if (ex.gate)
								ex.voice.retrigger();
				}
			}
			m_loopWasGate = lm > 0 && anyGate;
		}
		const bool runLine = synced ? m_syncRun : m_internalRun;
		if (m_seqPlaying != (runLine && m_romOk)) { // started or stopped: the transposition applies only while it runs
			m_seqPlaying = runLine && m_romOk;
			linesDirty = true;
		}
		m_runLowSamples = runLine ? 0 : std::min(m_runLowSamples + 1, 1 << 20);
		m_machine.setRun(runLine);
		m_machine.setClock(clock);
		if (m_machine.tick(m_rate))
			linesDirty = true;
		if (scope) {
			m_tap[ScopeTp1][size_t(i)] = internalClock ? 6.0f : 0.0f; // 4013 on the 6 V rail
			m_tap[ScopeTp2][size_t(i)] = m_machine.tp2() ? 6.0f : 0.0f;
		}
		if (linesDirty) {
			if (i > done) {
				renderVoice(out + done, i - done, scope ? done : -1);
				done = i;
			}
			const bool midiHeld = midi0().lines().gate;
			if (midiHeld)
				m_midiActive = true;
			else if (m_machine.lines().gate)
				m_midiActive = false;
			tb303::CpuLines lines = m_midiActive ? midi0().lines() : m_machine.lines();
			{ // PROB: each note the internal sequencer starts may be skipped (silent for its whole step). 0 = off: nothing is rolled
				const float prob = m_seqProb != nullptr ? m_seqProb->load() : 0.0f;
				if (!m_midiActive && prob > 0.0f) {
					if (lines.gate && !m_seqGateWas) { // a new step: roll the dice once for it
						m_seqRng = m_seqRng * 1664525u + 1013904223u;
						m_seqSkip = float((m_seqRng >> 8) & 0xffffu) / 65535.0f < 0.97f * prob; // at the top it barely plays
					}
					if (!lines.gate)
						m_seqSkip = false;
					m_seqGateWas = lines.gate;
					if (m_seqSkip)
						lines.gate = lines.accent = lines.slide = false;
				} else {
					m_seqGateWas = lines.gate;
					m_seqSkip = false;
				}
			}
			if (!m_midiActive && lines.gate && m_scaleLock != nullptr && m_scaleLock->load() > 0.5f) { // SEQ LOCK: the sequencer's note moves to the nearest note of the PATTERN SCALE
				const auto &deg = tb303::scaleAt(juce::roundToInt(m_patScale != nullptr ? m_patScale->load() : 0.0f)).degrees;
				const int pc = ((lines.note % 12) + 12) % 12, base = lines.note - pc;
				int best = deg.empty() ? pc : deg.front(), bestDist = 99;
				for (int d : deg)
					for (int o : {-12, 0, 12}) {
						const int dist = std::abs(d + o - pc);
						if (dist < bestDist || (dist == bestDist && d + o < best)) {
							bestDist = dist;
							best = d + o;
						}
					}
				lines.note = base + best;
			}
			{ // SEQ 2 NOTES (POLY): a second voice a step or two up the scale sounds with each sequencer note
				int want = -1;
				if (m_polyOn && !m_midiActive && lines.gate && m_seqTwo != nullptr && m_seqTwo->load() > 0.5f && polyVoiceCount() >= 2) {
					const auto &deg = tb303::scaleAt(juce::roundToInt(m_patScale != nullptr ? m_patScale->load() : 0.0f)).degrees;
					const int pc = ((lines.note % 12) + 12) % 12;
					int add = 7;
					if (deg.size() >= 3) {
						int bi = 0, bd = 99;
						for (size_t d = 0; d < deg.size(); ++d)
							if (std::abs(deg[d] - pc) < bd) { bd = std::abs(deg[d] - pc); bi = int(d); }
						const int j = bi + 2, n = int(deg.size());
						add = (j >= n ? deg[size_t(j - n)] + 12 : deg[size_t(j)]) - pc;
					}
					want = juce::jlimit(0, 127, lines.note + add);
				}
				seqSecondSet(want);
			}
			if (lines.gate)
				m_droneNote = lines.note;
			m_voiceNote = lines.gate || m_droneOn ? (m_droneOn && !lines.gate ? m_droneNote : lines.note) : m_voiceNote;
			if (m_droneOn && !lines.gate) { // DRONE: the gate stays high on the last note played
				lines.gate = true;
				lines.note = m_droneNote;
				lines.accent = lines.slide = false;
			}
			m_voice.setLines(lines, m_midiActive ? midi0().triggers() : m_machine.strobes(),
				m_midiActive ? midi0().velocity() : 127, m_midiActive);
			m_voiceGate = lines.gate;
			wake();
			applyMpe();
			updateExtras();
			linesDirty = false;
		}
	}
	if (n > done)
		renderVoice(out + done, n - done, scope ? done : -1);
	if (scope) {
		const uint32_t w = m_scopeWrite.load(std::memory_order_relaxed);
		for (size_t ch = 0; ch < kScopeChannels; ++ch)
			for (int i = 0; i < n; ++i)
				m_scope[ch][size_t((w + uint32_t(i)) & uint32_t(kScopeFrames - 1))] = m_tap[ch][size_t(i)];
		m_scopeWrite.store(w + uint32_t(n), std::memory_order_release);
	}
	for (int ch = 1; ch < channels; ++ch)
		buffer.copyFrom(ch, 0, buffer, 0, 0, n);
	if (channels >= 2)
		widenStereo(buffer.getWritePointer(0), buffer.getWritePointer(1), n);
	m_samples += n;

	Snapshot s;
	for (size_t l = 0; l < s.leds.size(); ++l)
		s.leds[l] = m_machine.led(tb303::Machine::Led(l));
	s.leds[size_t(tb303::Machine::Led::Run)] = run ? 1.0f : 0.0f;
	s.running = run;
	s.synced = synced;
	s.bpm = bpm;
	s.lines = m_midiActive ? midi0().lines() : m_machine.lines();
	s.probe = m_voice.probe();
	s.cvRef = tb303::trims::cvRef(trims().tm6);
	s.rate = m_rate;
	const juce::SpinLock::ScopedLockType lock(m_snapLock);
	m_snap = s;
}

// S. SPREAD: two all-pass chains give the sound twice over, a quarter cycle (90 degrees) apart in phase at every
// frequency (Olli Niemitalo's pair of 4-section all-pass filters). With m the first and q the second, the left channel is
// m + k q and the right m - k q: the two sides are the same loudness (q is in quadrature with m, so it adds the same
// amount of energy to each) but a different phase, which the ear takes as width. Summed to mono, q cancels and what is left
// is m, the same tone as the dry sound. The sum is scaled to keep the stereo loudness level. At 0 the stage is skipped and
// the output is what it always was.
void TB303Processor::widenStereo(float *l, float *r, int n)
{
	const double target = double(m_stereoSpread->load());
	if (target <= 0.0 && m_stW < 1e-4) {
		m_stW = 0.0;
		for (int s = 0; s < 4; ++s)
			for (int i = 0; i < 2; ++i)
				m_stXa[s][i] = m_stYa[s][i] = m_stXb[s][i] = m_stYb[s][i] = 0.0;
		m_stPrev = m_stLp = m_stEl = m_stEr = 0.0;
		m_stGl = m_stGr = 1.0;
		return;
	}
	static const double a2m[4] = {0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737};
	static const double a2q[4] = {0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278};
	const double coef = 1.0 - std::exp(-1.0 / (0.005 * m_rate));
	const double cLow = 1.0 - std::exp(-2.0 * 3.14159265358979 * 150.0 / m_rate); // bass stays centred below ~150 Hz
	const double cEn = 1.0 - std::exp(-1.0 / (0.15 * m_rate));              // loudness of each side, averaged over 150 ms
	// y[n] = a2 (x[n] + y[n-2]) - x[n-2], four sections in a row
	auto chain = [](double v, const double *a, double (*xs)[2], double (*ys)[2]) {
		for (int s = 0; s < 4; ++s) {
			const double y = a[s] * (v + ys[s][1]) - xs[s][1];
			xs[s][1] = xs[s][0]; xs[s][0] = v;
			ys[s][1] = ys[s][0]; ys[s][0] = y;
			v = y;
		}
		return v;
	};
	for (int i = 0; i < n; ++i) {
		m_stW += (target - m_stW) * coef;
		const double x = double(l[i]);
		const double m = chain(x, a2m, m_stXa, m_stYa);
		const double q0 = chain(m_stPrev, a2q, m_stXb, m_stYb); // the second chain runs one sample behind
		m_stPrev = x;
		m_stLp += (q0 - m_stLp) * cLow;
		const double q = q0 - m_stLp;
		const double k = 0.7 * m_stW, g = 1.0 / std::sqrt(1.0 + k * k);
		const double f = std::min(1.0, m_stW * 10.0); // fades in from the dry sound over the first tenth of the knob
		double L = x + f * ((m + k * q) * g - x), R = x + f * ((m - k * q) * g - x);
		// keep the two sides equally loud whatever the note, so the sound never leans to one ear
		m_stEl += (L * L - m_stEl) * cEn;
		m_stEr += (R * R - m_stEr) * cEn;
		const double t = 0.5 * (m_stEl + m_stEr) + 1e-12;
		const double gl = std::min(1.4, std::max(0.7, std::sqrt(t / (m_stEl + 1e-12))));
		const double gr = std::min(1.4, std::max(0.7, std::sqrt(t / (m_stEr + 1e-12))));
		m_stGl += (gl - m_stGl) * cEn;
		m_stGr += (gr - m_stGr) * cEn;
		l[i] = float(L * m_stGl);
		r[i] = float(R * m_stGr);
	}
}

void TB303Processor::processPoweredOff(juce::AudioBuffer<float> &buffer, const juce::MidiBuffer &midi)
{
	{
		const juce::SpinLock::ScopedLockType lock(m_queueLock);
		m_queue.clear();
	}
	for (const auto m : midi) // the controls still turn, CC 11 (VOLUME) included
		if (m.getMessage().isController())
			handleMidi(m.getMessage());
	m_hostWasPlaying = false;
	// The voice runs on unheard until it has settled and sleeps, so it is at rest when switched on.
	renderVoice(buffer.getWritePointer(0), buffer.getNumSamples());
	buffer.clear();

	Snapshot s; // every LED dark
	s.bpm = tempoBpm(m_tempo->load(), tb303::trims::tempoRScale(trims().tm1));
	s.lines = m_machine.lines();
	s.lines.gate = s.lines.accent = s.lines.slide = false;
	s.probe = m_voice.probe();
	s.cvRef = tb303::trims::cvRef(trims().tm6);
	s.rate = m_rate;
	s.powered = false;
	const juce::SpinLock::ScopedLockType lock(m_snapLock);
	m_snap = s;
}

TB303Processor::Snapshot TB303Processor::snapshot() const
{
	const juce::SpinLock::ScopedLockType lock(m_snapLock);
	return m_snap;
}

juce::AudioProcessorEditor *TB303Processor::createEditor()
{
	return new TB303Editor(*this);
}

void TB303Processor::getStateInformation(juce::MemoryBlock &destData)
{
	auto state = m_params.copyState();
	state.setProperty("model", m_modelVersion.load(), nullptr);
	state.setProperty("distlaw", 2, nullptr); // the DIST knob's travel (setStateInformation)
	if (controlledBy().isNotEmpty())
		state.setProperty("controlledby", controlledBy(), nullptr);
	if (projectNotes().isNotEmpty())
		state.setProperty("notes", projectNotes(), nullptr);
	// The board as it is: pattern RAM, the CPU and its own RAM (the selected pattern, the mode it
	// is in), the latches. Without the ROM the CPU doesn't run: the board as the session left it.
	const auto ram = [this] {
		const juce::ScopedLock sl(getCallbackLock()); // between blocks: not a CPU half way through an instruction
		return m_machine.saveState();
	}();
	state.setProperty("machine", juce::Base64::toBase64(ram.data(), ram.size()), nullptr);
	if (const auto table = wavetable(); table != nullptr && table->valid()) { // the user's wavetable travels with the project
		state.setProperty("wavetablename", juce::String(table->name()), nullptr);
		state.setProperty("wavetable", juce::Base64::toBase64(table->raw().data(), table->raw().size() * sizeof(int16_t)), nullptr);
	}
	if (m_fileLoaded.load()) { // a loaded .tun / .scl travels with the project
		float t[128];
		for (int i = 0; i < 128; ++i)
			t[i] = m_fileTune[i].load();
		state.setProperty("tuningname", tuningFileName(), nullptr);
		state.setProperty("tuningdata", juce::Base64::toBase64(t, sizeof(t)), nullptr);
	}
	if (auto xml = state.createXml())
		copyXmlToBinary(*xml, destData);
}

void TB303Processor::setStateInformation(const void *data, int sizeInBytes)
{
	m_genPrimed.store(false);
	if (auto xml = getXmlFromBinary(data, sizeInBytes)) {
		if (!xml->hasTagName(m_params.state.getType()))
			return;
		auto tree = juce::ValueTree::fromXml(*xml);
		const juce::String machine = tree.getProperty("machine").toString();
		tree.removeProperty("machine", nullptr);
		m_modelVersion = juce::jlimit(1, kModelVersion, int(tree.getProperty("model", 1)));
		tree.removeProperty("model", nullptr);
		// Saved before DIST went further (0.5.0 and older): the old knob's whole travel is the first 60 % of the new one's, so
		// the sound is the one that was saved.
		if (int(tree.getProperty("distlaw", 1)) < 2)
			for (auto child : tree)
				if (child["id"].toString() == "overdrive" && child.hasProperty("value"))
					child.setProperty("value", float(child["value"]) * kDistKnee, nullptr);
		tree.removeProperty("distlaw", nullptr);
		setControlledBy(tree.getProperty("controlledby").toString());
		tree.removeProperty("controlledby", nullptr);
		if (tree.hasProperty("notes") || !tree.hasProperty("preset")) // (a preset never carries them, so loading one keeps the project's)
			setProjectNotes(tree.getProperty("notes").toString());
		tree.removeProperty("notes", nullptr);
		{
			const juce::String blob = tree.getProperty("tuningdata").toString(), tname = tree.getProperty("tuningname").toString();
			tree.removeProperty("tuningdata", nullptr);
			tree.removeProperty("tuningname", nullptr);
			juce::MemoryOutputStream to;
			if (blob.isNotEmpty() && juce::Base64::convertFromBase64(to, blob) && to.getDataSize() == 128 * sizeof(float)) {
				float t[128];
				std::memcpy(t, to.getData(), sizeof(t));
				for (int i = 0; i < 128; ++i)
					m_fileTune[i].store(t[i]);
				{
					const juce::SpinLock::ScopedLockType l(m_tuneNameLock);
					m_tuneName = tname;
				}
				m_fileLoaded.store(true);
			} else {
				m_fileLoaded.store(false);
			}
			m_mtsOn.store(false);
		}
		{
			const juce::String blob = tree.getProperty("wavetable").toString(), tname = tree.getProperty("wavetablename").toString();
			tree.removeProperty("wavetable", nullptr);
			tree.removeProperty("wavetablename", nullptr);
			juce::MemoryOutputStream wo;
			if (blob.isNotEmpty() && juce::Base64::convertFromBase64(wo, blob) && wo.getDataSize() >= 2 * size_t(tb303::WaveTable::kSize)) {
				std::vector<int16_t> raw(wo.getDataSize() / sizeof(int16_t));
				std::memcpy(raw.data(), wo.getData(), raw.size() * sizeof(int16_t));
				auto t = std::make_shared<const tb303::WaveTable>(tb303::WaveTable::fromRaw(raw, tname.toStdString()));
				if (t->valid())
					setTable(t); // a preset without a table leaves the one that is loaded
			}
		}
		m_params.replaceState(tree);
		// A session loads switched on, as a 303 that has been on a while: the board as it was
		// saved, CPU included, so it keeps its selected pattern. Only the POWER switch runs the
		// power-on. Hosts load a state while playing: not in the middle of a block.
		juce::MemoryOutputStream mo;
		if (machine.isNotEmpty() && juce::Base64::convertFromBase64(mo, machine)) {
			const auto *p = static_cast<const uint8_t *>(mo.getData());
			const juce::ScopedLock sl(getCallbackLock());
			m_machine.loadState(std::vector<uint8_t>(p, p + mo.getDataSize()));
			m_internalRun = false;
			m_linesStale = true;
			if (m_volume->load() >= kPowerOnFrom)
				m_powered = true;
		}
	}
}
