#pragma once

#include "tb303/core/machine.h"
#include "tb303/core/reverb.h"
#include "tb303/core/midi.h"
#include "tb303/core/tempoclock.h"
#include "tb303/core/tuning.h"
#include "tb303/core/trims.h"
#include "tb303/core/voice.h"

#include "host/Artwork.h"
#include "host/Machine.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <memory>
#include <atomic>
#include <limits>

// The TB-303: the original sequencer firmware on its CPU board model, driving the voice
// board model. MIDI notes play the voice directly (velocity >= 100 accents, legato slides),
// like Roland's own software with KEYBOARD on. With SYNC on, the host transport is the DIN
// sync input (run level and 24 ppqn clock); otherwise RUN/STOP and TEMPO run the unit.
class TB303Processor : public juce::AudioProcessor, public lemus::ArtworkUser, public lemus::PresetPickerClient, public lemus::MpeClient, public lemus::TuningClient, private juce::AsyncUpdater {
public:
	// rom: the CPU's 2 KB mask ROM (d650c-133.ic8); without it the machine stays silent.
	// artwork: the panel's brand marks (host/Artwork.h), none by default.
	explicit TB303Processor(const juce::MemoryBlock *rom, lemus::Artwork artwork = {});
	~TB303Processor() override { cancelPendingUpdate(); }

	void prepareToPlay(double sampleRate, int samplesPerBlock) override;
	// DELAY SYNC: the TIME knob steps through these note values (in beats) when synced.
	static int delayDivIndex(float t) { return t < 0.0f ? 0 : t >= 1.0f ? 6 : int(t * 7.0f); }
	static const char *delayDivName(int i) { static const char *const n[7] = {"1/16", "1/8T", "1/8", "1/8.", "1/4", "1/4.", "1/2"}; return n[i < 0 ? 0 : i > 6 ? 6 : i]; }
	static double delayDivBeats(int i) { static const double b[7] = {0.25, 1.0 / 3.0, 0.5, 0.75, 1.0, 1.5, 2.0}; return b[i < 0 ? 0 : i > 6 ? 6 : i]; }
	void releaseResources() override {}
	bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
	void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
	// The footer scope: the last `n` (up to 2048) samples of the output, at about 11 kHz, oldest first.
	// Written by the audio thread (one store per kept sample), read by the interface; no locks.
	int scopeSnapshot(float *out, int n) const;

	juce::AudioProcessorEditor *createEditor() override;
	bool hasEditor() const override { return true; }

