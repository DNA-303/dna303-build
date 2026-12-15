#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BrandArt.h"
#include "../core/randompattern.h"


#include <algorithm>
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
		ParameterID{"timediv", 1}, "Time Division", StringArray{"1/2", "2/3", "1", "3/2", "2"}, 2));
	// Pattern generator triggers: the lane going up through 0.5 writes a new pattern.
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"genrandom", 1}, "Generate Random", false));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"genwild", 1}, "Generate Wild", false));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"gensafe", 1}, "Generate Safe", false));
	p.push_back(std::make_unique<AudioParameterBool>(ParameterID{"patchrandom", 1}, "Randomize Patch", false));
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
    m_filterType = get("filtertype");
    m_poly = get("poly");
    m_voicesParam = get("voices");
    m_timeDivParam = get("timediv");
    m_genParam[0] = get("genrandom");
    m_genParam[1] = get("genwild");
    m_genParam[2] = get("gensafe");
    m_genParam[3] = get("patchrandom");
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
		m_voice.advanceLfo(chunk, m_lfoBpm);

		if (m_asleep) {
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
			if (ex.asleep)
				continue;
			ex.voice.advanceLfo(chunk, m_lfoBpm);
			ex.voice.render(m_polyTmp.data(), chunk);
			juce::FloatVectorOperations::add(out + done, m_polyTmp.data(), chunk);
			const auto range = juce::FloatVectorOperations::findMinAndMax(m_polyTmp.data(), chunk);
			if (ex.gate || std::max(-range.getStart(), range.getEnd()) > 1e-6f) {
				ex.quiet = 0;
			} else {
				const auto pr = ex.voice.probe();
				if (ex.quiet == 0)
					ex.from = pr;
				ex.quiet += chunk;
				if (ex.quiet >= int(0.1 * m_rate)) {
					if (std::abs(pr.meg - ex.from.meg) > 1e-4 || std::abs(pr.accentSweep - ex.from.accentSweep) > 1e-4 ||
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
	if (m_voiceGate || std::max(-minOut, maxOut) > 1e-6f) {
		m_quietSamples = 0;
		return;
	}

	const auto p = m_voice.probe();

	if (m_quietSamples == 0)
		m_quietFrom = p;

	m_quietSamples += n;

	if (m_quietSamples < int(0.1 * m_rate))
		return;

	if (std::abs(p.meg - m_quietFrom.meg) > 1e-4 || std::abs(p.accentSweep - m_quietFrom.accentSweep) > 1e-4 ||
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

void TB303Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
	m_genPrimed.store(false);
	m_rate = sampleRate;
	m_oscStride = std::max(1, juce::roundToInt(sampleRate / 11025.0));
	m_lfoBlockSize = std::max(1, samplesPerBlock);
	for (auto &t : m_tap)
		t.assign(size_t(std::max(samplesPerBlock, 4096)), 0.0f);
	calibrationChanged();
	applyCalibration();
	m_voice.setControls(currentControls());
	m_voice.prepare(sampleRate, samplesPerBlock);
	{
		auto ec = currentControls();
		for (auto &ex : m_extra) {
			ex.voice.setControls(ec);
			ex.voice.prepare(sampleRate, samplesPerBlock);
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
    c.overdrive = m_overdrive->load();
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
    c.sweepSpeed = juce::roundToInt(m_sweepSpeed->load());
    c.accentSweepMode = juce::roundToInt(m_accentSweepMode->load());
    c.filterSlope = juce::roundToInt(m_filterSlope->load());
    c.drone = m_drone->load() > 0.5f;
    c.vcaAttackDest = juce::roundToInt(m_vcaAttackDest->load());
    c.vcaAttack = m_vcaAttack->load() < 0.005f ? 0.0 : 0.05 * std::pow(400.0, double(m_vcaAttack->load()));
    c.vcfAttack = m_vcfAttack->load() < 0.005f ? 0.0 : 0.05 * std::pow(400.0, double(m_vcfAttack->load()));
    c.filterMode = juce::roundToInt(m_filterMode->load());
    c.filterType = juce::roundToInt(m_filterType->load());
    c.lite = m_polyOn;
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
	auto steps = style == 1 ? tb303::wildPattern(rng) : style == 2 ? tb303::safePattern(rng) : tb303::randomPattern(rng);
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
}

juce::String TB303Processor::randomizePatch()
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
	// knobs: a range each that stays musical (a full sweep of everything at once is mostly noise)
	set("cutoff", U(0.3f, 0.95f)); // never so low that the filter shuts the sound
	set("resonance", U(0.0f, 0.92f));
	set("envmod", U(0.0f, 1.0f));
	set("envrange", U(0.2f, 1.0f));
	set("decay", U(0.0f, 1.0f));
	set("accent", U(0.0f, 1.0f));
	set("accentdecay", U(0.0f, 0.6f));
	set("slidetime", U(0.0f, 0.5f));
	set("softattack", U(0.0f, 0.35f));
	set("vcarelease", U(0.0f, 0.4f));
	set("velocitydepth", U(0.0f, 0.7f));
	const float subLevel = U(0.0f, 1.0f);
	set("subwavemorph", U(0.0f, 1.0f));
	set("subfinetune", U(0.4f, 0.6f));
	set("fmwavemorph", U(0.0f, 1.0f));
	set("filterfm", U(0.0f, 0.5f));
	set("keytrack", U(0.0f, 1.0f));
	set("overdrive", U(0.0f, 0.6f));
	set("mutate", U(0.0f, 0.4f));
	set("feedback", U(0.0f, 0.5f));
	set("auxattack", U(0.0f, 1.0f));
	set("auxdecay", U(0.0f, 1.0f));
	set("auxvelocity", U(0.0f, 1.0f));
	set("auxfilter", U(0.25f, 0.75f)); // bipolar: 0.5 is centre
	set("auxvca", U(0.35f, 0.65f));
	set("pitchenv", U(0.4f, 0.6f));
	set("lforate", U(0.0f, 1.0f));
	float lfoDepth = U(0.0f, 0.6f);
	set("lfo2rate", U(0.0f, 1.0f));
	float lfo2Depth = U(0.0f, 0.5f);
	// switches: the classic 303 setting most of the time
	const int wave = pick("waveform", {1, 0.3f, 1});
	set("sublevel", wave == 1 ? U(0.75f, 1.0f) : subLevel); // SUB wave picked: the sub level is up, or there is no sound
	pick("suboctave", {1, 2, 4, 1, 1});
	pick("filtertype", {6, 1.5f, 1.5f});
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
	return "PATCH RANDOMIZED";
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
	if (m_slotNote[pick] >= 0)
		m_polyMidi[pick].allNotesOff();
	m_polyMidi[pick].noteOn(note, velocity);
	m_slotNote[pick] = note;
	m_slotAge[pick] = ++m_polyClock;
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

void TB303Processor::polyAllOff()
{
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

void TB303Processor::handleMidi(const juce::MidiMessage &m)
{
	if (m.isNoteOn()) {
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
	// The footer scope keeps every few samples of what went out, mono.
	const int n = buffer.getNumSamples();
	if (n <= 0 || buffer.getNumChannels() < 1)
		return;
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
	// whether the host is rendering offline). Changing it restarts the voice circuit.
	m_voice.setStages(stagesFor(quality(), m_voice.baseStages(), isNonRealtime(), m_polyOn));
	if (m_polyOn || !m_extra[0].asleep || !m_extra[1].asleep || !m_extra[2].asleep)
		for (auto &ex : m_extra)
			ex.voice.setStages(stagesFor(quality(), ex.voice.baseStages(), isNonRealtime(), m_polyOn));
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
        controls.subSync != was.subSync ||
        controls.lfoRate != was.lfoRate ||
        controls.lfoWave != was.lfoWave ||
        controls.lfoDepth != was.lfoDepth ||
        controls.lfoMode != was.lfoMode ||
        controls.lfoDestination != was.lfoDestination ||
        controls.lfo2Rate != was.lfo2Rate || controls.lfo2Depth != was.lfo2Depth || controls.lfo2Destination != was.lfo2Destination || controls.lfo2Wave != was.lfo2Wave || controls.lfo2Mode != was.lfo2Mode ||
        controls.sweepSpeed != was.sweepSpeed ||
        controls.accentSweepMode != was.accentSweepMode ||
        controls.filterSlope != was.filterSlope ||
        controls.filterMode != was.filterMode ||
        controls.filterType != was.filterType ||
        controls.lite != was.lite ||
        controls.vcaAttackDest != was.vcaAttackDest ||
        controls.vcaAttack != was.vcaAttack ||
        controls.vcfAttack != was.vcfAttack ||
        controls.extendedResonance != was.extendedResonance) {
		m_lastControls = controls;
		wake();
	}
	m_voice.setControls(controls);
	{
		auto ec = controls; // DRONE holds every POLY voice
		for (auto &ex : m_extra)
			ex.voice.setControls(ec);
	}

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
		for (int i = 0; i < 4; ++i) {
			const float v = m_genParam[i] ? m_genParam[i]->load() : 0.0f;
			if (!primed) {
				m_genPrev[i] = v;
				continue;
			}
			if (v > 0.5f && m_genPrev[i] <= 0.5f) {
				req |= 1 << i;
				m_genFlash[size_t(i)].store(true);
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
		if (m_polyOn) // voices no longer in use let go of their notes (they ring out; nothing is cut)
			for (int i = m_polyVoices; i < 4; ++i)
				if (m_slotNote[i] >= 0) {
					m_polyMidi[i].noteOff(m_slotNote[i]);
					m_slotNote[i] = -1;
					m_slotAge[i] = ++m_polyClock;
				}
	}
	if ((m_poly->load() > 0.5f) != m_polyOn) { // POLY switched: everything let go
		m_polyOn = !m_polyOn;
		m_midi.allNotesOff();
		polyAllOff();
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
		const bool runLine = synced ? m_syncRun : m_internalRun;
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
			if (lines.gate)
				m_droneNote = lines.note;
			if (m_droneOn && !lines.gate) { // DRONE: the gate stays high on the last note played
				lines.gate = true;
				lines.note = m_droneNote;
				lines.accent = lines.slide = false;
			}
			m_voice.setLines(lines, m_midiActive ? midi0().triggers() : m_machine.strobes(),
				m_midiActive ? midi0().velocity() : 127, m_midiActive);
			m_voiceGate = lines.gate;
			wake();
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
	if (controlledBy().isNotEmpty())
		state.setProperty("controlledby", controlledBy(), nullptr);
	// The board as it is: pattern RAM, the CPU and its own RAM (the selected pattern, the mode it
	// is in), the latches. Without the ROM the CPU doesn't run: the board as the session left it.
	const auto ram = [this] {
		const juce::ScopedLock sl(getCallbackLock()); // between blocks: not a CPU half way through an instruction
		return m_machine.saveState();
	}();
	state.setProperty("machine", juce::Base64::toBase64(ram.data(), ram.size()), nullptr);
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
		setControlledBy(tree.getProperty("controlledby").toString());
		tree.removeProperty("controlledby", nullptr);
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