	const juce::String getName() const override { return "TB-303 Bass Line"; }
	bool acceptsMidi() const override { return true; }
	bool producesMidi() const override { return false; }
	bool isMidiEffect() const override { return false; }
	// The internal sequencer can run without incoming notes; hosts must keep calling the
	// processor while it is running. The voice model sleeps itself when silent.
	double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }

	int getNumPrograms() override { return 1; }
	int getCurrentProgram() override { return 0; }
	void setCurrentProgram(int) override {}
	const juce::String getProgramName(int) override { return "Default"; }
	void changeProgramName(int, const juce::String &) override {}

	void getStateInformation(juce::MemoryBlock &destData) override;
	void setStateInformation(const void *data, int sizeInBytes) override;

	juce::AudioProcessorValueTreeState &params() { return m_params; }
	bool romLoaded() const { return m_romOk; }
	bool voiceAsleep() const { return m_asleep; } // idle: the circuit model is skipped
	// The model version a session is saved with (the state's "model"), so old projects keep their
	// sound: a change to the model that changes the sound bumps kModelVersion and keeps the old
	// behaviour for sessions saved with an older version. Sessions saved before there was one are 1.
	// 2 (2026-12): the knobs against their dials, the unit refitted with them (tb303::unitCalibration),
	// TM3 at the service notes' 2.0 ms and FULL CUT OFF 2.3 kHz (a session saved before it keeps the
	// 2.5 ms and 2.3 kHz it saved).
	static constexpr float kDistKnee = 0.6f; // where on the DIST knob the old full drive sits
	static constexpr int kModelVersion = 2;
	static_assert(kModelVersion == tb303::kLatestModel);
	// With SYNC, the sequencer's gate rises about 1.6 ms after the host's grid on average: the
	// firmware's 1.8 ms interrupt polls the clock (each step lands 0.9-2.6 ms after its edge). The
	// plugin reports that as its latency, so the host lines the steps up with its grid, and holds
	// MIDI back by as much (it skips the CPU), so notes stay on theirs.
	static constexpr double kLatencySeconds = 0.0016;
	// Sound quality (CPU use), shared by every instance and kept in the user's settings, not in
	// presets or sessions: 0 ECO, 1 NORMAL, 2 HIGH, 3 BOUNCE (NORMAL, but HIGH while the host
	// renders offline). Set it from the interface only; the audio thread just reads it.
	enum Quality { kEco = 0, kNormal = 1, kHigh = 2, kBounce = 3 };
	static int quality() { return qualityAtomic().load(); }
	// MPE (MIDI Polyphonic Expression), one setting for the whole plugin like QUALITY, set from the MENU.
	// On: channel 1 is the master channel (pitch wheel +-2, applies to every note); a note on channels 2-16
	// bends (+-48 semitones), slides (CC 74: CUT OFF) and presses (channel pressure: ENV MOD) on its own.
	// Off: the pitch wheel on any channel bends every note +-2 semitones; CC 74 stays the CUT OFF knob.
	static std::atomic<bool> &mpeAtomic();
	bool mpeOn() const override { return mpeAtomic().load(); }
	void setMpe(bool on) override;
	static void setQuality(int q);
	// Oversampling stages for a quality, given the stage count NORMAL uses at this host rate.
	static int stagesFor(int quality, int baseStages, bool offline, bool poly = false);
	static int stagesForQuality(int quality, int baseStages, bool offline);
	int modelVersion() const { return m_modelVersion.load(); }
	const lemus::Artwork &artwork() const { return m_artwork; }
	// Baked brand marks fill any slot missing from host artwork. This matters when a host
	// reloads artwork from a ROM folder: the replacement must not erase the embedded marks.
	void setArtwork(lemus::Artwork artwork) override {
		const auto baked = bakedArtwork();
		for (const auto &mark : baked.marks())
			if (artwork.find(mark.id) == nullptr)
				artwork.addMark(mark);
		m_artwork = std::move(artwork);
	} // the view reads it when it's built

	static lemus::Artwork bakedArtwork();

	// Panel -> machine. Queued and applied at the start of the next audio block, in order.
	void setKey(tb303::Machine::Key k, bool down);
	void toggleRun(); // RUN/STOP key (flip-flop in the clock circuit)
	// Tests and tools: writes a pattern into the battery-backed RAM and restarts the CPU, as
	// loading a session with it would. Not for use while the audio thread runs.
	void writePattern(int group, int section, int pattern, const std::vector<tb303::Machine::Step> &steps);
	// RANDOM: queues a random pattern into the pattern the panel has selected (tracked from the rotary and the
	// pattern keys) and returns its name, e.g. "I-A-3". undoRandom() puts back what it overwrote.
	juce::String randomizePattern(int style = 0); // 0 RANDOM, 1 WILD (pitch everywhere), 2 SAFE (tame, near one root)
	juce::String undoRandom();
	// Writes the selected pattern as a standard MIDI file (one loop): notes from the pitch nibbles with
	// DOWN/UP octaves from C2, ACCENT as a loud velocity, SLIDE as a note that overlaps the next one
	// (legato) and a tie as one long note. Returns "" or an error; `info` names what was written.
	juce::String exportPatternMidi(const juce::File &file, juce::String &info);
	// PATCH RANDOM: new random values for the sound (knobs and sound switches; not volume, tuning, tempo,
	// sync, voices, quality or the hardware trims). Message thread. Also host parameter "patchrandom".
	juce::String randomizePatch(int style = 0);
	// RANDOM SELECT: the host loads a random preset from the preset folder. Message thread. Also host
	// parameter "selectrandom" (a rising edge through 0.5: an automation lane or a MIDI-mapped button).
	juce::String randomizeSelect(bool quiet = false)
	{
		return pickRandomPreset ? pickRandomPreset(quiet) : juce::String("RANDOM SELECT: NOT AVAILABLE HERE");
	}
	// The panel's RANDOM SELECT button: it moves the host parameter "selectrandom" (so a host's configure
	// or MIDI-map mode sees that parameter and nothing else), then picks the preset itself.
	juce::String pressSelect();
	// The panel's RANDOM PATCH button, the same way: it moves the host parameter "patchrandom" (so a host's configure or MIDI-map
	// mode sees that parameter and not every knob the patch changes), then randomizes the patch without telling the host of each knob.
	juce::String pressPatch(int style = 0);
	// The user wavetable (USER WAVE): loaded from a dropped .wav on the message thread, kept in the project's state. wavetable() is
	// null until one is loaded; the audio thread only ever reads the pointer, and replaced tables are kept alive a while after.
	juce::String loadWavetable(const juce::File &file); // "" or what went wrong
	// The ten built-in tables (core/factorywaves.h): build one and make it the user wavetable (message thread only), or find which one
	// is loaded (-1: none of them).
	static int factoryCount();
	static juce::String factoryName(int index);
	// MICRO TUNING: a built-in tuning (param "tuning"), a loaded .tun / .scl file (the last choice), or the DAW's own MIDI Tuning
	// Standard messages, which win while they are in force. Cents from equal temperament, per note.
	juce::String loadTuningFile(const juce::File &f) override; // "" when it worked, else what was wrong
	juce::String tuningName() const override;
	juce::String tuningFileName() const;
	bool tuningFileLoaded() const { return m_fileLoaded.load(); }
	bool tuningFromHost() const { return m_mtsOn.load(); }
	void clearHostTuning() { m_mtsOn.store(false); }
	float tuningCents(int note) const;
	int voiceNote() const { return m_voiceNote; } // the note the main voice plays now (after SEQ LOCK)
	void loadFactoryTable(int index);
	int factoryIndex() const;
	void clearWavetable();
	std::shared_ptr<const tb303::WaveTable> wavetable() const { const juce::SpinLock::ScopedLockType l(m_tableLock); return m_table; }
	// RANDOM / WILD / SAFE as host parameters ("genrandom", "genwild", "gensafe"): a rising edge past 0.5
	// (an automation lane, a MIDI-mapped button, a Max for Live LFO) writes a new pattern, as the panel's
	// buttons do. takeGenFlash lets the panel light the button that was triggered.
	bool takeGenFlash(int i) { return m_genFlash[size_t(i)].exchange(false); }
	// The name on the front panel's "computer controlled" line (typed by the user, kept with the state).
	juce::String controlledBy() const { const juce::SpinLock::ScopedLockType l(m_controlLock); return m_controlledBy; }
	void setControlledBy(const juce::String &name) { const juce::SpinLock::ScopedLockType l(m_controlLock); m_controlledBy = name; }
	// NOTES: the user's own notes about this project (the MODS drawer's atom), kept with the session, not with presets.
	static constexpr int kNotesMax = 400;
	// The meter beside the badge: takeMeterPeak hands back the channel's peak since the last call (and clears it); meterRms its ~300 ms RMS.
	float takeMeterPeak(int ch) { return m_meterPeak[ch & 1].exchange(0.0f, std::memory_order_relaxed); }
	float meterRms(int ch) const { return m_meterRms[ch & 1].load(std::memory_order_relaxed); }
	std::atomic<float> m_meterPeak[2] {0.0f, 0.0f}, m_meterRms[2] {0.0f, 0.0f};
	double m_meterMs[2] {0.0, 0.0};
	float shownWavePos() const { return m_voice.userPosShown(); } // the wavetable frame really playing (LFOs included), -1 if none yet
	juce::String projectNotes() const { const juce::SpinLock::ScopedLockType l(m_controlLock); return m_notes; }
	void setProjectNotes(const juce::String &t) { const juce::SpinLock::ScopedLockType l(m_controlLock); m_notes = t.substring(0, kNotesMax); }

	// Machine -> UI.
	struct Snapshot {
		std::array<float, size_t(tb303::Machine::Led::Count)> leds{};
		bool running = false;
		bool synced = false; // host transport is driving the clock
		bool powered = true; // VOLUME is off the OFF end (POWER SW)
		double bpm = 120;
		tb303::CpuLines lines;
		tb303::Voice::Probe probe;
		double cvRef = 1; // TM6: CV OUT's volts per octave
		double rate = 44100;
	};
	Snapshot snapshot() const;

	// The service trimmers (core/trims.h) from their parameters, TM1-TM6. A parameter at its
	// default gives the unit's exact value (parameters are floats).
	static constexpr const char *kTrimIds[6] = {"tm1", "tm2", "tm3", "tm4", "tm5", "tm6"};
	tb303::trims::Trims trims() const;
	// Whether trimmer i (0-5) is at the factory's trim: within 1e-4 of its travel counts (a host
	// may hand a parameter back a hair off), and gives the unit's exact value.
	bool trimAtFactory(int i) const;
	// The factory trims of a model. Model 1: TM3 at its fitted unit's 2.5 ms ring. From model 2 the
	// service notes' own 2.0 ms: a unit calibrated as Roland set it, brighter than both measured
	// units (2.65 and 2.8 ms, older units trimmed past the notes' 2.5 ms limit; decided 2026-12-06,
	// after 2.5 ms from 2026-12-03).
	static tb303::trims::Trims trimDefaults(int model = kModelVersion)
	{
		tb303::trims::Trims t;
		t.tm3 = tb303::trims::tm3For(model >= 2 ? 500.0 : tb303::unitCalibration(1).vcfRingHz);
		return t;
	}

	// SERVICE view's instruments: the check points' signals, one frame per host sample, kept
	// while the view shows them (setScopeOn). The voice stays awake meanwhile, as the real
	// VCO runs on between notes.
	enum ScopeChannel { ScopeS1, ScopeTp6, ScopeTp1, ScopeTp2, kScopeChannels };
	void setScopeOn(bool on);
	// Frames written so far (wrapping); read channels at one such count to keep them aligned.
	uint32_t scopeWritten() const { return m_scopeWrite.load(std::memory_order_acquire); }
	// The n frames of a channel up to frame `end`, oldest first, into dst. n is at most half the ring.
	void readScope(int channel, float *dst, int n, uint32_t end) const;
	static constexpr int kScopeFrames = 1 << 15;

	// Tempo knob (0-1) to BPM: the IC6 oscillator with the 1M C-taper TEMPO pot (§ docs/model.md),
	// R18 + TM1 at rScale times its trimmed value.
	static double tempoBpm(double knob, double rScale = 1);
	static juce::String hzText(double hz);

	static constexpr const char *kModeId = "mode";
	static constexpr const char *kTrackId = "track";

private:
	static std::atomic<int> &qualityAtomic();
	static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
	tb303::Controls currentControls() const;
	void applyCalibration();
	void handleMidi(const juce::MidiMessage &m);
	void renderVoice(float *out, int n, int tapAt = -1); // tapAt: where in the block's taps
	void processPoweredOff(juce::AudioBuffer<float> &buffer, const juce::MidiBuffer &midi);
	void wake() { m_asleep = false; m_quietSamples = 0; }

	juce::AudioProcessorValueTreeState m_params;
    std::atomic<float> *m_tuning, *m_cutoff, *m_resonance, *m_envMod,*m_envRange, *m_slideTime, *m_softAttack, *m_vcaRelease, *m_decay, *m_accentDecay, *m_filterFm, *m_fmWaveMorph, *m_keyTrack, *m_overdrive, *m_mutate, *m_feedback, *m_auxAttack, *m_auxDecay, *m_auxFilter, *m_auxVca, *m_pitchEnv, *m_auxVelocity, *m_velocityDepth, *m_velocityDest, *m_accent, *m_volume;
    std::atomic<float> *m_drone = nullptr;
    // POLY: four voices. Voice 0 is m_voice; the other three are m_extra. Each voice has its own
    // MIDI driver (so each plays a mono 303 line) and notes are dealt out by polyNoteOn/Off.
    std::atomic<float> *m_poly = nullptr, *m_vcaAttack = nullptr, *m_vcaAttackDest = nullptr, *m_vcfAttack = nullptr;
    bool m_polyOn = false;
    std::atomic<float> *m_voicesParam = nullptr, *m_timeDivParam = nullptr;
    static constexpr int kGenParams = 5; // genrandom, genwild, gensafe, patchrandom, selectrandom
    std::atomic<bool> m_selectFromPanel{false}, m_patchFromPanel{false};
    juce::RangedAudioParameter *m_patchParam = nullptr;
    // DELAY: a stereo ping-pong echo (SHIFT-click TIME to sync it: the knob then picks a note value of the tempo) on the output (TIME, FEEDBACK, MIX knobs); MIX at zero bypasses it.
    std::atomic<float> *m_dlyTime = nullptr, *m_dlyFeedback = nullptr, *m_dlyMix = nullptr, *m_dlySync = nullptr;
    std::vector<float> m_dlyBuf[2];
    int m_dlyPos = 0;
    float m_dlyLp[2] = {0.0f, 0.0f};
    double m_dlyTimeSm = 0.3;
    double m_dlyLfoPrev = 0.0;
    tb303::Reverb m_reverb; // SPRING / PLATE / HALL (off = not run at all)
    float m_dlyMixSm = 0.0f, m_dlyFbSm = 0.0f;
    std::atomic<float> *m_dlyIntensity = nullptr, *m_declickOn = nullptr;
    std::atomic<float> *m_lfo3Rate = nullptr, *m_lfo3Depth = nullptr, *m_lfo3Wave = nullptr, *m_lfo3Mode = nullptr, *m_lfo3Dest = nullptr;
    std::atomic<float> *m_env2Attack = nullptr, *m_env2Decay = nullptr, *m_env2Depth = nullptr, *m_env2Dest = nullptr; // ENV 2
    struct Declick { float y1 = 0.0f, y2 = 0.0f, off = 0.0f, peak = 0.0f, ref = 0.0f; };
    std::array<Declick, 2> m_declick;
    // POLY switching without a click: the synth fades out (5 ms), the switch is made in silence, then it fades back in
    float m_polyFade = 1.0f;
    bool m_polyFadeOut = false;
    std::atomic<float> *m_seqProb = nullptr; // PROB: the sequencer's skip chance
    bool m_seqGateWas = false, m_seqSkip = false;
    uint32_t m_seqRng = 0x13572468u;
    int m_arpRunTotal = 0, m_arpRunStep = 0; // the arp's place in its run: 2 NOTES sounds on the last step only
    juce::MidiBuffer m_polyPendingMidi; // MIDI held back while POLY fades out for the switch
    bool m_dlyActive = false;
    std::atomic<float> *m_arpLatch = nullptr, *m_arpTwo = nullptr, *m_seqTwo = nullptr, *m_scaleLock = nullptr, *m_envLoop = nullptr, *m_arpMode = nullptr, *m_patScale = nullptr, *m_smooth = nullptr, *m_userWave = nullptr, *m_wavePos = nullptr, *m_wavLfo = nullptr, *m_reverbSel = nullptr, *m_reverbMix = nullptr, *m_dlyLfo = nullptr, *m_userLevel = nullptr;
    std::atomic<float> *m_driveShape = nullptr, *m_drivePost = nullptr, *m_envInvert = nullptr, *m_driveTight = nullptr, *m_filterHp = nullptr;
    std::atomic<float> *m_unisonOn = nullptr, *m_unisonVoices = nullptr, *m_unisonSpread = nullptr, *m_stereoSpread = nullptr;
    // S. SPREAD: a stereo widener on the output: the sound and a copy of it a quarter-cycle apart in phase at every
    // frequency (two all-pass chains), added to the left and subtracted from the right
    double m_stXa[4][2] = {}, m_stYa[4][2] = {}, m_stXb[4][2] = {}, m_stYb[4][2] = {};
    double m_stPrev = 0.0, m_stLp = 0.0, m_stEl = 0.0, m_stEr = 0.0, m_stGl = 1.0, m_stGr = 1.0;
    double m_stW = 0.0;
    void widenStereo(float *l, float *r, int n);
    mutable juce::SpinLock m_tableLock;
    std::shared_ptr<const tb303::WaveTable> m_table;
    std::vector<std::shared_ptr<const tb303::WaveTable>> m_retired; // replaced tables, kept alive so a block still reading one is safe
    std::atomic<const tb303::WaveTable *> m_tablePtr{nullptr};
    void setTable(std::shared_ptr<const tb303::WaveTable> t);
    juce::RangedAudioParameter *m_selectParam = nullptr;
    std::atomic<float> *m_genParam[kGenParams] = {nullptr, nullptr, nullptr, nullptr, nullptr};
    float m_genPrev[kGenParams] = {0, 0, 0, 0, 0};
    std::atomic<bool> m_genPrimed{false}; // the first block after prepare / a state load only takes the lane's level as read
    std::atomic<int> m_genRequest{0};
    std::array<std::atomic<bool>, 5> m_genFlash{};
    void handleAsyncUpdate() override;
    int m_polyVoices = 4;
    float m_polyGainNow = 0.6f;
	int m_extraDroneNote[3] = {0, 0, 0};
	bool m_extraDroneValid[3] = {false, false, false};
    int polyVoiceCount() const
    {
        // the ARP plays one note at a time (two with 2 NOTE): while it runs POLY uses just two voices, and the others sleep (saves CPU)
        if (m_arpMode != nullptr && m_arpMode->load() > 0.5f)
            return 2;
        return m_voicesParam ? juce::jlimit(2, 4, 2 + int(m_voicesParam->load() + 0.5f)) : 4;
    }
    float polyGain() const { const int n = polyVoiceCount(); return n >= 4 ? 0.6f : n == 3 ? 0.7f : 0.85f; }
    double timeDivFactor() const
    {
        static constexpr double kF[6] = {0.5, 2.0 / 3.0, 1.0, 1.5, 2.0, 0.25};
        return m_timeDivParam ? kF[juce::jlimit(0, 5, int(m_timeDivParam->load() + 0.5f))] : 1.0;
    }
    tb303::MidiDriver m_polyMidi[4];
    int m_slotNote[4] = {-1, -1, -1, -1};
    // MPE / pitch wheel state (message-handling thread = the audio thread). Channels are 1..16.
    float m_masterBend = 0.0f;                 // semitones, every note
    // TRANSPOSE FROM MIDI: while the internal sequencer runs (CPU ROM loaded, POLY off) a MIDI key does not play the voice; it moves the
    // pattern so that its root is that key. Middle C (note 60) leaves the pattern as written; releasing the key puts it back.
    bool m_seqPlaying = false;                 // the internal sequencer is running (set once per sample)
    float m_xposeSemis = 0.0f;                 // semitones the pattern is moved by right now
    bool m_xposeNote[128] = {};                // notes that were taken as a transposition (so their release is too)
    int m_xposeStack[32] = {};                 // those notes, oldest first: the newest sets the root
    int m_xposeCount = 0;
    void xposePush(int note);
    void xposeRemove(int note);
    float m_chBend[17] = {};                   // semitones, per member channel
    float m_chSlide[17] = {};                  // -1..1 (CC 74 around 64)
    float m_chPress[17] = {};                  // 0..1 (channel pressure)
    int m_noteCh[128] = {};                    // the channel each note last started on (0: none)
    int m_slotCh[4] = {0, 0, 0, 0};            // the channel each POLY voice's note is on
    int m_monoCh = 0;                          // the channel of the note the mono voice is on
    int m_pendingCh = 0;                       // the channel of the note being dealt
    tb303::Controls m_blockControls;           // this block's controls, before the live offsets
    void applyMpe();                           // the live offsets into each voice's controls
    uint32_t m_slotAge[4] = {};
    uint32_t m_polyClock = 0;
    struct Extra {
        tb303::Voice voice;
        bool asleep = true, gate = false;
        int quiet = 0;
        tb303::Voice::Probe from;
    };
    std::array<Extra, 3> m_extra;
    std::vector<float> m_polyTmp;
    void polyNoteOn(int note, int velocity);
    void polyNoteOff(int note);
    void seqSecondSet(int want);
    int m_seqSecNote = -1;
    void polyAllOff();
    void forgetExtraDrone(int from);
    bool harshSource() const; // SMOOTH is on and a source that aliases is running
    tb303::MidiDriver &midi0() { return m_polyOn ? m_polyMidi[0] : m_midi; }
    void updateExtras();
    bool m_droneOn = false;
    // ARP (keys held while the arpeggiator is on are kept here, not sent to the voice; the arp plays them in turn)
    std::atomic<float> m_fileTune[128] = {};
    std::atomic<bool> m_fileLoaded{false};
    std::atomic<float> m_mtsTune[128] = {};    // the DAW's tuning (MIDI Tuning Standard)
    std::atomic<bool> m_mtsOn{false};
    std::atomic<float> *m_microTune = nullptr;
    mutable juce::SpinLock m_tuneNameLock;
    juce::String m_tuneName;
    int m_voiceNote = -1;                      // the note the main voice is playing (for its tuning)
    void handleSysEx(const juce::MidiMessage &m);
    double m_loopPhase = 0.0;                  // ENV LOOP: 0..1 through the current period
    bool m_loopWasGate = false;
    int m_arpHeld[16] = {};                    // held keys, in the order pressed
    int m_arpCount = 0;
    int m_arpPos = -1;                         // where in the run of notes the last step was
    int m_arpDir = 1;                          // 1 up / -1 down, for UP-DOWN
    int m_arpSounding2 = -1;                   // the second note of a two-note step (POLY)
    int m_arpDown = 0;                         // keys physically held (for LATCH)
    bool m_arpLatchWas = false;
    void arpNoteOn(int n);
    void arpNoteOff(int n);
    int m_arpSounding = -1;                    // the note now playing (-1: none)
    double m_arpPhase = 1.0;                   // 0..1 through the current step
    uint32_t m_arpRng = 12345u;
    bool m_arpWasOn = false;
    void arpStep();                            // play the next note of the run
    void arpStop();                            // silence the arp's note
    int arpMode() const { return m_arpMode ? juce::roundToInt(m_arpMode->load()) : 0; }
    int m_droneNote = 36; // the last note played: what DRONE holds (C2 until one is)
    std::atomic<float> *m_tempo, *m_waveform, *m_subLevel, *m_subOctave, *m_subFineTune, *m_subWaveMorph, *m_subSync, *m_sid, *m_sidPw, *m_softSync, *m_subPitchEnv, *m_mode, *m_track, *m_lfoRate, *m_lfoWave, *m_lfoDepth, *m_lfoMode, *m_lfoDest, *m_lfo2Rate, *m_lfo2Depth, *m_lfo2Dest, *m_lfo2Wave, *m_lfo2Mode, *m_sync, *m_fullCutOff, *m_sweepSpeed, *m_accentSweepMode, *m_filterSlope, *m_filterMode, *m_filterType, *m_resonanceRange;
	std::array<std::atomic<float> *, 6> m_trims{};

	tb303::Machine m_machine;
	tb303::Voice m_voice;
	tb303::MidiDriver m_midi;
	bool m_romOk = false;
	lemus::Artwork m_artwork;
	double m_rate = 44100;
	double m_lfoBpm = 120.0;
	int m_lfoBlockSize = 0;
	void processBlockInner(juce::AudioBuffer<float> &, juce::MidiBuffer &);
	static constexpr uint32_t kOscSize = 4096; // the footer scope's ring (a power of two)
	std::array<std::atomic<float>, kOscSize> m_oscRing{};
	std::atomic<uint32_t> m_oscWrite{0};
	int m_oscStride = 4, m_oscCount = 0;
	std::atomic<int> m_modelVersion{kModelVersion}; // set on load (message thread), read by the audio thread
	std::array<float, 8> m_lastCal{}; // the trims, FULL CUT OFF and the model version as last applied
	bool calibrationChanged();

	// Clock generation
	tb303::TempoClock m_clock; // the internal tempo clock and its RUN monostable
	// Idle: once the voice has settled to silence it sleeps (renderVoice), skipping the circuit
	// model and putting out exact zeros, until its lines or controls change. The CPU keeps running.
	bool m_asleep = false, m_voiceGate = false;
	int m_quietSamples = 0;
	tb303::Voice::Probe m_quietFrom;
	tb303::Controls m_lastControls;
	bool m_internalRun = false;
	bool m_powered = true; // POWER SW, on VOLUME
	bool m_hostWasPlaying = false;
	// Host DIN-SYNC state machine. It delays RUN until the firmware can recognize it,
	// schedules the first clock on the current sixteenth, and shapes each clock pulse
	// to the CPU interrupt period. Kept independent of the internal RUN/STOP clock.
	static constexpr double kSyncGap = 1.15, kSyncStop = 3.0;
	static constexpr int kSyncLate = 5;
	bool m_syncRun = false, m_syncClock = false, m_syncLine = false;
	int m_syncSinceRun = 0, m_syncStopLeft = 0;
	int m_runLowSamples = 1 << 20, m_syncLineFor = 1 << 20;
	int64_t m_syncNext = 0;
	double m_syncExpected = 0.0;
	bool m_midiActive = false;
	bool m_linesStale = false; // a session loaded the board: its lines go to the voice
	// The host's MIDI, held back by the latency (kLatencySeconds) until it is due.
	struct HeldMidi {
		int64_t due; // in samples since prepareToPlay
		uint8_t data[3];
		uint8_t size;
	};
	std::array<HeldMidi, 512> m_held{};
	int m_heldFirst = 0, m_heldCount = 0;
	int64_t m_samples = 0; // since prepareToPlay, at the block's start
	int m_latency = 0;

	// UI -> machine queue
	struct KeyEvent {
		int key; // -1 = run toggle
		bool down;
	};
	juce::SpinLock m_queueLock;
	std::vector<KeyEvent> m_queue;
	// RANDOM (all under m_queueLock). The slot is {group, section, pattern}; -2 / -3 in the queue = write / undo.
	int m_selPattern = 0, m_selSection = 0;
	// What the firmware has selected (section*8 + pattern), published by the audio thread; -1 until known.
	std::atomic<int> m_fwSelected{-1};
	std::vector<tb303::Machine::Step> m_randomSteps;
	juce::String m_controlledBy, m_notes;
	mutable juce::SpinLock m_controlLock;
	std::array<int, 3> m_randomSlot{}, m_undoSlot{};
	std::array<uint8_t, 32> m_undoNibbles{};
	bool m_haveUndo = false;
	void applyRandom();
	void applyUndo();
	static juce::String slotName(const std::array<int, 3> &s);

	// Machine -> UI
	mutable juce::SpinLock m_snapLock;
	Snapshot m_snap;

	// Scope capture: a ring of frames per channel, and the block's taps before they go in.
	std::array<std::vector<float>, kScopeChannels> m_scope, m_tap;
	std::atomic<uint32_t> m_scopeWrite{0};
	std::atomic<bool> m_scopeOn{false};

	JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TB303Processor)
};
