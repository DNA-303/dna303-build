// The TB-303 voice board, modelled from the service-notes schematic (docs/circuit.md).
//
// Signal path at the internal rate (4x the host at 44.1/48 kHz): saw core and the Q8 square
// shaper (at twice that again), the input network, the four-capacitor transistor ladder with
// its Q12 input pair and Q22 top pair, the Q21 output amplifier and the resonance feedback
// through the dual pot, then the two-branch VCA input and the BA662 VCA. The control
// circuits (gate conditioning, MEG, VEG, accent switch and sweep, expo converter) run once
// per host sample; the ladder current and VCA bias current are interpolated between.
#include "voice.h"
#include "lfo_divisions.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace tb303 {

namespace {
#if defined(__GNUC__) || defined(__clang__)
#define TB303_INLINE __attribute__((always_inline))
#else
#define TB303_INLINE
#endif

// One solve counted: whether it converged and how many iterations it took.
void tally(SolverStats &st, bool converged, int iterations)
{
	++st.solves;
	if (!converged)
		++st.failures;
	if (iterations > st.maxIterations)
		st.maxIterations = iterations;
}

constexpr double kVt = 0.025693; // thermal voltage at 25 C
constexpr double kV12 = 11.85;   // "+12 V" rail: 5.333 V x (1 + 2.2k/1.8k)
constexpr double kVref = 5.333;  // reference rail
constexpr double kPi = 3.14159265358979323846;

// Two-edge polyBLEP for the SUB square wave. The main VCO already has its own reset
// correction; this keeps the independently phased SUB from aliasing at the upper octaves.
double polyBlep(double phase, double delta)
{
    if (delta <= 0.0)
        return 0.0;
    if (phase < delta) {
        const double t = phase / delta;
        return t + t - t * t - 1.0;
    }
    if (phase > 1.0 - delta) {
        const double t = (phase - 1.0) / delta;
        return t * t + t + t + 1.0;
    }
    return 0.0;
}
// 6581-style 12-bit waveform DAC: an R-2R ladder whose 2R legs are 2.20 R, unterminated as in reSID's 6581 model. Normalised 0..1.
const std::array<float, 4096>& sidDacTable()
{
	static const std::array<float, 4096> table = [] {
		constexpr int bits = 12;
		constexpr double R = 1.0, R2 = 2.20, inf = 1e6;
		double vbit[bits];
		for (int set = 0; set < bits; ++set) {
			double vn = 1.0, rn = inf; // unterminated: bit 0's leg floats
			for (int b = 0; b < set; ++b)
				rn = rn == inf ? R + R2 : R + R2 * rn / (R2 + rn);
			if (rn == inf) rn = R2;
			else { rn = R2 * rn / (R2 + rn); vn = vn * rn / R2; }
			for (int b = set + 1; b < bits; ++b) {
				rn += R;
				const double i = vn / rn;
				rn = R2 * rn / (R2 + rn);
				vn = rn * i;
			}
			vbit[set] = vn;
		}
		double total = 0;
		for (double x : vbit) total += x;
		std::array<float, 4096> t{};
		for (int n = 0; n < 4096; ++n) {
			double sum = 0;
			for (int b = 0; b < bits; ++b)
				if (n & (1 << b)) sum += vbit[b];
			t[size_t(n)] = float(sum / total);
		}
		return t;
	}();
	return table;
}


// Band-limited SUB waveform morph. PolyBLEP corrects the discontinuities at each
// saw, square, and variable-pulse edge while preserving the SUB's independent phase.
// reverse: the waveform is read backwards (SOFT SYNC has turned the slave round). Read backwards, every
// odd-symmetric shape (sine, saw, square) changes sign, the SID triangle (even) does not, and a narrow pulse
// becomes a wide one; the band-limiting then runs forwards on the mirrored phase, so edges stay clean.
double subMorphWave(double phase, double morph, double delta, bool sid = false, bool reverse = false)
{
    if (reverse)
        phase = 1.0 - phase;
    const double rs = reverse ? -1.0 : 1.0;
    phase -= std::floor(phase);
    morph = std::clamp(morph, 0.0, 1.0);
    delta = std::clamp(delta, 0.0, 0.5);

    const double sine = rs * std::sin(2.0 * kPi * phase);

    double saw = 2.0 * phase - 1.0;
    saw -= polyBlep(phase, delta);
    saw *= rs;

    double square = phase < 0.5 ? 1.0 : -1.0;
    square += polyBlep(phase, delta);
    double halfCyclePhase = phase + 0.5;
    halfCyclePhase -= std::floor(halfCyclePhase);
    square -= polyBlep(halfCyclePhase, delta);
    square *= rs;

    double pulseWidth = 0.5 - 0.4 * (morph - 2.0 / 3.0) * 3.0;
    if (reverse)
        pulseWidth = 1.0 - pulseWidth;
    double pulse = phase < pulseWidth ? 1.0 : -1.0;
    double pulseFallPhase = phase - pulseWidth;
    pulseFallPhase -= std::floor(pulseFallPhase);
    pulse += polyBlep(phase, delta);
    pulse -= polyBlep(pulseFallPhase, delta);
    pulse *= rs;

    if (sid) {
        // SID flavour: the triangle (instead of the sine), saw and pulses go through the 12-bit 6581 DAC.
        const auto &dac = sidDacTable();
        const int idx = std::min(int(phase * 4096.0), 4095);
        const int tri11 = phase < 0.5 ? int(phase * 4096.0) : 4095 - int(phase * 4096.0);
        const double tri = 2.0 * double(dac[size_t(std::clamp(tri11 * 2, 0, 4095))]) - 1.0;
        saw = rs * (2.0 * double(dac[size_t(idx)]) - 1.0 - polyBlep(phase, delta));
        if (morph < 1.0 / 3.0)
            return tri + (saw - tri) * (morph * 3.0);
        if (morph < 2.0 / 3.0)
            return saw + (square - saw) * ((morph - 1.0 / 3.0) * 3.0);
        return square + (pulse - square) * ((morph - 2.0 / 3.0) * 3.0);
    }
    if (morph < 1.0 / 3.0)
        return sine + (saw - sine) * (morph * 3.0);
    if (morph < 2.0 / 3.0)
        return saw + (square - saw) * ((morph - 1.0 / 3.0) * 3.0);
    return square + (pulse - square) * ((morph - 2.0 / 3.0) * 3.0);
}

// Digital full scale at the OUTPUT jack: 2.72 V peak puts the unit at the same loudness as
// Roland's own TB-303 software for the same knob settings (mean level over the comparison suite).
constexpr double kFullScaleVolts = 2.72;

// Pot laws. Japanese A (audio) taper: `mid` of the track at mid rotation (15 % nominal), as an
// exponential curve (shape 0) or as the two straight resistive segments carbon pots are made of,
// meeting at mid rotation (shape 1).
double taperA(double x, double mid = 0.15, double shape = 0)
{
	const double s = 1 / mid - 1; // (sqrt(b)-1)/(b-1) = 1/(sqrt(b)+1) = mid
	const double b = s * s;
	x = std::clamp(x, 0.0, 1.0);
	const double curve = (std::pow(b, x) - 1) / (b - 1);
	const double segments = x < 0.5 ? 2 * mid * x : mid + (1 - mid) * (2 * x - 1);
	return curve + shape * (segments - curve);
}
double taperB(double x) { return std::clamp(x, 0.0, 1.0); }

double fmMorphWave(double phase, double morph)
{
    phase -= std::floor(phase);
    morph = std::clamp(morph, 0.0, 1.0);

    const double sine = std::sin(2.0 * kPi * phase);
    const double saw = 2.0 * phase - 1.0;
    const double square = phase < 0.5 ? 1.0 : -1.0;

    const double pulseWidth = 0.5 - 0.4 * (morph - 2.0 / 3.0) * 3.0;
    const double pulse = phase < pulseWidth ? 1.0 : -1.0;

    if (morph < 1.0 / 3.0)
        return sine + (saw - sine) * (morph * 3.0);

    if (morph < 2.0 / 3.0)
        return saw + (square - saw) * ((morph - 1.0 / 3.0) * 3.0);

    return square + (pulse - square) * ((morph - 2.0 / 3.0) * 3.0);
}
double envModExtendedTaper(double x, double mid, double shape)
{
    x = std::clamp(x, 0.0, 1.0);
    if (x <= 0.7)
        return taperA(x, mid, shape);

    const double start = taperA(0.7, mid, shape);
    const double progress = (x - 0.7) / 0.3;
    return start + (1.0 - start) * progress;
}

// Diode current for voltage v (Shockley, with the exponent limited so Newton stays sane).
struct Diode {
	double is, nvt;
	double current(double v) const
	{
		const double a = v / nvt;
		if (a > 40)
			return is * (std::exp(40.0) * (1 + a - 40) - 1);
		return is * (std::exp(a) - 1);
	}
	double slope(double v) const
	{
		const double a = v / nvt;
		return is / nvt * std::exp(std::min(a, 40.0));
	}
	// Voltage across the diode in series with resistance r, driven by voltage v (v = vd + i*r).
	// Counted in st. From a guess under the answer Newton overshoots to v and then comes down
	// about n V_T an iteration: a drive that has just jumped by a few volts takes up to ~40
	// iterations (D24 when an accent starts, 2026-11-16), so the cap is 50.
	double solve(double v, double r, double guess, SolverStats &st) const
	{
		double vd = std::clamp(guess, -1.0, v > 0 ? v : 0.0);
		if (v <= 0)
			return v;
		int i = 0;
		bool converged = false;
		for (; i < 50; ++i) {
			const double f = vd + current(vd) * r - v;
			const double df = 1 + slope(vd) * r;
			const double step = f / df;
			vd -= step;
			if (vd > v)
				vd = v;
			if (std::abs(step) < 1e-9) {
				converged = true;
				break;
			}
		}
		tally(st, converged, converged ? i + 1 : i);
		return vd;
	}
};
constexpr Diode kSignalDiode{4e-9, 1.9 * kVt}; // 1S1588/1N4148 class

// expm1(min(a, 40)): a junction's exp(V/V_T) - 1. Below -40 it is exactly -1 in double, so the
// call is skipped (most junctions here sit far below that while they're off).
double junctionExpm1(double a)
{
	return a < -40 ? -1.0 : std::expm1(std::min(a, 40.0));
}

// (1 + p)^(-1/n) for p >= 0: the binomial series to p^5 while p < 0.02 (relative error under
// 3e-12), otherwise pow.
template <int n>
double rootRecip(double p)
{
	if (p >= 0.02)
		return 1 / std::pow(1 + p, 1.0 / n);
	constexpr double a = -1.0 / n;
	constexpr double c1 = a, c2 = c1 * (a - 1) / 2, c3 = c2 * (a - 2) / 3, c4 = c3 * (a - 3) / 4, c5 = c4 * (a - 4) / 5;
	return 1 + p * (c1 + p * (c2 + p * (c3 + p * (c4 + p * c5))));
}

// A limiter that stays linear almost to +/-lim, with a short knee (transistor stages clip like
// this; tanh compresses too early): v / (1 + (v/lim)^6)^(1/6).
double hardLimit(double v, double lim)
{
	const double r = v / lim, r2 = r * r;
	return v * rootRecip<6>(r2 * r2 * r2);
}

// The same with a sharper knee, for an output that runs into a saturating transistor:
// v / (1 + (v/lim)^16)^(1/16).
double sharpLimit(double v, double lim)
{
	const double r = v / lim, r2 = r * r, r4 = r2 * r2, r8 = r4 * r4;
	return v * rootRecip<16>(r8 * r8);
}

// One-pole high-pass (trapezoidal). y = a*x + b(state) form for implicit loops.
struct HighPass {
	double g = 0, s = 0, ga = 1; // ga = 1/(1+g)
	void set(double fc, double fs)
	{
		g = std::tan(kPi * std::min(fc, 0.45 * fs) / fs);
		ga = 1 / (1 + g);
	}
	double a() const { return ga; }
	double b() const { return -s * ga; }
	double process(double x)
	{
		const double v = (x - s) * g / (1 + g);
		const double lp = v + s;
		s = lp + v;
		return x - lp;
	}
	void commit(double x) { process(x); }
};

// Independent state for alternate ladder sections. The 48 dB mode cascades two four-rung
// sections, each with its own capacitor history and feedback-filter state.
struct AlternateLadderState {
	double u[8] = {};
	double fPrev[8] = {};
	double fPrev2[8] = {};
	HighPass hpInput; // Dedicated bandpass input high-pass state.
	HighPass hpC25, hpC14, hpC15, hpC23;
};
// Independent trapezoidal state for the SEM-inspired two-integrator filter.
struct SemBandpassState {
    double ic1eq = 0.0;
    double ic2eq = 0.0;
};

// One four-pole analogue ladder (OTA or Moog transistor ladder) in normalised volts (V / 2Vt).
// Each stage is linearised about its previous-sample operating point (c = tanh(x)/x) and
// integrated with the trapezoid rule, so the four stages and the feedback path are solved together
// in one step with no unit delay in the loop: the ring frequency is exact at any cutoff.
struct XLadderState {
	double y[4] = {};   // capacitor voltages
	double d[4] = {};   // stage derivatives at the previous step (per unit omega)
	double c[5] = {1, 1, 1, 1, 1}; // saturation gains: c[0] input, c[1..4] stages
	double u = 0;       // input node (signal minus feedback)
	double cf = 1;      // OTA only: the feedback OTA's saturation gain
};

} // namespace

struct Voice::Impl {
	// What the solves did (solver_stats.h); Voice::reset() keeps it.
	SolverStats stats[kSolverCount];

	// ------------------------------------------------------------------ constants
	double fs = 176400, h = 1 / 176400.0; // internal rate
	double fsv = 352800, hv = 1 / 352800.0; // VCO rate (2x internal)
	double fsc = 44100, hc = 1 / 44100.0;   // control rate (host)
	Calibration cal;

	// ------------------------------------------------------------------ CV, slide (§2.2-2.3)
	double vDac = 2.0;  // ladder output
	double vCv = 2.0;   // TP4 (C35 when sliding)

	// ------------------------------------------------------------------ VCO (§3)
	double phase = 0;   // 0..1 through the falling ramp
	double vcoHz = 65.4;
    double subPhase = 0.0; // independent SUB phase, continuously tracks the live VCO frequency
    bool subReverse = false; // SOFT SYNC: the SUB is running backwards (turned round by the main oscillator)
    double fmPhase = 0.0; // Independent phase for filter FM oscillator
    // UNISON: up to six extra saws stacked on the main one, each its own free-running phase (fixed, spread-out starts).
    double uniPhase[6] = {0.13, 0.47, 0.71, 0.29, 0.89, 0.59};
    double uniSubPhase[6] = {0.31, 0.77, 0.05, 0.53, 0.91, 0.19};
    // The sum of the extra copies of a waveform: each has its own free-running phase, detuned symmetrically around the main one
    // (SPREAD sets how far), and wave(phase, step) gives its value (centred on zero, band-limited).
    template <class F>
    double unisonRun(double *phases, int voices, double spread01, double baseHz, F wave)
    {
        const int extras = std::clamp(voices, 1, 7) - 1;
        const double cents = 70.0 * std::pow(std::clamp(spread01, 0.0, 1.0), 1.3);
        const double outer = double((extras + 1) / 2); // how many steps out the farthest copy sits
        double sum = 0.0;
        for (int m = 0; m < extras; ++m) {
            const double pos = (m % 2 == 0 ? -1.0 : 1.0) * double(m / 2 + 1) / outer;
            const double dt = std::min(baseHz * std::exp2(pos * cents / 1200.0) * hv, 0.45);
            double ph = phases[m] + dt;
            ph -= std::floor(ph);
            phases[m] = ph;
            sum += wave(ph, dt);
        }
        return sum;
    }
	unsigned int mutateRng = 0x6D2B79F5u;
	double mutateTimerA = 0.0, mutateTimerB = 0.0, mutateTimerC = 0.0;
	double mutateTargetA = 0.0, mutateTargetB = 0.0, mutateTargetC = 0.0;
	double mutateNoiseA = 0.0, mutateNoiseB = 0.0, mutateNoiseC = 0.0;
	// Saw levels at the Q28 source and the reset time, from a SPICE simulation of the saw core
	// (tools/spice/vco.cir, data-sheet device models): the reset can't charge C33 above the rail
	// less Q27's saturation, D25 and Q25's V_BE, so the top is ~10.85 V, not the 12 V the
	// service notes' scope sketch is labelled with. The bottom (5.3-6.1 V across the parts'
	// spread) and the ~1 us reset come from the same simulation.
	static constexpr double kSawTop = 10.85, kSawBottom = 5.6;
	static constexpr double kResetSec = 1e-6; // reset time (adds to the period)

	// Q8 square shaper (§3.5): states V_E (C11), q = C10 voltage; solved node voltages.
	double q8Ve = 8.6, q8Q = 0, q8Vb = 8.0, q8Vc = 5.4;
	double c17 = 0; // VCF input coupling state (C17), relative to the bias node

	// 2x -> 1x half-band for the VCO output
	Decimator vcoDown;
	float vcoBuf[2] = {};

	// ------------------------------------------------------------------ VCF (§4)
	double u[4] = {0, 0, 0, 0}; // ladder cap voltages C18, C19, C24, C26
	double T[5] = {0, 0, 0, 0, 0};
	double xPrev = 0;
	double fPrev[4] = {0, 0, 0, 0};
	double fPrev2[4] = {0, 0, 0, 0}; // the step before's, for the Newton start
	bool ladderCold = false; // the 303 ladder was left out and must restart from rest
	double ifPrev = 10e-6, ifNow = 10e-6; // ladder current, interpolated per sample
	double lnIfPrev = std::log(10e-6), lnIfNow = std::log(10e-6); // and its log (render interpolates that)
	HighPass hpC25;  // ladder top -> Q21 bases (in loop)
	HighPass hpC14;  // Q19 -> VCF OUT
	HighPass hpC15;  // pot wiper -> Q18
	HighPass hpC23;  // Q18 -> R97/R98 (in loop)
	double resWiper = 0; // loaded VR4-A wiper fraction
	double ampGain = 5.94; // Q21 into R110, through Q19 (V per unit tanh)
    double devilfishFeedback = 1.0;
	double loopFollower = 0.966; // R67 into Q18's input, and Q18's gain (feedback only)
	double rLoad = 38e3;   // differential input resistance of Q21: 2 x (100k || r_pi)
	double vcfOut = 0, vcfWiper = 0;
	AlternateLadderState ladder12, ladder48, ladder48b, ladderBP;
	// Optional filter types (0 = the 303 diode ladder above, 1 = OTA ladder, 2 = Moog ladder).
	XLadderState xl[2][2]; // [type-1][cascade]
	int filterTypeActive = 0, filterTypeFrom = 0, filterTypeTransitionRemaining = 0;
	double xResSmooth = 0.0;
	bool xResInit = false;
	// Passband gain trims so every type sits at the loudness of the 303 low-pass at zero resonance
	// (measured in tools/ / the test harness, see the delivery notes).
	double smoothFs = 0, smoothCoef = 0; // the 5 ms smoother's coefficient for this rate (computed once)
	double smooth5ms(double fs)
	{
		if (smoothFs != fs) {
			smoothFs = fs;
			smoothCoef = -std::expm1(-1.0 / (0.005 * fs));
		}
		return smoothCoef;
	}
	static inline double kOtaGain = 53.7, kMoogGain = 53.7, kXFc = 1.0, kOtaRange = 1.5;
	static inline double kOtaResScale = 1.10, kMoogResScale = 1.33;
	// Loudness: measured with a saw through the 303 low-pass and through each ladder (RMS over cutoffs
	// 300-5000 Hz). The ladders keep more level as RESONANCE rises than the diode ladder does, so
	// they are brought down by this many dB at the shaped resonance r (0..1).
	static double xTrim(double r)
	{
		static const double rn[] = {0.0, 0.05, 0.1, 0.2, 0.3, 0.4, 0.5, 0.63, 0.8, 0.9, 1.0, 1.6};
		static const double db[] = {2.0, 3.6, 4.8, 6.4, 7.9, 9.0, 9.8, 10.4, 10.7, 11.0, 11.5, 11.5};
		r = std::clamp(r, 0.0, 1.6);
		int i = 0;
		while (i < 10 && r > rn[i + 1])
			++i;
		const double t = (r - rn[i]) / (rn[i + 1] - rn[i]);
		return std::exp(-(db[i] + (db[i + 1] - db[i]) * t) * 0.11512925464970229);
	}
	static constexpr double kBandpassGain = 40.0;
	static constexpr double kSemGain = 16.0;
	static constexpr double kHpGain = 8.0; // HP: unity above the cutoff, in the level the low-pass has in its passband
	SemBandpassState semBP;
	SemBandpassState hpS; // the HP mode (filter mode 3)
	SemBandpassState bpStageA, bpStageB; // BP mode: two cascaded symmetric 2-pole band-passes
	double semResonanceSmooth = 0.0;
	bool semResonanceInitialized = false;
	int filterSlopeActive = 1, filterSlopeFrom = 1;
	int filterSlopeTransitionRemaining = 0;
	int filterModeActive = 0, filterModeFrom = 0;
	int filterModeTransitionRemaining = 0;

	// ------------------------------------------------------------------ control circuits
	// GATE_INT (Q36/C72, §2.4): v = C72 voltage (V_EB of Q36)
	double c72 = 0, gateInt = 0; // C72 voltage = Q36's V_EB
	// Q36 (2SA733): I_S and beta from the data sheet, saturation with beta_R 5, base resistance
	// as in the SPICE models (tools/spice/models-datasheet.lib); q36Veb is the intrinsic V_EB.
	double q36Is = 3.3e-14, q36Beta = 300, q36Sat = 1 / 6.0, q36Rb = 50, q36Veb = 0;
	// C54 (the Q38 one-shot's coupling cap, from Q37's collector): its voltage. After the gate,
	// Q37's collector rises and C54 charges through R143 from Q36's base, which keeps Q36 on
	// for a little longer.
	double c54 = 0.03 - 11.85;
	bool gateIn = false, gateWas = false;
	double pulse = 0; // Q38 one-shot, seconds remaining
	double pulseSec = 1.3e-3;
	double vb32 = 0, iB32 = 0; // Q32's base (C41) and base current
	bool oneShot = false;       // the Q38 pulse is on this step
	// MEG (§5.1-5.2)
	double c62 = 0, meg = 0;
	// accent latch and the accent paths (§5.3, §5.5, §6.4)
	bool accent = false;

	// Independent auxiliary one-shot envelope.
	double auxEnv = 0.0;
	double auxEnvVelocity = 1.0;
	double midiVelocity = 1.0;
	bool midiVelocityActive = false;
	bool auxEnvActive = false;
	bool auxEnvDecaying = false;
	// ENV 2: the same kind of one-shot envelope, routed by its own menu
	double env2 = 0.0;
	bool env2Active = false, env2Decaying = false;
	double vAcc = 0, c36 = 0, iAcc = 0, c13 = 3.19, iD24 = 0, vdD24 = 0, vdD27 = 0.5;
	double sweepWiper = 3.27;
	// VEG (§6.2)
	double c42 = 11.5, iVeg = 0;
	double softAttackGain = 1.0;
	double softAttackElapsed = 0.0;
	bool softAttackWaiting = false;
	bool softAttackActive = false;
	double softAttackFrom = 0.0;  // the gain a retrigger ducks down from
	double vegPeakEver = 0.0;     // the largest VEG current seen, to tell a note still sounding from silence
	double iE31 = 0, iB31 = 0, q31Ve = 0.6, vdD35 = 0.5; // Q31: emitter and base currents, V_E
	double vdD36 = 0.5; // D36's drop, the last step's (the C41 solve starts its diode there)
	double iAbcPrev = 0, iAbcNow = 0, iAbcPeak = 0;
	// DECLICK: the 303's VCA opens and shuts in well under a millisecond (Q31 from GATE through 2.2k), so a note
	// starting or stopping away from the wave's zero is a click. DECLICK rounds the VCA current's edges instead:
	// up over ~0.7 ms, down over ~1.5 ms. The VEG's own decay (hundreds of ms) is far too slow to be touched.
	double dcIabc = 0, dcH = -1, dcUp = 1, dcDown = 1;
	double declickVca(double i)
	{
		if (dcH != h) { dcH = h; dcUp = 1.0 - std::exp(-h / 0.0007); dcDown = 1.0 - std::exp(-h / 0.0015); }
		dcIabc += (i - dcIabc) * (i > dcIabc ? dcUp : dcDown);
		return dcIabc;
	}
	double iAttPrev = 0, iAttNow = 0, attLevel = 0, attPeak = 0, attNotePeak = 0;
	bool attGate = false;
	double vfLevel = 0, vfPeak = 0, vfNotePeak = 0; bool vfGate = false;
	double vcaReleasePrev = 0.0;
	double vcaReleaseCurrent = 0.0;
	bool vcaReleaseActive = false;
	// cutoff / expo (§4.5)
	// Node E: Q9's emitter (2SA733 follower, base at 2.667 V from R64/R65). It sinks the converter's
	// currents, so it moves with them: ~3.22 V at rest, ~40 mV higher at the top of an env-mod
	// sweep, while C13 (accent sweep) holds its voltage (SPICE: tools/spice/env.cir).
	double nodeE = 3.225;
	static constexpr double kQ9Is = 3.3e-14, kQ9Beta = 300;
	static double nodeEFor(double iE9)
	{
		iE9 = std::max(iE9, 1e-9);
		return kVref / 2 - iE9 / (kQ9Beta + 1) * 5e3 + kVt * std::log(iE9 / kQ9Is + 1);
	}
	double tm3 = 106e3; // calibrated in calibrate()
	// A pot's taper, kept for its last knob position (controlStep needs three, several times).
	struct Taper {
		double x = -1, mid = 0, shape = 0, value = 0;
		double operator()(double knob, double m, double s)
		{
			if (knob != x || m != mid || s != shape) {
				x = knob;
				mid = m;
				shape = s;
				value = taperA(knob, m, s);
			}
			return value;
		}
	};
	Taper cutoffTaper, envModTaper, decayTaper;
	// The env-mod pot's extended taper, likewise kept for its last knob position (it was worked out,
	// with a pow, at every internal sample).
	struct ExtTaper {
		double x = -1, mid = 0, shape = 0, value = 0;
		double operator()(double knob, double m, double s)
		{
			if (knob != x || m != mid || s != shape) {
				x = knob;
				mid = m;
				shape = s;
				value = envModExtendedTaper(knob, m, s);
			}
			return value;
		}
	};
	ExtTaper envModExtTaper;
	double vSum = 3.27, vR71 = 0, iE10 = 0;
	double ladderK = 1; // I_S11/I_S10 (absorbed into TM3)

	// ------------------------------------------------------------------ VCA / output (§6-7)
	double c21 = 0, c22 = 0; // VCA input coupling caps (relative)
	// The BA662's input noise (Calibration::vcaNoiseNv): Gaussian, from a fixed seed (renders repeat).
	uint64_t noiseState = 0x9E3779B97F4A7C15ull;
	double noiseSigma = 0; // volts per sample at the internal rate
	double gaussian()
	{
		// xorshift64*, then Box-Muller (one of the pair).
		auto next = [this] {
			noiseState ^= noiseState >> 12;
			noiseState ^= noiseState << 25;
			noiseState ^= noiseState >> 27;
			return double((noiseState * 0x2545F4914F6CDD1Dull) >> 11) * (1.0 / 9007199254740992.0);
		};
		const double u1 = std::max(next(), 1e-300), u2 = next();
		return std::sqrt(-2 * std::log(u1)) * std::cos(2 * kPi * u2);
	}
	HighPass hpOut;          // C38/C59/C56 DC blocking
	double vcaOut = 0;

	// ------------------------------------------------------------------ setup
	void setRates(double internal, double host)
	{
		fs = internal;
		h = 1 / fs;
		fsv = 2 * fs;
		hv = 1 / fsv;
		fsc = host;
		hc = 1 / fsc;
		vcoDown.setStages(1);
		hpC14.set(1 / (2 * kPi * 1e-6 * 50e3), fs);           // 3.2 Hz
		hpC15.set(1 / (2 * kPi * 1e-6 * 98e3), fs);           // 1.6 Hz
		hpC23.set(1 / (2 * kPi * 1e-6 * 12.2e3), fs);         // 13 Hz
		for (AlternateLadderState *s : {&ladder12, &ladder48, &ladder48b, &ladderBP}) {
			s->hpC14.set(1 / (2 * kPi * 1e-6 * 50e3), fs);
			s->hpC15.set(1 / (2 * kPi * 1e-6 * 98e3), fs);
			s->hpC23.set(1 / (2 * kPi * 1e-6 * 12.2e3), fs);
		}
		hpOut.set(3.2, fs);
		applyCalibration();
	}

	// The same circuit, carried on at another rate: the capacitors keep their volts; what was worked out for the old rate
	// is worked out again, and the half-band filter after the VCO is refilled with the level it was at.
	void changeRate(double internal, double host)
	{
		const float level = vcoBuf[1];
		setRates(internal, host);
		const float flat[2] = {level, level};
		for (int i = 0; i < 64; ++i)
			vcoDown.process(flat);
		rampCv = -1e9;
		std::copy(fPrev, fPrev + 4, fPrev2);
		for (AlternateLadderState *s : {&ladder12, &ladder48, &ladder48b, &ladderBP})
			std::copy(s->fPrev, s->fPrev + 8, s->fPrev2);
	}

	void applyCalibration()
	{
		// C25/C27 0.1 uF into R113/R114 100k in parallel with Q21's r_pi = beta/g_m.
		const double iSide = cal.q21TailmA * 1e-3 / 2;
		const double rpi = cal.q21Beta * kVt / iSide;
		const double req = 1 / (1 / 100e3 + 1 / rpi);
		hpC25.set(1 / (2 * kPi * 0.1e-6 * req), fs);
		for (AlternateLadderState *s : {&ladder12, &ladder48, &ladder48b, &ladderBP})
			s->hpC25.set(1 / (2 * kPi * 0.1e-6 * req), fs);
		rLoad = 2 * req;
		// The real stages lose a little of the ideal gain (SPICE of the schematic, tools/spice/
		// vcf.cir): Q21's output resistance (Early voltage ~100 V) and Q19's input in parallel with
		// R110, then the Q19 and Q18 emitter followers (0.994 and 0.989 at their ~0.5 mA), and R67
		// 2.2k into Q18's ~94k input (0.977). Together ~10 %: without it the resonance loop runs
		// hot and self-oscillates where the circuit doesn't. SPICE then gives the Q21 stage another
		// 2.5 % less gain than this, flat across cutoff: the passband level (0.2 dB) and the ring's
		// decay at full resonance (every cutoff) both match with it; its source isn't pinned down.
		noiseSigma = cal.vcaNoiseNv * 1e-9 * std::sqrt(fs / 2);
		const double rCollector = 1 / (1 / 22e3 + iSide / 100.0 + 1 / 2.4e6);
		ampGain = rCollector * iSide * 0.994 * 0.975;
		loopFollower = 0.989 * 0.977;
		calibrateTm3();
	}

	// The ring at full CUT OFF at rest (env mod, MEG and accent at 0, C13 at the summing node:
	// the state calibrateTm3 sets TM3 in), with node E solved for the currents it sinks there.
	double fullCutOffRingHz()
	{
		double i = 0;
		for (int it = 0; it < 30; ++it) {
			double vth, rth;
			envModThevenin(0, 0, vth, rth);
			const double g5 = 1 / (rth + 220e3), g71 = 1 / 2.2e3;
			const double vs = (vth * g5 + nodeE * g71) / (g5 + g71);
			const double v71 = vs - nodeE;
			i = ladderK * ladderCurrent(1.0, v71);
			double vth3, rth3, ra3;
			cutoffPot(1.0, vth3, rth3, &ra3);
			const double iE10 = i / std::exp(std::min(v71 / kVt, 30.0));
			const double i63 = (vth - vs) / (rth + 220e3);
			const double raE = 10e3 + 50e3 * envModExtendedTaper(0, envModMid(), cal.taperAShape) + 1;
			nodeE = nodeEFor((vth3 - (iE10 + i / 300) * rth3 - nodeE) / ra3 + iE10 + (vth - i63 * rth - nodeE) / raE +
			                 (vs - nodeE) / 2.2e3 + i);
		}
		const double iMax = cal.ladderIMax;
		return ringHzForCurrent(i / std::sqrt(1 + (i / iMax) * (i / iMax)));
	}

	// ------------------------------------------------------------------ helpers
	// Ladder ring frequency for tail current I (Hz): self-oscillation sits at w_z/sqrt(2) with
	// w_z = I/(4 V_T C) for the 33 nF stages; the 18 nF bottom cap moves it by ~2 %.
	static double ringHzForCurrent(double i) { return 0.692 * i / (2 * kVt * 33e-9) / (2 * kPi); }

	// Ladder current from the expo converter (§4.5). The cutoff pot (Thevenin vth, rth) drives
	// I_E10 through R73 + TM3 into the reference node, one V_BE11 above node E; Q11 multiplies
	// it by exp(V_R71/V_T). V_BE11 follows the ladder current (about 90 mV between 1 and 40 uA),
	// which takes headroom from the pot at high currents, as a SPICE simulation of the converter
	// shows (tools/spice/env.cir). Solved by Newton on the ladder current.
	static constexpr double kQ11Is = 3.3e-14; // 2SC945: V_BE 0.62 V at 1 mA (data sheet)
	void cutoffPot(double knob, double &vth, double &rth, double *raOut = nullptr)
	{
		const double t = cutoffTaper(knob, cal.cutoffTaperMid > 0 ? cal.cutoffTaperMid : cal.taperAMid, cal.taperAShape);
		const double ra = 10e3 + 50e3 * t + 1; // R47 + pin1..wiper
		const double rb = 50e3 * (1 - t) + 1;
		vth = nodeE + (kV12 - nodeE) * ra / (ra + rb);
		rth = ra * rb / (ra + rb);
		if (raOut != nullptr)
			*raOut = ra;
	}
	double ladderCurrent(double knob, double vR71)
	{
		double vth, rth;
		cutoffPot(knob, vth, rth);
		const double r = rth + 100e3 + tm3;
		const double a = std::exp(std::min(vR71 / kVt, 30.0));
		double x = std::max(1e-12, a * (vth - nodeE - 0.52) / r);
		// The pot's current feeds Q10's emitter and Q11's base (I/beta): x = a (I_pot - x/beta).
		constexpr double beta11 = 300;
		int it = 0;
		bool converged = false;
		for (; it < 40; ++it) {
			const double g = x - a * ((vth - nodeE - kVt * std::log(x / kQ11Is)) / r - x / beta11);
			const double dg = 1 + a * (kVt / (x * r) + 1 / beta11);
			const double nx = std::max(1e-12, x - g / dg);
			const bool done = std::abs(nx - x) < 1e-6 * x;
			x = nx;
			if (done) {
				converged = true;
				break;
			}
		}
		tally(stats[kSolverExpo], converged, converged ? it + 1 : it);
		return x;
	}

	double envModMid() const { return cal.envModTaperMid > 0 ? cal.envModTaperMid : cal.taperAMid; }
	// Env-mod pot wiper Thevenin (§4.5): pin 3 = MEG, pin 1 via R61 10k to node E.
	void envModThevenin(double knob, double vMeg, double &vth, double &rth)
	{
		const double t = envModExtTaper(knob, envModMid(), cal.taperAShape);
		const double ra = 10e3 + 50e3 * t + 1;
		const double rb = 50e3 * (1 - t) + 1;
		vth = nodeE + (vMeg - nodeE) * ra / (ra + rb);
		rth = ra * rb / (ra + rb);
	}

	void calibrateTm3()
	{
		// TM3 is set so that the ring at cutoff centre, resonance max, env mod/decay/accent
		// minimum, sits at cal.vcfRingHz. At rest MEG = 0 and C13 sits at the summing node.
		// Node E depends on the currents TM3 sets: iterate to the rest state.
		const double target = cal.vcfRingHz * 2 * kPi * 2 * kVt * 33e-9 / 0.692;
		for (int it = 0; it < 20; ++it) {
			double vth, rth;
			envModThevenin(0, 0, vth, rth);
			const double vs = (vth / (rth + 220e3) + nodeE / 2.2e3) / (1 / (rth + 220e3) + 1 / 2.2e3);
			const double factor = std::exp((vs - nodeE) / kVt);
			// Solve for tm3: target = factor * (vth3 - E - V_BE11(target))/(rth3 + 100k + tm3)
			// CUT OFF at its dial's centre, as the service notes set it.
			const double centre = std::clamp((0.5 - cal.cutoffDialLow) / (cal.cutoffDialHigh - cal.cutoffDialLow), 0.0, 1.0);
			double vth3, rth3, ra3;
			cutoffPot(centre, vth3, rth3, &ra3);
			const double vbe11 = kVt * std::log(target / kQ11Is);
			tm3 = std::max(0.0, factor * (vth3 - nodeE - vbe11) / target - rth3 - 100e3);
			const double iE10 = target / factor;
			const double i63 = (vth - vs) / (rth + 220e3);
			const double iE9 = (vth3 - iE10 * rth3 - nodeE) / ra3 + iE10 + (vth - i63 * rth - nodeE) / (10e3 + 1) +
			                   (vs - nodeE) / 2.2e3 + target;
			nodeE = nodeEFor(iE9);
		}
	}

	// ------------------------------------------------------------------ control step
	// Runs once per host sample: gate conditioning, MEG, accent, VEG, expo converter.
	void controlStep(const Controls &k, const CpuLines &lines, bool retrigger)
	{
		pinTolerance = k.lite ? 1e-9 : 1e-11;
		const double dt = hc;
		const double mutateAmount = std::clamp(k.mutate, 0.0, 1.0);
		if (mutateAmount > 0.0) {
			auto nextMutateRandom = [this]() {
				mutateRng ^= mutateRng << 13;
				mutateRng ^= mutateRng >> 17;
				mutateRng ^= mutateRng << 5;
				return (static_cast<double>(mutateRng & 0x00FFFFFFu) / 8388607.5) - 1.0;
			};

			mutateTimerA += dt;
			mutateTimerB += dt;
			mutateTimerC += dt;
			if (mutateTimerA >= 0.73) { mutateTimerA -= 0.73; mutateTargetA = nextMutateRandom(); }
			if (mutateTimerB >= 1.13) { mutateTimerB -= 1.13; mutateTargetB = nextMutateRandom(); }
			if (mutateTimerC >= 1.71) { mutateTimerC -= 1.71; mutateTargetC = nextMutateRandom(); }

			const double mutateSlew = std::min(1.0, dt * 2.2);
			mutateNoiseA += mutateSlew * (mutateTargetA - mutateNoiseA);
			mutateNoiseB += mutateSlew * (mutateTargetB - mutateNoiseB);
			mutateNoiseC += mutateSlew * (mutateTargetC - mutateNoiseC);
		}

		const double mutateWave = 0.70 * mutateNoiseA + 0.20 * mutateNoiseB + 0.10 * mutateNoiseC;
		const double mutateEnvWave = 0.20 * mutateNoiseA + 0.60 * mutateNoiseB + 0.20 * mutateNoiseC;
		const double mutateCutoff = mutateAmount > 0.0
			? std::clamp(k.cutoff + 0.20 * mutateAmount * mutateWave, 0.0, 1.0)
			: k.cutoff;
		const double mutateEnvMod = mutateAmount > 0.0
			? std::clamp(k.envMod + 0.25 * mutateAmount * mutateEnvWave, 0.0, 1.0)
			: k.envMod;

		// --- CV and slide: C35 tracks the ladder through 100k while SLIDE is high.
		vDac = (lines.note - 12) / 12.0;
		// (the slide filter itself runs at the internal rate, see vcoSample)

		// --- Gate input (Q37) and the Q38 one-shot on each rising edge.
		const bool g = lines.gate && !retrigger;
		const bool gateRise = g && !gateWas;
		const bool gateFall = !g && gateWas;
		if (gateRise) {
			pulse = pulseSec;
			// UNISON: every new note starts its stacked voices from the same spread-out phases, so each note attacks alike
			// instead of with whatever phases the last note left running (a slid note, with no gate edge, keeps flowing).
			static constexpr double kUniStart[6] = {0.13, 0.47, 0.71, 0.29, 0.89, 0.59}, kUniSubStart[6] = {0.31, 0.77, 0.05, 0.53, 0.91, 0.19};
			for (int u = 0; u < 6; ++u) {
				uniPhase[u] = kUniStart[u];
				uniSubPhase[u] = kUniSubStart[u];
			}
		}
		gateWas = g;
		gateIn = g;
		accent = lines.accent;

		// SOFT ATTACK shapes only the non-accented VEG contribution to the VCA.
		const bool softAttackTrigger = gateRise || retrigger;
		if (softAttackTrigger) {
			if (!accent && k.softAttack > 0.0 && softAttackGain > 0.0 && iVeg > 0.03 * vegPeakEver) {
				// the last note is still sounding: duck its level to zero over a millisecond or two
				// rather than cutting it (that cut was a click), then rise as usual
				softAttackFrom = softAttackGain;
				softAttackElapsed = -0.0015;
				softAttackWaiting = false;
				softAttackActive = true;
			} else {
				softAttackGain = (accent || k.softAttack <= 0.0) ? 1.0 : 0.0;
				softAttackElapsed = 0.0;
				softAttackWaiting = !accent && k.softAttack > 0.0;
				softAttackActive = false;
			}
		}

		// Independent auxiliary one-shot envelope.
		const bool auxTrigger = gateRise || retrigger;
		if (auxTrigger) {
			auxEnv = 0.0;
			auxEnvActive = true;
			auxEnvDecaying = false;
		}
		if (auxEnvActive) {
			if (!auxEnvDecaying) {
				const double attackSeconds = 0.001 +
					1.499 * std::pow(std::clamp(k.auxAttack, 0.0, 1.0), 2.0);
				auxEnv = std::min(1.0, auxEnv + dt / attackSeconds);
				if (auxEnv >= 1.0)
					auxEnvDecaying = true;
			} else {
				const double decaySeconds = 0.020 +
					5.980 * std::pow(std::clamp(k.auxDecay, 0.0, 1.0), 2.0);
				auxEnv *= std::exp(-dt / decaySeconds);
				if (auxEnv < 1.0e-5) {
					auxEnv = 0.0;
					auxEnvActive = false;
				}
			}
		}
		// ENV 2: attack 1 ms to 1.5 s, decay 20 ms to 6 s, as the aux envelope; idle while its depth is zero
		if (k.env2Depth != 0.0) {
			if (auxTrigger) { env2 = 0.0; env2Active = true; env2Decaying = false; }
			if (env2Active) {
				if (!env2Decaying) {
					env2 = std::min(1.0, env2 + dt / (0.001 + 1.499 * std::pow(std::clamp(k.env2Attack, 0.0, 1.0), 2.0)));
					if (env2 >= 1.0) env2Decaying = true;
				} else {
					env2 *= std::exp(-dt / (0.020 + 5.980 * std::pow(std::clamp(k.env2Decay, 0.0, 1.0), 2.0)));
					if (env2 < 1.0e-5) { env2 = 0.0; env2Active = false; }
				}
			}
		} else {
			env2 = 0.0; env2Active = false;
		}

		// --- GATE_INT (§2.4): Q37 pulls Q36's base down through R143 10k against R142 10k,
		// with C72 10 uF from base to the rail. C72's voltage is Q36's intrinsic V_EB plus the
		// drops across R147 22 R (emitter) and the base resistance: it takes ~5 ms to reach
		// turn-on (the note-start delay). After the gate Q36 stays saturated for a few ms while
		// C72 bleeds through R142, then the collector (R145 10k) falls away, slowed by R147's
		// degeneration: ~15 ms to 10 %, as a SPICE simulation of the circuit gives
		// (tools/spice/env.cir) and Whittle measured.
		{
			const int sub = 4;
			const double h = dt / sub;
			const double c54Gate = 1 - std::exp(-h / (20e3 * 0.047e-6));
			// Saturated once its collector reaches the rail: R145's current plus what the VEG
			// supply draws through D35.
			const double iSat = (kV12 - 0.1) / 10e3 + iE31;
			for (int k = 0; k < sub; ++k) {
				// Intrinsic V_EB v from c72 = v + R147 i_E + r_b i_B (Newton).
				double v = q36Veb, iC = 0, iB = 0, diB = 0, dr = 1;
				int it = 0;
				bool converged = false;
				for (; it < 30; ++it) {
					const double iF = q36Is * std::exp(std::min(v, 0.95) / kVt);
					const double dF = iF / kVt;
					const bool sat = iF > iSat;
					iC = sat ? iSat : iF;
					iB = iF / q36Beta + (sat ? (iF - iSat) * q36Sat : 0.0);
					diB = dF * (1 / q36Beta + (sat ? q36Sat : 0.0));
					const double diC = sat ? 0.0 : dF;
					const double r = v + 22.0 * (iC + iB) + q36Rb * iB - c72;
					dr = 1 + 22.0 * (diC + diB) + q36Rb * diB;
					const double step = std::clamp(r / dr, -0.05, 0.05);
					v -= step;
					if (std::abs(step) < 1e-10) {
						converged = true;
						break;
					}
				}
				tally(stats[kSolverGate], converged, converged ? it + 1 : it);
				q36Veb = v;
				// C72: R143 charges it while the gate is on; R142 and the base current discharge
				// it (backward Euler, linearised through the junction). Q37 saturates at ~30 mV.
				// With the gate off, R143 carries C54's charging current instead: from Q36's base
				// through R143, C54 and R148 + R149 (20k) to the rail, until C54 has charged.
				double i143;
				if (gateIn) {
					i143 = (kV12 - c72 - 0.03) / 10e3;
					c54 += ((0.03 - kV12) - c54) * c54Gate;
				} else {
					i143 = std::max(0.0, (kV12 - c72 - kV12 - c54) / 30e3);
					c54 += h * i143 / 0.047e-6;
				}
				const double g = diB / dr + 1 / 10e3 + (gateIn ? 1 / 10e3 : 0.0);
				const double f = i143 - c72 / 10e3 - iB;
				c72 += h * f / (10e-6 + h * g);
				c72 = std::max(0.0, c72);
				// R145 10k carries the collector current less what the VEG supply draws (D35).
				gateInt = std::clamp((iC - iE31) * 10e3, 0.0, kV12 - 0.1);
			}
		}

		// --- MEG: C62 charged through D37 + R152 100R during the pulse, discharged through
		// R138 68k + DECAY (1M A, shorted on accent) into the D28/D27/D26 string.
        // --- MEG: C62 charged through D37 + R152 100R during the pulse, discharged through
        // R138 68k + DECAY (1M A, shorted on accent) into the D28/D27/D26 string.
        const double normalDecayResistance =
            68e3 + cal.decayPotOhms *
            decayTaper(k.decay, cal.decayTaperMid, cal.decayTaperShape);

        const double accentDecayResistance =
            68e3 + cal.decayPotOhms *
            decayTaper(k.accentDecay, cal.decayTaperMid, cal.decayTaperShape);

        const double rDecay = accent ? accentDecayResistance : normalDecayResistance;
		const double c62F = cal.megCapUF * 1e-6;
		oneShot = pulse > 0;
		if (pulse > 0) {
			const double vTop = kV12 - 0.05 - 0.6; // Q38 saturated, D37
			const double tau = 100 * c62F;
			c62 = vTop - (vTop - c62) * std::exp(-dt / tau);
			pulse -= dt;
		}
		{
			// Implicit step of C62 discharging into R and the diode string. With i = 0 the string
			// stands at vStr0; while C62 is below that, every iteration gives i = 0 again. Four damped
			// fixed-point steps, a fixed count, not iterated to convergence: they leave the current
			// 2-5 % under the string's own solution over most of the MEG's fall (C62 above ~3 V), so
			// the MEG falls a few % slower than the circuit would. The unit's DECAY and MEG were fitted
			// with them (docs/model.md); converging it changes the sound (docs/improvements.md).
			static const double vStr0 = kSignalDiode.nvt * std::log1p(0.19e-3 / kSignalDiode.is);
			double i = 0;
			for (int it = 0; it < 4 && c62 > vStr0; ++it) {
				const double vStr = it == 0 ? vStr0
				                            : 2 * kSignalDiode.nvt * std::log1p(i / kSignalDiode.is) +
				                                  kSignalDiode.nvt * std::log1p((i + 0.19e-3) / kSignalDiode.is);
				const double inew = std::max(0.0, (c62 - vStr) / rDecay);
				i = 0.5 * (i + inew);
			}
			c62 -= i * dt / c62F;
			c62 = std::max(c62, 0.0);
		}
		// Darlington Q41/Q40 into the Q39 current sink: two V_BE below, never below 0 V.
		meg = std::max(0.0, c62 - 1.25) * (cal.megPeakV / (kV12 - 0.05 - 0.6 - 1.25));

		// --- Accent switch IC12-A into VR7 (50k B, pin 1 to ground). With the switch open the
		// pot's top floats and the wiper sits on up to 50k to ground.
		const double x7 = taperB(k.accent);
        const double vth7 = (accent && k.accentSweepMode != 0) ? meg * x7 : 0.0;
		const double rth7 = accent ? 50e3 * x7 * (1 - x7) + 200 : 50e3 * x7 + 1;

		// --- Accent sweep network as seen through D24: R46 47k -> VR4-B (50k B, same shaft
		// as RESONANCE) -> C13 1 uF; wiper -> R72 100k -> summing node. C13 enters as its
		// backward-Euler companion, so the network is a Thevenin source v0 behind rtot.
        const bool accentSweepEnabled = k.accentSweepMode != 0;
		const double w = taperB(k.resonance);
		const double r1w = cal.vr4bOhms * w + 10, rwc = cal.vr4bOhms * (1 - w) + 10;
        const double gwc = 1 / rwc;
        const double g72 = accentSweepEnabled ? 1 / cal.r72Ohms : 0.0;
        const double sweepCapScale = k.sweepSpeed == 0 ? 0.5 :
                                    k.sweepSpeed == 2 ? 2.0 : 1.0;
        const double sweepCap = cal.c13UF * sweepCapScale;
        const double gcap = sweepCap * 1e-6 / dt;
		const double gc = gwc * gcap / (gwc + gcap);

		const double v0 = (gc * c13 + g72 * vSum) / (gc + g72);
		const double rtot = 47e3 + r1w + 1 / (gc + g72);

		// --- Solve the VR7 wiper node: source (vth7, rth7) feeding R119 47k to C36 and the
		// D24 path, by Newton on its voltage (an explicit update is unstable at full ACCENT).
		{
			double v = vAcc;
			int it = 0;
			bool converged = false;
			for (; it < 8; ++it) {
				const double drive = v - v0;
				double id = 0, did = 0;
				if (drive > 0) {
					vdD24 = kSignalDiode.solve(drive, rtot, vdD24, stats[kSolverD24]);
					id = std::max(0.0, (drive - vdD24) / rtot);
					const double rd = kSignalDiode.nvt / (id + kSignalDiode.is);
					did = 1 / (rtot + rd);
				}
				const double f = (vth7 - v) / rth7 - (v - c36) / 47e3 - id;
				const double df = -1 / rth7 - 1 / 47e3 - did;
				const double step = f / df;
				v -= step;
				iD24 = id;
				if (std::abs(step) < 1e-7) {
					converged = true;
					break;
				}
			}
			tally(stats[kSolverAccent], converged, converged ? it + 1 : it);
			vAcc = v;
			if (vAcc - v0 <= 0)
				iD24 = 0;
		}

		// --- C36: R119 47k from the ACCENT wiper; R120 22k and D27 (solved with pin 1, below)
		// into the VCA's I_ABC input.
		c36 += dt / 33e-9 * ((vAcc - c36) / 47e3 - iAcc);

		// --- Accent sweep wiper and C13.
		sweepWiper = (iD24 + gc * c13 + g72 * vSum) / (gc + g72);
        c13 += (sweepWiper - c13) * gc * dt / (sweepCap * 1e-6);

		// --- VEG: Q32 discharges C42, R123 1.5M recharges it, then Q31 and pin 1.
		stepVeg(dt);
		solvePin1();
		if (k.softAttack <= 0.0) {
			softAttackGain = 1.0;
			softAttackWaiting = false;
			softAttackActive = false;
		} else {
			if (softAttackWaiting && iVeg > 1.0e-9) {
				softAttackWaiting = false;
				softAttackActive = true;
			}
			if (softAttackActive) {
				const double attackSeconds =
					0.0003 * std::pow(100.0, std::clamp(k.softAttack, 0.0, 1.0));
				softAttackElapsed += dt;
				softAttackGain = softAttackElapsed < 0.0 ? softAttackFrom * (-softAttackElapsed / 0.0015)
				                                          : std::min(1.0, softAttackElapsed / attackSeconds);
				if (softAttackGain >= 1.0)
					softAttackActive = false;
			}
		}
		vegPeakEver = std::max(vegPeakEver, iVeg);
		iAbcPrev = iAbcNow;
		iAbcNow = iVeg * softAttackGain + iAcc;
		// DRONE: remember the strongest VCA current of the running note, to hold it for ever.
		iAbcPeak = k.drone ? std::max(iAbcPeak, iAbcNow) : 0.0;
		// VCA ATTACK (pads): the VCA no longer follows the 303's short envelope. It rises over the
		// attack time while the gate is held, stays up as long as the gate does, and falls over
		// VCA RELEASE (at least 30 ms) afterwards. The level it rises to is the note's own peak.
		iAttPrev = iAttNow;
		if (k.vcaAttack > 0.0) {
			// The gate's brief drop at a retrigger does not count: the pad keeps its level through it.
			const bool held = lines.gate;
			if (held) {
				if (!attGate)
					attNotePeak = 0.0; // a fresh note after a real gap
				attNotePeak = std::max(attNotePeak, iAbcNow);
				attLevel += (1.0 - attLevel) * (1.0 - std::exp(-dt * 3.0 / k.vcaAttack));
			} else {
				// release: VCA RELEASE, stretched threefold here (up to 9 s) and never under 50 ms
				attLevel *= std::exp(-dt * 5.0 / std::max(k.vcaRelease * 3.0, 0.05));
			}
			// the level it is heading for follows the note's peak smoothly (no step at a retrigger)
			attPeak += (attNotePeak - attPeak) * (1.0 - std::exp(-dt / 0.03));
			iAttNow = attPeak * attLevel;
		} else {
			attLevel = attPeak = attNotePeak = iAttNow = 0.0;
		}
		attGate = lines.gate;

		// VCA RELEASE extends only the VCA control current after gate-off.
		// The original envelope current above remains unchanged.
		vcaReleasePrev = vcaReleaseCurrent;
        if (k.vcaRelease <= 0.0) {
			vcaReleasePrev = 0.0;
			vcaReleaseCurrent = 0.0;
			vcaReleaseActive = false;
		} else if (gateFall) {
			// A tail still running from the previous note is kept if it is above this note's own
			// current (a short note's gate can fall before its envelope has risen): cutting the
			// tail down to it in one step was an audible click at long VCA RELEASE.
			vcaReleaseCurrent = std::max(vcaReleaseActive ? vcaReleaseCurrent : 0.0, std::max(0.0, iAbcNow));
			vcaReleaseActive = vcaReleaseCurrent > 1.0e-12;
		} else if (vcaReleaseActive) {
			const double releaseTau = k.vcaRelease / 5.0;
			vcaReleaseCurrent *= std::exp(-dt / releaseTau);
			if (vcaReleaseCurrent <= 1.0e-12) {
				vcaReleaseCurrent = 0.0;
				vcaReleaseActive = false;
			}
		}

		// --- Summing node (Q10 base): env mod via R63 220k, accent sweep via R72 100k,
		// R71 2.2k to node E.
        double vth5, rth5;

        // Small ENV knob: 0 = soft, 0.5 = stock, 1 = punchy.
        // VCA ATTACK to the filter: the filter envelope's depth swells in with the attack and fades with the release.
        // VCF ATTACK (long filter sweeps): the filter envelope no longer decays away. It swells from nothing to
        // the note's own peak over the attack time, stays there while the gate is held, and falls on release.
        double megUse = meg;
        if (k.vcfAttack > 0.0) {
            const double d = std::max(0.0, meg - nodeE);
            if (lines.gate) {
                if (!vfGate) vfNotePeak = 0.0;
                vfNotePeak = std::max(vfNotePeak, d);
                vfLevel += (1.0 - vfLevel) * (1.0 - std::exp(-dt * 3.0 / k.vcfAttack));
            } else {
                vfLevel *= std::exp(-dt * 5.0 / std::max(k.vcaRelease * 3.0, 0.25));
            }
            vfPeak += (vfNotePeak - vfPeak) * (1.0 - std::exp(-dt / 0.03));
            megUse = nodeE + vfPeak * vfLevel;
        } else {
            vfLevel = vfPeak = vfNotePeak = 0.0;
        }
        vfGate = lines.gate;
        const double attScale = (k.vcaAttack > 0.0 && k.vcaAttackDest >= 1) ? std::clamp(attLevel, 0.0, 1.0) : 1.0;
        const double envRangeGain = 2.0 * std::clamp(k.envRange, 0.0, 1.0) * attScale;
        const double rangedMeg = std::clamp(
            nodeE + (megUse - nodeE) * envRangeGain, 0.0, kV12);

        double envCv = rangedMeg;
        if (k.envInvert) { // ENV INVERT: the envelope's push is turned the other way about its resting value, so it pulls the cutoff down
            const double rest = std::clamp(nodeE * (1.0 - envRangeGain), 0.0, kV12);
            envCv = std::max(rest - (rangedMeg - rest), -0.5 * kV12);
        }
        envModThevenin(mutateEnvMod, envCv, vth5, rth5);
		const double g5 = 1 / (rth5 + 220e3), g71 = 1 / 2.2e3;
		vSum = (vth5 * g5 + sweepWiper * g72 + nodeE * g71) / (g5 + g72 + g71);
		vR71 = vSum - nodeE;
		ifPrev = ifNow;
		// Q11 saturates once its collector (R69 2.2k below Q12's emitters, ~4.7 V) nears node
		// E: about 0.65 mA, ~40 kHz of cutoff. Soft-limit there.
		const double iRaw = ladderK * ladderCurrent(mutateCutoff, vR71);
		// Node E for the next step, from the currents Q9 sinks: the cutoff pot (R47) and I_E10,
		// the env-mod pot (R61), R71 and the ladder current.
		{
			double vth3, rth3, ra3;
			cutoffPot(mutateCutoff, vth3, rth3, &ra3);
			const double iE10 = iRaw / std::exp(std::min(vR71 / kVt, 30.0));
			const double iPot = iE10 + iRaw / 300;
			const double i63 = (vth5 - vSum) / (rth5 + 220e3);
			const double raE = 10e3 + 50e3 * envModExtTaper(mutateEnvMod, envModMid(), cal.taperAShape) + 1;
			const double iE9 = (vth3 - iPot * rth3 - nodeE) / ra3 + iE10 + (vth5 - i63 * rth5 - nodeE) / raE +
			                   (vSum - nodeE) / 2.2e3 + iRaw;
			nodeE = nodeEFor(iE9);
		}
		const double iMax = cal.ladderIMax;
        const double baseFilterCurrent =
            std::max(1e-9, iRaw / std::sqrt(1 + (iRaw / iMax) * (iRaw / iMax)));
        const double noteOctaves = (lines.note - 36) / 12.0;
        ifNow = baseFilterCurrent * std::exp2(k.keyTrack * noteOctaves);
		lnIfPrev = lnIfNow;
		lnIfNow = std::log(ifNow);
	}

	// ------------------------------------------------------------------ VCO (runs at fsv)
	double tuneOct = 0;
	int ctlPos = 0; // where in the control step this host sample is (ECO: Controls::controlDiv)
	double bendSm = 0; // the smoothed pitch bend, semitones

	// SID oscillator state (main oscillator only; untouched while SID is off).
	double sidPhase = 0;
	double sidPwCoefHv = -1.0, sidPwCoef = 0.0;
	double sidPwSm = -1; // the smoothed pulse width (a moving knob or LFO must not click the edges)
	// 6581-style 12-bit waveform DAC: an R-2R ladder whose 2R legs are 2.20 R and whose
	// end is not terminated, as in reSID's model of the 6581. Solved once, normalised 0..1.
	static const std::array<float, 4096>& sidDac() { return sidDacTable(); }

	// One SID sample (volts, same swing as the analog saw: 5.6..10.85 V). The 24-bit phase
	// accumulator's top 12 bits pick the waveform value, saw through the DAC, pulse as a
	// 12-bit compare against the pulse-width register. Edges are band-limited (polyBLEP).
	// DIST: the saturator, before or after the filter. `u` is the signal in units of `xs` (the level where it just fills the stage); drive
	// `d` pushes it into the curve; dividing by the curve's value at full drive keeps the peaks where they were, so more drive makes the
	// sound denser and not much louder. A high-pass (TIGHT) ahead of the curve keeps the bass out of it, and a slow DC blocker follows
	// (the asymmetric curves make a little DC). State per voice; the caller skips the whole thing at DIST 0.
	double drLpPre = 0, drDcPre = 0, drLpPost = 0, drDcPost = 0;
	// FUZZ's transistor pair: hard on one side, harder and lower on the other, biased off centre by b, so a fading note sputters out.
	static constexpr double kFuzzGain = 6.0;
	static double fuzzClip(double x)
	{
		if (x < 0)
			return std::max(x, -0.55);
		const double x2 = x * x;
		return x / std::sqrt(std::sqrt(1.0 + x2 * x2));
	}
	static double fuzzCurve(double x, double b) { return fuzzClip(x - b) - fuzzClip(-b); }
	// OD, FUZZ and AMP have tone circuits round the clipping: their states (one set before the filter, one after, one for the break-up
	// stage's cabinet) and one-pole steps for this rate.
	struct PedalState { double hp = 0, lp = 0, lp2 = 0, env = 0, lowA = 0, lowB = 0, cabA = 0, cabB = 0, midA = 0, midB = 0; };
	PedalState pedalPre, pedalPost, pedalBreak;
	struct PedalCoefs { double h = 0, od = 0, odTone = 0, fuzzTone = 0, mLo = 0, mHi = 0, envUp = 0, envDown = 0, couple = 0, gLow = 0, gCab = 0, gMid = 0; } pc;
	void pedalRate()
	{
		if (pc.h == h)
			return;
		pc.h = h;
		const auto pole = [this](double hz) { return 1.0 - std::exp(-2.0 * kPi * hz * h); };
		const auto svf = [this](double hz) { return std::tan(kPi * hz * h); };
		pc.od = pole(600); pc.odTone = pole(4500); pc.fuzzTone = pole(7000); pc.mLo = pole(350); pc.mHi = pole(1600);
		pc.envUp = pole(80); pc.envDown = pole(4); pc.couple = pole(60);
		pc.gLow = svf(110); pc.gCab = svf(4300); pc.gMid = svf(2600);
	}
	// A two-pole state-variable step: returns the low-pass, and the band-pass in `band`.
	static double svfStep(double x, double g, double k, double &a, double &b, double &band)
	{
		const double v1 = (a + g * (x - b)) / (1.0 + g * (g + k)), v2 = b + g * v1;
		a = 2.0 * v1 - a;
		b = 2.0 * v2 - b;
		band = v1;
		return v2;
	}
	// A guitar speaker in a closed box: a thump at 110 Hz, a bite at 2.6 kHz, and little above 5 kHz.
	double cabinet(double x, PedalState &s) const
	{
		double low, mid, unused;
		svfStep(x, pc.gLow, 0.9, s.lowA, s.lowB, low);
		svfStep(x, pc.gMid, 0.8, s.midA, s.midB, mid);
		return svfStep(x + 0.45 * low + 0.6 * mid, pc.gCab, 1.1, s.cabA, s.cabB, unused);
	}
	double pedalStage(double u, double d, int shape, PedalState &s)
	{
		if (shape == 4) { // OD: the mids and highs are clipped softly, the bass goes round the diodes nearly clean, and the top is rounded off
			s.hp += (u - s.hp) * pc.od;
			const double g = 1.6 * d * (u - s.hp), low = 0.5 * d * s.hp;
			const double y = g / std::sqrt(1.0 + g * g) + 0.9 * low / std::sqrt(1.0 + low * low);
			s.lp += (y - s.lp) * pc.odTone;
			return s.lp;
		}
		if (shape == 5) { // FUZZ: enormous gain into lopsided transistors whose bias sinks as the note gets louder; the mids are scooped
			const double x = kFuzzGain * d * u, a = std::min(std::abs(x), 4.0);
			s.env += (a - s.env) * (a > s.env ? pc.envUp : pc.envDown);
			const double y = fuzzCurve(x, 0.25 + 0.3 * s.env);
			s.lp += (y - s.lp) * pc.mLo;
			s.lp2 += (y - s.lp2) * pc.mHi;
			s.hp += (y - 0.45 * (s.lp2 - s.lp) - s.hp) * pc.fuzzTone;
			return s.hp;
		}
		// AMP: two valve stages with a coupling capacitor between them, into the cabinet
		const double y1 = std::tanh(d * u + 0.2) - 0.19737532022490401;
		s.hp += (y1 - s.hp) * pc.couple;
		return cabinet(std::tanh(2.5 * (y1 - s.hp) - 0.25) + 0.24491866240370913, s);
	}
	static double driveCurve(int shape, double x)
	{
		switch (shape) {
		case 1: return x / std::pow(1.0 + std::pow(std::abs(x), 3.0), 1.0 / 3.0);              // TRANSISTOR: a harder knee
		case 2: return x >= 0 ? std::tanh(x) : 0.55 * std::tanh(x / 0.55);                       // ASYM: the two halves clip differently (even harmonics)
		case 3: return std::sin(x);                                                              // FOLD: the wave folds back over itself
		// The pedals and the amp (pedalStage): the curve alone, for setting their level
		case 4: return x / std::sqrt(1.0 + x * x);
		case 5: return fuzzCurve(kFuzzGain * x, 0.6);
		case 6: return std::tanh(2.5 * std::tanh(x));
		default: return std::tanh(x + 0.3) - std::tanh(0.3);                                     // TUBE: smooth, slightly lopsided
		}
	}
	// The second stage, at the top of the DIST knob: the same characters, clipping harder. FOLD folds, then clips.
	double drDcBreak = 0;
	static double breakCurve(int shape, double x)
	{
		switch (shape) {
		case 1: return std::clamp(x, -1.0, 1.0);                             // TRANSISTOR: flat tops
		case 2: return x >= 0 ? std::tanh(x) : 0.35 * std::tanh(x / 0.35);   // ASYM: one half squashed much sooner
		case 5: return std::clamp(x, -0.4, 1.0);                             // FUZZ: flat and lopsided
		case 3: return std::sin(1.5707963267948966 * std::clamp(x * 0.25, -6.0, 6.0)); // FOLD: up to six folds
		default: return std::tanh(x);
		}
	}
	double driveStage(double x, double xs, double d, double norm, int shape, double tightCoef, double dcCoef, bool post)
	{
		double &lp = post ? drLpPost : drLpPre;
		double &dc = post ? drDcPost : drDcPre;
		double u = x / xs;
		if (tightCoef > 0.0) {
			lp += (u - lp) * tightCoef;
			u -= lp;
		}
		double y = (shape < 4 ? driveCurve(shape, d * u) : pedalStage(u, d, shape, post ? pedalPost : pedalPre)) / norm;
		dc += (y - dc) * dcCoef;
		return (y - dc) * xs;
	}

	// USER WAVE: a layer, played together with the SAW, SUB or SQR. Returns the layer's voltage swing (to be added to the main
	// oscillator's voltage), already scaled by the USER LEVEL knob: zero when the switch is off or no table is loaded. Switch,
	// table loaded or cleared or replaced is crossfaded over 5 ms so it never clicks; TABLE POS and the level are smoothed
	// (8 ms and 5 ms).
	const WaveTable *userCur = nullptr, *userFrom = nullptr;
	double userXf = 1.0, userPosSm = -1.0, userCoefHv = -1.0, userPosCoef = 0.0, userXfStep = 0.0, userLvSm = -1.0, userLvCoef = 0.0;
	double userLayer(const WaveTable *want, double pos, double level)
	{
		if (want != userCur) {
			userFrom = userCur;
			userCur = want;
			userXf = 0.0;
		}
		if (userCur == nullptr && userXf >= 1.0) {
			userLvSm = level;
			return 0.0;
		}
		if (userCoefHv != hv) {
			userCoefHv = hv;
			userPosCoef = 1.0 - std::exp(-hv / 0.008);
			userXfStep = hv / 0.005;
			userLvCoef = 1.0 - std::exp(-hv / 0.005);
		}
		if (userPosSm < 0.0)
			userPosSm = pos;
		if (userLvSm < 0.0)
			userLvSm = level;
		userPosSm += (pos - userPosSm) * userPosCoef;
		userLvSm += (level - userLvSm) * userLvCoef;
		auto read = [&](const WaveTable *t) { return t != nullptr ? 0.5 * (10.85 - 5.6) * t->sample(userPosSm, phase, dphi) : 0.0; };
		double out = read(userCur);
		if (userXf < 1.0) {
			userXf = std::min(1.0, userXf + userXfStep);
			const double from = read(userFrom);
			out = from + userXf * (out - from);
		}
		return out * userLvSm;
	}

	double sidStep(bool pulse, double pw)
	{
		const double d = std::min(vcoHz * hv, 0.45);
		if (sidPwSm < 0) sidPwSm = pw;
		if (sidPwCoefHv != hv) { sidPwCoefHv = hv; sidPwCoef = 1.0 - std::exp(-hv / 0.006); } // follows the oversampling, not the first rate seen
		const double pwCoef = sidPwCoef;
		sidPwSm += (pw - sidPwSm) * pwCoef;
		pw = sidPwSm;
		sidPhase += d;
		sidPhase -= std::floor(sidPhase);
		constexpr double lo = 5.6, span = 10.85 - 5.6;
		double w;
		if (pulse) {
			const int reg = std::clamp(int(pw * 4096.0), 0, 4095);
			const double edge = reg / 4096.0;
			w = sidPhase >= edge ? 1.0 : 0.0;
			if (reg > 0) {
				double q = sidPhase - edge;
				q -= std::floor(q);
				w += 0.5 * polyBlep(q, d); // rising edge at the compare point
			}
			w -= 0.5 * polyBlep(sidPhase, d); // falling edge at the wrap
			if (reg == 0) w = 1.0;      // the register at 0: the pulse stays high
		} else {
			w = double(sidDac()[size_t(std::min(int(sidPhase * 4096.0), 4095))]);
			w -= 0.5 * polyBlep(sidPhase, d); // the wrap back to 0
		}
		return lo + span * w;
	}
	double sawHeld = 12.0; // one-sample hold so the polyBLEP can correct the sample before a reset
	// The ramp for the last CV (and tuning): the pow is only redone when they change.
	double rampCv = -1e9, rampTune = 0, rampScale = 0, rampCents = 0, ramp = 1, dphi = 0;

	// One saw sample at the VCO rate (volts at the Q28 source). The expo current sets the
	// ramp; the reset adds a fixed flyback time to each period. The upward jump is
	// band-limited with a 2-point polyBLEP; output is delayed by one VCO sample.
    double sawStep(bool& didReset)
    {
        didReset = false;

		if (vCv != rampCv || tuneOct != rampTune || cal.vcoScale != rampScale || cal.tuneCents != rampCents) {
			rampCv = vCv;
			rampTune = tuneOct;
			rampScale = cal.vcoScale;
			rampCents = cal.tuneCents;
			const double f = 110.0 * std::pow(2.0, (vCv - 2.75) * cal.vcoScale + tuneOct + cal.tuneCents / 1200);
			ramp = std::max(1 / f - kResetSec, 8 * hv);
			vcoHz = 1 / (ramp + kResetSec);
			dphi = hv / ramp;
		}
		phase += dphi;
		constexpr double jump = 10.85 - 5.6;
		double held = sawHeld;
        if (phase >= 1) {
            didReset = true;
			const double since = (phase - 1) * ramp;        // seconds since the ramp hit bottom
			const double ta = std::min(since / hv, 1.0);    // fraction of a sample since the jump
			phase = std::max(0.0, since - kResetSec) / ramp; // next ramp starts after the flyback
			const double naive = 10.85 - jump * phase;
			held += 0.5 * jump * ta * ta;
			sawHeld = naive - 0.5 * jump * (1 - ta) * (1 - ta);
		} else {
			sawHeld = 10.85 - jump * phase;
		}
		return held;
	}

	// Q8 PNP shaper (§3.5), backward Euler + Newton on V_E, q (C10), V_B, V_C.
    double squareStep(double vSaw, bool loaded, double inputResistance)
	{
		constexpr double R45 = 22e3, C11 = 1e-6, R36 = 10e3, R35 = 100e3, R34 = 10e3, C10 = 0.01e-6;
		constexpr double Is = 2e-14, bF = 250, bR = 5;
		constexpr double g45 = 1 / R45, g36 = 1 / R36, g35 = 1 / R35, g34 = 1 / R34, iVt = 1 / kVt;
		constexpr double iaF = (1 + bF) / bF, iaR = (1 + bR) / bR, ibF = 1 / bF, ibR = 1 / bR; // 1/alpha, 1/beta
		const double cC11 = C11 * fsv, cC10 = C10 * fsv; // the capacitors' backward-Euler conductances
        const double gLoad = loaded ? 1 / inputResistance : 0.0; // R62 into the VCF input (via C17)
		const double vLoad = kVref + c17;               // C17 holds the average
		double ve = q8Ve, q = q8Q, vb = q8Vb, vc = q8Vc;
		const double ve0 = q8Ve, q0 = q8Q;
		// The C10 row couples only q and V_B: it is eliminated first (k), leaving 3 x 3.
		// Most samples converge in 2-3 iterations. Where the saw resets, the 5 V jump through C10
		// moves V_B by volts, and the step limits below take up to ~30 (measured over the
		// controls' extremes, tools/corners): the cap is 40. It was 8, and about one sample in a
		// thousand, one at nearly every reset, went on from wherever the iterations had got to.
		const double j11 = cC10 + g34, k = -g34 / j11, i11 = 1 / j11;
		int it = 0;
		bool converged = false;
		for (; it < 40; ++it) {
			// Junction exponentials, linear above 40 V_T so Newton stays sane. Below -50 V_T a
			// junction's current is -Is to double precision and its slope negligible: no exp.
			const double aF = (ve - vb) * iVt, aR = (vc - vb) * iVt;
			const double eF = aF < -50 ? 0.0 : std::exp(std::min(aF, 40.0)), eR = aR < -50 ? 0.0 : std::exp(std::min(aR, 40.0));
			const double iF = Is * ((aF > 40 ? eF * (1 + aF - 40) : eF) - 1), iR = Is * ((aR > 40 ? eR * (1 + aR - 40) : eR) - 1);
			const double dF = Is * iVt * eF, dR = Is * iVt * eR;
			const double iE = iF * iaF - iR, iC = iF - iR * iaR, iB = iF * ibF + iR * ibR;
			const double vx = vSaw - q;
			// Residuals: C11, C10, base KCL, collector KCL.
			const double f0 = (ve - ve0) * cC11 - ((kV12 - ve) * g45 - iE);
			const double f1 = (q - q0) * cC10 - (vx - vb) * g34;
			const double f2 = iB + (vSaw - vb) * g35 + (vx - vb) * g34;
			const double f3 = iC - (vc - kVref) * g36 - gLoad * (vc - vLoad);
			// Jacobian wrt (ve, q, vb, vc); row 1 is (0, j11, g34, 0), row 0 has no q.
			const double j00 = cC11 + g45 + dF * iaF, j02 = dR - dF * iaF, j03 = -dR;
			const double j20 = dF * ibF, j22 = -dF * ibF - dR * ibR - g35 - g34 - k * g34, j23 = dR * ibR;
			const double j30 = dF, j32 = dR * iaR - dF, j33 = -dR * iaR - g36 - gLoad;
			// Solve J d = -F. Column 0's pivot is row 0 (j00 > dF (1 + 1/beta) > j20, j30).
			const double i00 = 1 / j00;
			const double m2 = j20 * i00, m3 = j30 * i00;
			double a = j22 - m2 * j02, b = j23 - m2 * j03, r2 = -f2 + k * f1 + m2 * f0;
			double c = j32 - m3 * j02, e = j33 - m3 * j03, r3 = -f3 + m3 * f0;
			if (std::abs(c) > std::abs(a)) {
				std::swap(a, c);
				std::swap(b, e);
				std::swap(r2, r3);
			}
			const double ia = 1 / a, m = c * ia;
			const double d3 = (r3 - m * r2) / (e - m * b);
			const double d2 = (r2 - b * d3) * ia;
			const double d0 = (-f0 - j02 * d2 - j03 * d3) * i00;
			const double d1 = (-f1 - g34 * d2) * i11;
			// Limit junction steps (SPICE-style) to keep the exponentials tame.
			const double lim = 0.1;
			ve += std::clamp(d0, -1.0, 1.0);
			q += std::clamp(d1, -2.0, 2.0);
			vb += std::clamp(d2, -lim * 5, lim * 5);
			vc += std::clamp(d3, -2.0, 2.0);
			if (std::abs(d0) + std::abs(d2) + std::abs(d3) < 1e-7) {
				converged = true;
				break;
			}
		}
		tally(stats[kSolverShaper], converged, converged ? it + 1 : it);
		q8Ve = ve;
		q8Q = q;
		q8Vb = vb;
		q8Vc = vc;
		return vc;
	}

	// ------------------------------------------------------------------ VCF (runs at fs)
	static constexpr int kLadderIterations = 8; // Newton's cap for one step (vcfStep)
	static constexpr int kLadderMaxParts = 16;  // a retried sample's most steps

	// The alternate ladders use the same transistor law and trapezoidal integration as the
	// original four-rung ladder. Their Jacobian is tridiagonal, with one extra feedback term in
	// row 0 / last column. For N > 2, solve that rank-one corner update with Sherman-Morrison;
	// the two-rung case folds the feedback term into its 2x2 upper-right entry.
	double runAlternateLadder(AlternateLadderState &state, int stages, const double *caps,
	                          double xIn, double iF, double currentScale, double feedbackScale,
	                          SolverStats &solverStats, bool returnTopNode = false, bool bandpassInput = false)
	{
		constexpr double kInv2Vt = 1 / (2 * kVt);
		const double gTop = 1 / (rLoad * caps[stages - 1]);
		double kc[8] = {};
		for (int i = 0; i < stages; ++i)
			kc[i] = iF * currentScale * (0.5 / caps[i]);

// Optional input high-pass for the independent bandpass ladder.
		double ladderInput = xIn;
		if (bandpassInput) {
			const double estimatedCorner = 0.5 * ringHzForCurrent(iF);
			const double hpCorner = std::clamp(estimatedCorner, 5.0, 0.40 * fs);
			state.hpInput.set(hpCorner, fs);
			ladderInput = state.hpInput.process(xIn);
		}
		const double aW = state.hpC25.a(), bW = state.hpC25.b();
		const double a14 = state.hpC14.a(), b14 = state.hpC14.b();
		const double a15 = state.hpC15.a(), b15 = state.hpC15.b();
		const double a23 = state.hpC23.a(), b23 = state.hpC23.b();
		constexpr double div = 2.2 / 12.2;
		const double A = devilfishFeedback * feedbackScale * div * a23 * loopFollower * a15 *
		                 resWiper * a14 * ampGain;
		const double B = devilfishFeedback * feedbackScale * div *
		                 (a23 * loopFollower * (a15 * resWiper * b14 + b15) + b23);
		auto feedback = [&](double uLast, double &dfb) {
			const double w = aW * uLast + bW;
			const double t = std::tanh(w * kInv2Vt);
			dfb = A * (1 - t * t) * kInv2Vt * aW;
			return A * t + B;
		};

		auto derivatives = [&](const double *tc, const double *un, double *f) {
			f[0] = kc[0] * (tc[0] - tc[1]);
			for (int i = 1; i < stages; ++i)
				f[i] = kc[i] * (tc[i] - tc[i + 1]);
			if (!returnTopNode)
				f[stages - 1] -= (aW * un[stages - 1] + bW) * gTop;
		};

		// Thomas solve for the tridiagonal part. All pivots are positive for this passive ladder:
		// each diagonal is one plus the magnitudes of its conductance contributions.
		auto solveTridiagonal = [&](const double *lower, const double *diagonal,
		                            const double *upper, const double *rhs, double *out) {
			double cPrime[8] = {}, dPrime[8] = {};
			double pivot = diagonal[0];
			if (!std::isfinite(pivot) || std::abs(pivot) < 1e-14)
				return false;
			cPrime[0] = upper[0] / pivot;
			dPrime[0] = rhs[0] / pivot;
			for (int i = 1; i < stages; ++i) {
				pivot = diagonal[i] - lower[i] * cPrime[i - 1];
				if (!std::isfinite(pivot) || std::abs(pivot) < 1e-14)
					return false;
				cPrime[i] = i + 1 < stages ? upper[i] / pivot : 0.0;
				dPrime[i] = (rhs[i] - lower[i] * dPrime[i - 1]) / pivot;
			}
			out[stages - 1] = dPrime[stages - 1];
			for (int i = stages - 2; i >= 0; --i)
				out[i] = dPrime[i] - cPrime[i] * out[i + 1];
			return true;
		};

		auto step = [&](const double *u0, const double *f0, double hs,
		                double *un, double *tc, int &iterations) {
			const double hh = 0.5 * hs;
			double x = 0;
			auto fillTanh = [&](const double *values, double *terms) {
				double dfb = 0;
				x = ladderInput - feedback(values[stages - 1], dfb);
				terms[0] = std::tanh(x * kInv2Vt);
				for (int i = 1; i < stages; ++i)
					terms[i] = std::tanh((values[i - 1] - values[i]) * kInv2Vt);
				terms[stages] = std::tanh(values[stages - 1] * kInv2Vt);
			};
			for (int it = 0; it < kLadderIterations; ++it) {
				double dfb = 0;
				const double fb = feedback(un[stages - 1], dfb);
				x = ladderInput - fb;
				double f[8] = {}, F[8] = {}, slope[9] = {}, d[8] = {};
				tc[0] = std::tanh(x * kInv2Vt);
				for (int i = 1; i < stages; ++i)
				    tc[i] = std::tanh((un[i - 1] - un[i]) * kInv2Vt);
				tc[stages] = std::tanh(un[stages - 1] * kInv2Vt);
				for (int i = 0; i <= stages; ++i)
				    slope[i] = (1.0 - tc[i] * tc[i]) * kInv2Vt;
				derivatives(tc, un, f);
				for (int i = 0; i < stages; ++i)
					F[i] = un[i] - u0[i] - hh * (f[i] + f0[i]);

				double lower[8] = {}, diagonal[8] = {}, upper[8] = {};
				diagonal[0] = 1 + hh * kc[0] * slope[1];
				upper[0] = -hh * kc[0] * slope[1];
				const double corner = hh * kc[0] * slope[0] * dfb;
				for (int i = 1; i < stages - 1; ++i) {
					lower[i] = -hh * kc[i] * slope[i];
					diagonal[i] = 1 + hh * kc[i] * (slope[i] + slope[i + 1]);
					upper[i] = -hh * kc[i] * slope[i + 1];
				}
				const int last = stages - 1;
				lower[last] = -hh * kc[last] * slope[last];
				diagonal[last] = 1 + hh * (kc[last] * (slope[last] + slope[stages]) +
			                                  (returnTopNode ? 0.0 : aW * gTop));
				for (int i = 0; i < stages; ++i)
					d[i] = -F[i];

				if (stages == 2) {
					// For two stages the feedback corner is also the ordinary upper off-diagonal.
					upper[0] += corner;
					const double det = diagonal[0] * diagonal[1] - upper[0] * lower[1];
					if (!std::isfinite(det) || std::abs(det) < 1e-14) {
						fillTanh(un, tc);
						iterations += it + 1;
						return false;
					}
					const double d0 = d[0], d1 = d[1];
					d[0] = (d0 * diagonal[1] - upper[0] * d1) / det;
					d[1] = (diagonal[0] * d1 - lower[1] * d0) / det;
				} else {
					double y[8] = {}, z[8] = {}, unit[8] = {};
					if (!solveTridiagonal(lower, diagonal, upper, d, y)) {
						fillTanh(un, tc);
						iterations += it + 1;
						return false;
					}
					unit[0] = 1.0;
					if (!solveTridiagonal(lower, diagonal, upper, unit, z)) {
						fillTanh(un, tc);
						iterations += it + 1;
						return false;
					}
					const double denom = 1.0 + corner * z[last];
					if (!std::isfinite(denom) || std::abs(denom) < 1e-14) {
						fillTanh(un, tc);
						iterations += it + 1;
						return false;
					}
					const double factor = corner * y[last] / denom;
					for (int i = 0; i < stages; ++i)
						d[i] = y[i] - z[i] * factor;
				}

				double mx = 0;
				for (int i = 0; i < stages; ++i) {
					un[i] += std::clamp(d[i], -0.1, 0.1);
					mx = std::max(mx, std::abs(d[i]));
				}
				// The eight-rung mode reaches much smaller per-stage voltages in the stop band.
				// Keep solving below the four-rung solver's 1e-10 V correction floor so its
				// intended 48 dB/octave asymptote is not buried by Newton's stopping tolerance.
				if (mx < 1e-13) {
					tc[0] += slope[0] * (-dfb * d[last]);
					for (int i = 1; i < stages; ++i)
						tc[i] += slope[i] * (d[i - 1] - d[i]);
					tc[stages] += slope[stages] * d[last];
					iterations += it + 1;
					return true;
				}
			}
			iterations += kLadderIterations;
			fillTanh(un, tc);
			return false;
		};

		double un[8] = {}, tc[9] = {};
		for (int i = 0; i < stages; ++i)
			un[i] = state.u[i] + h * (1.5 * state.fPrev[i] - 0.5 * state.fPrev2[i]);
		int iterations = 0;
		bool converged = step(state.u, state.fPrev, h, un, tc, iterations);
		if (!converged) {
			++solverStats.retried;
			for (int parts = 2; parts <= kLadderMaxParts && !converged; parts *= 2) {
				const double hs = h / parts;
				double us[8] = {}, fs[8] = {}, fsPrev[8] = {};
				std::copy_n(state.u, stages, us);
				std::copy_n(state.fPrev, stages, fs);
				converged = true;
				for (int k = 0; k < parts && (converged || parts == kLadderMaxParts); ++k) {
					for (int i = 0; i < stages; ++i)
						un[i] = us[i] + hs * (k == 0 ? fs[i] : 1.5 * fs[i] - 0.5 * fsPrev[i]);
					converged = step(us, fs, hs, un, tc, iterations) && converged;
					std::copy_n(fs, stages, fsPrev);
					derivatives(tc, un, fs);
					std::copy_n(un, stages, us);
				}
			}
		}
		tally(solverStats, converged, iterations);
		std::copy_n(state.fPrev, stages, state.fPrev2);
		derivatives(tc, un, state.fPrev);
		std::copy_n(un, stages, state.u);

		if (returnTopNode)
			return state.u[stages - 1];

		const double w = state.hpC25.process(state.u[stages - 1]);
		const double amp = ampGain * std::tanh(w * kInv2Vt);
		const double out = state.hpC14.process(amp);
		const double wiper = resWiper * out;
		const double q18 = state.hpC15.process(wiper);
		state.hpC23.process(loopFollower * q18);
		return out;
	}

	// Trapezoidal two-integrator state-variable filter.
	// The band output is selected for the SEM-inspired two-pole mode.
	// The same filter's high-pass output: 12 dB/oct below the cutoff (HP = input - k band - low), k = 1/Q.
	static double runSvfHp(SemBandpassState &state, double input, double cutoffHz, double k, double sampleRate,
	                       double softLimit = 0.0)
	{
		const double fc = std::clamp(cutoffHz, 5.0, 0.40 * sampleRate);
		const double g = std::tan(kPi * fc / sampleRate);
		const double a1 = 1.0 / (1.0 + g * (g + k));
		const double a2 = g * a1;
		const double a3 = g * a2;

		const double v3 = input - state.ic2eq;
		const double v1 = a1 * state.ic1eq + a2 * v3;
		const double v2 = state.ic2eq + a2 * state.ic1eq + a3 * v3;
		const double hp = input - k * v1 - v2;

		state.ic1eq = 2.0 * v1 - state.ic1eq;
		state.ic2eq = 2.0 * v2 - state.ic2eq;
		if (softLimit > 0.0) {
			state.ic1eq = softLimit * std::tanh(state.ic1eq / softLimit);
			state.ic2eq = softLimit * std::tanh(state.ic2eq / softLimit);
		}
		return hp;
	}

	static double runSemBandpass(SemBandpassState &state, double input,
	                             double cutoffHz, double k, double sampleRate,
	                             double softLimit = 0.0)
	{
		const double fc = std::clamp(cutoffHz, 5.0, 0.40 * sampleRate);
		const double g = std::tan(kPi * fc / sampleRate);
		const double a1 = 1.0 / (1.0 + g * (g + k));
		const double a2 = g * a1;
		const double a3 = g * a2;

		const double v3 = input - state.ic2eq;
		const double v1 = a1 * state.ic1eq + a2 * v3;
		const double v2 = state.ic2eq + a2 * state.ic1eq + a3 * v3;

		state.ic1eq = 2.0 * v1 - state.ic1eq;
		state.ic2eq = 2.0 * v2 - state.ic2eq;

		// Soft integrator limit: lets a high-Q filter ring up and sing without
		// running away (the analogue integrators saturate the same way).
		if (softLimit > 0.0) {
			state.ic1eq = softLimit * std::tanh(state.ic1eq / softLimit);
			state.ic2eq = softLimit * std::tanh(state.ic2eq / softLimit);
		}

		return v1;
	}

	// One step of a four-pole ladder. type 1 = OTA (differential tanh per stage, linear capacitor
	// nodes: slews, never compresses the capacitor), type 2 = Moog (tanh on the transistor-pair
	// inputs and on the node feeding back through the pair). x and the returned tap are in
	// normalised volts; a = tan(pi fc / fs) for the stage frequency; k = resonance feedback
	// (4 = the loop just oscillates). tap = 2 or 4 picks the 12 or 24 dB output.
	static double runXLadder(XLadderState &L, int type, double x, double a, double k, int tap)
	{
		double al[4], be[4];
		for (int i = 0; i < 4; ++i) {
			const double ci = L.c[i + 1];
			const double den = 1 + a * ci;
			const double inGain = type == 2 ? a * L.c[i] : a * ci;
			al[i] = inGain / den;
			be[i] = (L.y[i] + a * L.d[i]) / den;
		}
		double P = al[0], B = be[0];
		for (int i = 1; i < 4; ++i) {
			B = al[i] * B + be[i];
			P *= al[i];
		}
		const double ke = type == 2 ? k : k * L.cf; // the OTA's feedback stage clips as well
		const double y4 = (P * x + B) / (1 + ke * P);
		const double u = x - ke * y4;
		double prev = u, yn[4];
		for (int i = 0; i < 4; ++i) {
			yn[i] = al[i] * prev + be[i];
			prev = yn[i];
		}
		// Commit: derivatives with this step's gains, then the next step's gains from the new nodes.
		double in = u;
		for (int i = 0; i < 4; ++i) {
			const double ci = L.c[i + 1];
			L.d[i] = type == 2 ? L.c[i] * in - ci * yn[i] : ci * (in - yn[i]);
			in = yn[i];
		}
		// Moog: the transistor pair's tanh (soft, from small signals). OTA: a linearised diff pair
		// (degeneration widens its range) that stays straight and then bends sharply.
		auto sat = [type](double v) {
			if (type == 2)
				return std::abs(v) < 1e-4 ? 1.0 - v * v / 3 : std::tanh(v) / v;
			const double a3 = std::abs(v) * v * v;
			return 1.0 / std::cbrt(1.0 + std::abs(a3));
		};
		if (type == 1)
			L.cf = sat(k * y4);
		L.u = u;
		double inPrev = u;
		for (int i = 0; i < 4; ++i)
			L.y[i] = yn[i];
		if (type == 2) {
			L.c[0] = sat(u);
			for (int i = 0; i < 4; ++i)
				L.c[i + 1] = sat(yn[i]);
		} else {
			L.c[0] = 1;
			for (int i = 0; i < 4; ++i) {
				L.c[i + 1] = sat(inPrev - yn[i]);
				inPrev = yn[i];
			}
		}
		return tap == 2 ? yn[1] : yn[3];
	}

	// x_in: Q12 left-base signal (V). Returns VCF OUT (V, AC) and leaves the wiper voltage.
    double vcfStep(double xIn, double iF, double resKnob, int accentSweepMode,
                   bool isAccent, bool extendedResonance, double feedbackAmount,
                   int filterSlope, int filterMode, int filterType = 0) {
		// Loaded resonance pot: wiper into ~50k (Q18 bias 100k || R122 path 100k).
        const double knob = taperB(resKnob);
        const double stockRes = extendedResonance
            ? std::min(knob / 0.8, 1.0)
            : knob;

        const double extra = extendedResonance
            ? std::max(0.0, (knob - 0.8) / 0.2)
            : 0.0;

        const double kr = stockRes;
        const double rl = 50e3;
        resWiper = kr * rl / (rl + kr * (1 - kr) * 50e3);
        if (cal.resLossI > 0) // the loop's loss at the top of the range (Calibration::resLossI)
            resWiper /= 1 + (iF / cal.resLossI) * (iF / cal.resLossI);
        const double resonanceMode = accentSweepMode == 2 ? 1.0 : 2.0;
        const double feedbackBoost = 1.0 + std::clamp(feedbackAmount, 0.0, 1.0);
        devilfishFeedback = (1.0 + extra * 0.5) *
        (isAccent ? resonanceMode : 1.0) * feedbackBoost;

		const double C[4] = {0.018e-6, 0.033e-6, 0.033e-6, 0.033e-6};
		constexpr double kInv2Vt = 1 / (2 * kVt);
		const double gTop = 1 / (rLoad * C[3]); // C26's discharge through Q21's input, per volt
		double kc[4];
		for (int i = 0; i < 4; ++i)
			kc[i] = iF * (0.5 / C[i]);

		// Linear parts of the feedback chain at this step:
		// w = aW*u4 + bW (C25/C27), amp = G tanh(w/2Vt), out = a14*amp + b14 (C14),
		// wiper = resWiper*out, q18 = a15*wiper + b15 (C15), fb = 0.18*(a23*q18 + b23) (C23).
		const double aW = hpC25.a(), bW = hpC25.b();
		const double a14 = hpC14.a(), b14 = hpC14.b();
		const double a15 = hpC15.a(), b15 = hpC15.b();
		const double a23 = hpC23.a(), b23 = hpC23.b();
		constexpr double div = 2.2 / 12.2;
        const double A = devilfishFeedback * div * a23 * loopFollower * a15 * resWiper * a14 * ampGain;
        const double B = devilfishFeedback * div * (a23 * loopFollower * (a15 * resWiper * b14 + b15) + b23);


	auto feedback = [&](double u4, double &dfb) {
			const double w = aW * u4 + bW;
			const double t = std::tanh(w * kInv2Vt);
			dfb = A * (1 - t * t) * kInv2Vt * aW;
			return A * t + B;
		};

		// The derivatives at a point, given its tanh terms tc.
		auto derivatives = [&](const double *tc, const double *un, double *f) {
			f[0] = kc[0] * (tc[0] - tc[1]);
			f[1] = kc[1] * (tc[1] - tc[2]);
			f[2] = kc[2] * (tc[2] - tc[3]);
			f[3] = kc[3] * (tc[3] - tc[4]) - (aW * un[3] + bW) * gTop;
		};
		// One trapezoidal step of length hs from u0 (derivatives f0), Newton on u1..u4 from the
		// guess in un. Leaves the end point in un and its tanh terms in tc, converged or not (then
		// the last iterate's), adds the iterations taken to `iterations`, and returns whether it
		// converged. Inlined into both calls: as a call it costs ~1 % of the voice.
		auto step = [&](const double *u0, const double *f0, double hs, double *un, double *tc, int &iterations) TB303_INLINE {
			const double hh = 0.5 * hs;
			double x = 0;
			for (int it = 0; it < kLadderIterations; ++it) {
				double dfb;
				const double fb = feedback(un[3], dfb);
				x = xIn - fb;
				const double t0 = std::tanh(x * kInv2Vt);
				const double t1 = std::tanh((un[0] - un[1]) * kInv2Vt);
				const double t2 = std::tanh((un[1] - un[2]) * kInv2Vt);
				const double t3 = std::tanh((un[2] - un[3]) * kInv2Vt);
				const double t4 = std::tanh(un[3] * kInv2Vt); 
				
				// The top node also feeds Q21 through C25/C27: w/rLoad leaves C26.
				const double iLC = (aW * un[3] + bW) * gTop; // i_L / C26
				const double f[4] = {kc[0] * (t0 - t1), kc[1] * (t1 - t2), kc[2] * (t2 - t3), kc[3] * (t3 - t4) - iLC};
				double F[4];
				for (int i = 0; i < 4; ++i)
				    F[i] = un[i] - u0[i] - hh * (f[i] + f0[i]);
				const double d0 = (1.0 - t0 * t0) * kInv2Vt;
				const double d1 = (1.0 - t1 * t1) * kInv2Vt;
				const double d2 = (1.0 - t2 * t2) * kInv2Vt;
				const double d3 = (1.0 - t3 * t3) * kInv2Vt;
				const double d4 = (1.0 - t4 * t4) * kInv2Vt;
				// df/du: tridiagonal, plus the feedback in row 0, column 3.
				const double j00 = -kc[0] * d1, j01 = kc[0] * d1, j03 = kc[0] * d0 * (-dfb);
				const double j10 = kc[1] * d1, j11 = -kc[1] * (d1 + d2), j12 = kc[1] * d2;
				const double j21 = kc[2] * d2, j22 = -kc[2] * (d2 + d3), j23 = kc[2] * d3;
				const double j32 = kc[3] * d3, j33 = -kc[3] * (d3 + d4) - aW * gTop;
				// Solve (I - hh J) d = -F. Partial pivoting would never swap here: each diagonal is 1
				// plus the magnitudes the row's sub-diagonal entry is made of, and C18 < C19 = C24 = C26.
				// So this is the same elimination, on the nonzero entries only (row 1 fills in column 3).
				const double m00 = 1.0 - hh * j00, m01 = 0.0 - hh * j01, m03 = 0.0 - hh * j03;
				const double m10 = 0.0 - hh * j10, m12 = 0.0 - hh * j12;
				const double m21 = 0.0 - hh * j21, m23 = 0.0 - hh * j23;
				const double m32 = 0.0 - hh * j32;
				double m11 = 1.0 - hh * j11, m22 = 1.0 - hh * j22, m33 = 1.0 - hh * j33;
				double d[4] = {-F[0], -F[1], -F[2], -F[3]};
				const double e1 = m10 / m00;
				m11 -= e1 * m01;
				const double m13 = 0.0 - e1 * m03;
				d[1] -= e1 * d[0];
				const double e2 = m21 / m11;
				m22 -= e2 * m12;
				const double m23f = m23 - e2 * m13;
				d[2] -= e2 * d[1];
				const double e3 = m32 / m22;
				m33 -= e3 * m23f;
				d[3] -= e3 * d[2];
				d[3] = d[3] / m33;
				d[2] = (d[2] - m23f * d[3]) / m22;
				d[1] = (d[1] - m12 * d[2] - m13 * d[3]) / m11;
				d[0] = (d[0] - m01 * d[1] - m03 * d[3]) / m00;
				double mx = 0;
				for (int i = 0; i < 4; ++i) {
					un[i] += std::clamp(d[i], -0.1, 0.1);
					mx = std::max(mx, std::abs(d[i]));
				}
				// tanh at the updated state: after a converged step (|d| < 1e-10) the first-order
				// correction is exact to well below double precision.
				if (mx < 1e-10) {
					tc[0] = t0;
					tc[1] = t1 + d1 * (d[0] - d[1]);
					tc[2] = t2 + d2 * (d[1] - d[2]);
					tc[3] = t3 + d3 * (d[2] - d[3]);
					tc[4] = t4 + d4 * d[3];
					iterations += it + 1;
					return true;
				}
			}
			iterations += kLadderIterations;
			tc[0] = std::tanh(x * kInv2Vt);
			tc[1] = std::tanh((un[0] - un[1]) * kInv2Vt);
			tc[2] = std::tanh((un[1] - un[2]) * kInv2Vt);
			tc[3] = std::tanh((un[2] - un[3]) * kInv2Vt);
			tc[4] = std::tanh(un[3] * kInv2Vt);
			return false;
		};

		// The 303 ladder is only heard in the LP mode with the 303 filter. With OTA / MOOG or a band-pass
		// mode settled, nothing reads it, so it is left out (and restarted from rest when it is wanted again,
		// its 10 ms crossfade hiding the start).
		const bool ladderHeard = !((filterTypeActive != 0 && filterTypeTransitionRemaining == 0) ||
		                           (filterModeActive != 0 && filterModeTransitionRemaining == 0));
		double out24 = 0.0;
		if (ladderHeard) {
			if (ladderCold) {
				ladderCold = false;
				std::fill_n(u, 4, 0.0);
				std::fill_n(fPrev, 4, 0.0);
				std::fill_n(fPrev2, 4, 0.0);
				hpC25.s = hpC14.s = hpC15.s = hpC23.s = 0.0;
				for (AlternateLadderState *a : {&ladder12, &ladder48, &ladder48b}) {
					std::fill_n(a->u, 8, 0.0);
					std::fill_n(a->fPrev, 8, 0.0);
					std::fill_n(a->fPrev2, 8, 0.0);
					a->hpInput.s = 0.0;
					a->hpC25.s = a->hpC14.s = a->hpC15.s = a->hpC23.s = 0.0;
				}
			}
			// Trapezoidal step, Newton on u1..u4, starting from an Adams-Bashforth step (about one
			// iteration fewer than starting from u; the tolerance is the same). Every sample measured
			// over the controls' extremes converges within 5 iterations (tools/corners; the cap was 6).
			// The safety net, should one not: the sample again from where it started in 2, then 4, 8
			// and 16 steps, with its inputs (x_in, the ladder current, the feedback chain's high-passes)
			// held across it, each step's Newton starting from an Euler, then an Adams-Bashforth, step.
			double un[4], tc[5];
			for (int i = 0; i < 4; ++i)
				un[i] = u[i] + h * (1.5 * fPrev[i] - 0.5 * fPrev2[i]);
			int iterations = 0;
			bool converged = step(u, fPrev, h, un, tc, iterations);
			if (!converged) {
				++stats[kSolverLadder].retried;
				for (int parts = 2; parts <= kLadderMaxParts && !converged; parts *= 2) {
					const double hs = h / parts;
					double us[4], fs[4], fsPrev[4];
					std::copy(u, u + 4, us);
					std::copy(fPrev, fPrev + 4, fs);
					// Until a step fails; the last try goes on to the sample's end regardless.
					converged = true;
					for (int k = 0; k < parts && (converged || parts == kLadderMaxParts); ++k) {
						for (int i = 0; i < 4; ++i)
							un[i] = us[i] + hs * (k == 0 ? fs[i] : 1.5 * fs[i] - 0.5 * fsPrev[i]);
						converged = step(us, fs, hs, un, tc, iterations) && converged;
						std::copy(fs, fs + 4, fsPrev);
						derivatives(tc, un, fs);
						std::copy(un, un + 4, us);
					}
				}
			}
			tally(stats[kSolverLadder], converged, iterations);
			// Commit the step: ladder state, derivatives, and the feedback-chain filters.
			for (int i = 0; i < 4; ++i)
				fPrev2[i] = fPrev[i];
			derivatives(tc, un, fPrev);
			for (int i = 0; i < 4; ++i)
				u[i] = un[i];
			const double w = hpC25.process(u[3]);
			const double amp = ampGain * std::tanh(w * kInv2Vt);
			out24 = hpC14.process(amp);
			const double wiper24 = resWiper * out24;
			const double q18 = hpC15.process(wiper24);
			hpC23.process(loopFollower * q18);

		} else {
			ladderCold = true;
		}

		const int requestedSlope = std::clamp(filterSlope, 0, 2);
		if (requestedSlope != filterSlopeActive) {
			filterSlopeFrom = filterSlopeActive;
			filterSlopeActive = requestedSlope;
			filterSlopeTransitionRemaining = std::max(1, int(fs * 0.01)); // 10 ms crossfade
			// An alternate ladder may have been inactive and frozen since its last selection. Start
			// it clean, then fade it in while the previous mode continues to run for the transition.
			auto resetAlternate = [](AlternateLadderState &s) {
				std::fill_n(s.u, 8, 0.0);
				std::fill_n(s.fPrev, 8, 0.0);
				std::fill_n(s.fPrev2, 8, 0.0);
				s.hpInput.s = 0.0;
				s.hpC25.s = s.hpC14.s = s.hpC15.s = s.hpC23.s = 0.0;
			};
			if (requestedSlope == 0)
				resetAlternate(ladder12);
			else if (requestedSlope == 2) {
				resetAlternate(ladder48);
				resetAlternate(ladder48b);
			}
		}

		// Match the small-signal -3 dB cutoff of the calibrated four-rung ladder.
		// The 48 dB mode is two four-rung sections in series. Each section is set about
		// 1.6x faster so their cascaded -3 dB point lands on the original 24 dB cutoff.
		// The scale fit is from the linearized cascade (first section unloaded, second
		// section loaded by Q21) over 3.7-32.5 uA and 35-90 kOhm loads. The original
		// four-rung path remains unchanged.
		const double caps12[2] = {0.018e-6, 0.033e-6};
		const double caps48[4] = {0.018e-6, 0.033e-6, 0.033e-6, 0.033e-6};
		double out12 = 0.0, out48 = 0.0;
		const bool run12 = ladderHeard && (filterSlopeActive == 0 ||
		                   (filterSlopeTransitionRemaining > 0 && filterSlopeFrom == 0));
		const bool run48 = ladderHeard && (filterSlopeActive == 2 ||
		                   (filterSlopeTransitionRemaining > 0 && filterSlopeFrom == 2));
		if (run12) {
			const double currentRatio = std::max(iF, 1e-9) / 7.677161e-6;
			const double loadRatio = rLoad / 55120.131183;
			const double currentScale12 = 0.15599 * std::pow(currentRatio, 0.289) * std::pow(loadRatio, 0.36);
			out12 = runAlternateLadder(ladder12, 2, caps12, xIn, iF,
			                           currentScale12, 1.0, stats[kSolverLadder12], false, false);
		}
		if (run48) {
			const double currentRatio = std::max(iF, 1e-9) / 7.677161e-6;
			const double loadRatio = rLoad / 55120.131183;
			const double currentScale48 = 1.6620 * std::pow(currentRatio, -0.04404) *
			                              std::pow(loadRatio, -0.04472);
			// A single eight-rung ladder has widely separated poles, so its 48 dB/octave
			// asymptote arrives well above the audible cutoff region. Use two calibrated
			// four-rung ladders in series instead: this gives a genuine cascade of two 24 dB
			// sections. The first section is unresonated and lightly loaded; the second retains
			// the normal Q21 output and resonance loop. The first ladder node directly drives
			// the second section, avoiding a duplicated output amplifier and coupling network.
			const double firstOut = runAlternateLadder(ladder48, 4, caps48, xIn, iF,
			                                           currentScale48, 0.0, stats[kSolverLadder48], true, false);
			const double secondIn = firstOut;
			out48 = runAlternateLadder(ladder48b, 4, caps48, secondIn, iF,
			                           currentScale48, 1.0, stats[kSolverLadder48], false, false);
		}

		const double selected = filterSlopeActive == 0 ? out12 :
						filterSlopeActive == 2 ? out48 : out24;
		double lowpassOut = selected;

		if (filterSlopeTransitionRemaining > 0) {
			const double previous = filterSlopeFrom == 0 ? out12 :
						filterSlopeFrom == 2 ? out48 : out24;
			const double total = std::max(1.0, fs * 0.01);
			const double mix = 1.0 - double(filterSlopeTransitionRemaining) / total;
			lowpassOut = previous + (selected - previous) * mix;
			--filterSlopeTransitionRemaining;
		}

		// Optional filter types replace the low-pass only; the original diode ladder keeps running
		// untouched underneath, so type 0 is bit-identical to before.
		{
			const int requestedType = std::clamp(filterType, 0, 2);
			if (requestedType != filterTypeActive) {
				filterTypeFrom = filterTypeActive;
				filterTypeActive = requestedType;
				filterTypeTransitionRemaining = std::max(1, int(fs * 0.01));
				if (requestedType != 0) {
					for (auto &c : xl[requestedType - 1])
						c = XLadderState{};
					xResInit = false;
				}
			}
			if (filterTypeActive != 0 || filterTypeTransitionRemaining > 0) {
				const double r = std::clamp(resWiper * devilfishFeedback, 0.0, 1.6);
				if (!xResInit) {
					xResSmooth = r;
					xResInit = true;
				}
				xResSmooth += smooth5ms(fs) * (r - xResSmooth);
				// The stage frequency is the 303 ladder's own ring frequency, so the same CUTOFF,
				// envelope and accent give the same pitch of self-oscillation on every type.
				const double fc = std::min(kXFc * ringHzForCurrent(iF), 0.3 * fs);
				const double a = std::tan(kPi * fc / fs);
				// Where the knob starts the loop oscillating: a real Minimoog's regeneration starts at
				// EMPHASIS 7.75 of 10 (its service notes, Reid's measurements); the SH-101's IR3109 filter
				// at RES 0.8-0.9. The 303's own ladder only gets there at the very top. These scale the
				// loop gain of the OTA and Moog types, so their self-oscillation starts about there.
				const double kFb0 = 4.04 * xResSmooth;
				const int tap = filterSlopeActive == 0 ? 2 : 4;
				const double kVtScale[2] = {2 * kVt * kOtaRange, 2 * kVt}; // the OTA's linear range is wider than a bare pair's
				auto runType = [&](int t) -> double {
					const double sc = kVtScale[t - 1];
					const double kFb = kFb0 * (t == 1 ? kOtaResScale : kMoogResScale);
					XLadderState *st = xl[t - 1];
					double y;
					if (filterSlopeActive == 2) {
						// 48 dB: an unresonated four-pole section ahead of the resonant one
						const double first = runXLadder(st[0], t, xIn / sc, std::tan(kPi * std::min(1.6 * fc, 0.3 * fs) / fs), 0.0, 4);
						y = runXLadder(st[1], t, first, a, kFb, 4);
					} else {
						y = runXLadder(st[0], t, xIn / sc, a, kFb, tap);
					}
					return y * sc * (t == 1 ? kOtaGain : kMoogGain) * xTrim(xResSmooth);
				};
				auto typeOut = [&](int t) { return t == 0 ? lowpassOut : runType(t); };
				const double sel = typeOut(filterTypeActive);
				if (filterTypeTransitionRemaining > 0) {
					const double prev = typeOut(filterTypeFrom);
					const double mix = 1.0 - double(filterTypeTransitionRemaining) / std::max(1.0, fs * 0.01);
					lowpassOut = prev + (sel - prev) * mix;
					--filterTypeTransitionRemaining;
				} else {
					lowpassOut = sel;
				}
			}
		}

		// LP, original ladder BP, and the independent SEM-inspired BP.
		const int requestedMode = std::clamp(filterMode, 0, 3);
		if (requestedMode != filterModeActive) {
			filterModeFrom = filterModeActive;
			filterModeActive = requestedMode;
			filterModeTransitionRemaining = std::max(1, int(fs * 0.01));

			if (requestedMode == 1) {
				std::fill_n(ladderBP.u, 8, 0.0);
				std::fill_n(ladderBP.fPrev, 8, 0.0);
				std::fill_n(ladderBP.fPrev2, 8, 0.0);
				ladderBP.hpInput.s = 0.0;
				ladderBP.hpC25.s = ladderBP.hpC14.s =
					ladderBP.hpC15.s = ladderBP.hpC23.s = 0.0;
				bpStageA = SemBandpassState{};
				bpStageB = SemBandpassState{};
				semResonanceInitialized = false;
			} else if (requestedMode == 2) {
				semBP.ic1eq = 0.0;
				semBP.ic2eq = 0.0;
				semResonanceInitialized = false;
			} else if (requestedMode == 3) {
				hpS.ic1eq = 0.0;
				hpS.ic2eq = 0.0;
				semResonanceInitialized = false;
			}
		}

		// BP and SEM share one smoothed resonance control (5 ms, no steps).
		const bool runBandpass = filterModeActive == 1 ||
			(filterModeTransitionRemaining > 0 && filterModeFrom == 1);
		const bool runSemBandpassMode = filterModeActive == 2 ||
			(filterModeTransitionRemaining > 0 && filterModeFrom == 2);
		const bool runHighpass = filterModeActive == 3 ||
			(filterModeTransitionRemaining > 0 && filterModeFrom == 3);
		double semCutoff = 0.0, semQ = 1.0, resShaped = 0.0;
		if (runBandpass || runSemBandpassMode || runHighpass) {
			semCutoff = ringHzForCurrent(iF);
			const double semResonanceTarget =
				std::clamp(resWiper * devilfishFeedback, 0.0, 1.0);
			if (!semResonanceInitialized) {
				semResonanceSmooth = semResonanceTarget;
				semResonanceInitialized = true;
			}
			const double semResonanceAlpha = smooth5ms(fs);
			semResonanceSmooth += semResonanceAlpha *
				(semResonanceTarget - semResonanceSmooth);
			resShaped = semResonanceSmooth * semResonanceSmooth;
		}

		// BP: a true, symmetric band-pass. Two identical 2-pole band-passes in
		// series centred on the cutoff (12 dB/oct on each side of the peak, equal
		// slopes both ways), resonance narrows the band. Unity-peak stages
		// (k * band), so the level stays steady as the band narrows.
		double bandpassOut = 0.0;
		if (runBandpass) {
			constexpr double bpQMin = 0.9;
			const double bpQMax = extendedResonance ? 30.0 : 14.0;
			const double bpQ = bpQMin * std::pow(bpQMax / bpQMin, resShaped);
			const double k = 1.0 / bpQ;
			constexpr double bpLimit = 30.0;
			const double s1 = k * runSemBandpass(bpStageA, xIn, semCutoff, k, fs, bpLimit);
			const double s2 = k * runSemBandpass(bpStageB, s1, semCutoff, k, fs, bpLimit);
			bandpassOut = kBandpassGain * s2;
		}

		// SEM: the Oberheim SEM state-variable band-pass. 12 dB/oct each side,
		// Q rises with resonance (band output peaks at Q, as the real SVF does),
		// up to self-oscillation at the top of the knob.
		double semBandpassOut = 0.0;
		if (runSemBandpassMode) {
			constexpr double semQMin = 0.55;
			const double semQMax = extendedResonance ? 120.0 : 40.0;
			// Damping falls smoothly with resonance; over the last stretch of the
			// knob it passes through zero (a touch of negative damping) so the
			// filter sings on its own, held in check by the integrator limit.
			double damping = 1.0 / (semQMin * std::pow(semQMax / semQMin,
				std::min(resShaped / 0.9, 1.0)));
			if (resShaped > 0.9)
				damping -= (damping + 0.004) * (resShaped - 0.9) / 0.1;
			constexpr double semLimit = 0.85;
			semBandpassOut = kSemGain * runSemBandpass(
				semBP, xIn, semCutoff, damping, fs, semLimit);
		}

		// HP: a 12 dB/oct high-pass on the same state-variable core, Butterworth (Q 0.707, -3 dB at the cutoff) with the
		// resonance knob at 0, the resonance peak rising with it up to self-oscillation, as the SEM does.
		double highpassOut = 0.0;
		if (runHighpass) {
			constexpr double hpQMin = 0.70710678;
			const double hpQMax = extendedResonance ? 120.0 : 40.0;
			double damping = 1.0 / (hpQMin * std::pow(hpQMax / hpQMin, std::min(resShaped / 0.9, 1.0)));
			if (resShaped > 0.9)
				damping -= (damping + 0.004) * (resShaped - 0.9) / 0.1;
			// The sweep starts at the bottom of the audio range and climbs like a Juno's high-pass: the ladder's ring frequency
			// (about 570 Hz with the cutoff knob down and a note playing, 4.9 kHz with it up) is turned into a position along
			// the knob's travel, and that position runs from about 20 Hz to about 3 kHz, evenly spread over the knob
			// (an envelope or accent can push it further up).
			const double ringPos = std::max(0.0, std::log(std::max(semCutoff, 1.0) / 569.0) / std::log(8.65));
			const double hpHz = 20.0 * std::pow(150.0, std::pow(ringPos, 0.6));
			highpassOut = kHpGain * runSvfHp(hpS, xIn, hpHz, damping, fs, 0.85);
		}

		auto outputForMode = [&](int mode) -> double {
			if (mode == 3)
				return highpassOut;
			if (mode == 1)
				return bandpassOut;
			if (mode == 2)
				return semBandpassOut;
			return lowpassOut;
		};

		const double modeSelected = outputForMode(filterModeActive);
		if (filterModeTransitionRemaining > 0) {
			const double previous = outputForMode(filterModeFrom);
			const double total = std::max(1.0, fs * 0.01);
			const double mix =
				1.0 - double(filterModeTransitionRemaining) / total;
			vcfOut = previous + (modeSelected - previous) * mix;
			--filterModeTransitionRemaining;
		} else {
			vcfOut = modeSelected;
		}

		vcfWiper = resWiper * vcfOut;
		return vcfOut;
	}

	// The VEG capacitor C42 (node N, Q31's base). The pulse charges C41 through D36 and R134 22k
	// and Q32 empties C42 through R132 100R; after the pulse C41 can only discharge through
	// Q32's own base, so Q32 keeps conducting for some 100 ms, sinking a few uA that hold C42
	// low against R123 1.5M from the rail: the VEG starts to fall about half as fast as R123
	// alone would let it (SPICE: tools/spice/env.cir). Q32 (2SC945, Ebers-Moll, tools/spice/
	// models-datasheet.lib) with R130 and R132 as a 200R limit on its collector current; both
	// capacitors step implicitly (C41 empties in microseconds through a fully on base).
	void stepVeg(double dt)
	{
		constexpr double is = 3.3e-14, bf = 300, br = 5;
		const double vE = 100 * iB32; // R130 carries the base current too
		// C41: f(v) rises with v. D36 starts from its last drop (from 0 its first solve each step
		// took 34 iterations).
		{
			double &vD = vdD36;
			double v = vb32;
			int it = 0;
			bool converged = false;
			for (; it < 30; ++it) {
				const auto net = [&](double x) {
					double i134 = 0;
					if (oneShot) {
						const double drive = 11.7 - x; // Q38 saturated
						if (drive > 0) {
							vD = kSignalDiode.solve(drive, 22e3, vD, stats[kSolverD36]);
							i134 = std::max(0.0, (drive - vD) / 22e3);
						}
					}
					const double iB = is / bf * junctionExpm1((x - vE) / kVt) +
					                  is / br * junctionExpm1((x - c42) / kVt);
					return x - vb32 - dt / 0.1e-6 * (i134 - iB);
				};
				const double fv = net(v);
				const double dv = 1e-6;
				const double slope = (net(v + dv) - fv) / dv;
				const double step = std::clamp(fv / slope, -0.05, 0.05);
				v -= step;
				if (std::abs(step) < 1e-9) {
					converged = true;
					break;
				}
			}
			tally(stats[kSolverC41], converged, converged ? it + 1 : it);
			vb32 = v;
			iB32 = is / bf * junctionExpm1((vb32 - vE) / kVt) +
			       is / br * junctionExpm1((vb32 - c42) / kVt);
		}
		// C42 (Q31's base current flows out into it): g(V) rises with V.
		{
			const auto iC32 = [&](double vN) {
				const double iCC = is * junctionExpm1((vb32 - vE) / kVt);
				const double iEC = is * junctionExpm1((vb32 - vN) / kVt);
				const double i = iCC - iEC * (1 + 1 / br);
				const double iR = std::max(vN - vE, 0.0) / 200 + 1e-12;
				return i > 0 ? i * iR / (i + iR) : i;
			};
			const auto g = [&](double vN) { return vN - c42 - dt / 1e-6 * ((kV12 - vN) / 1.5e6 + iB31 - iC32(vN)); };
			double v = c42;
			int it = 0;
			bool converged = false;
			for (; it < 30; ++it) {
				const double gv = g(v);
				const double dv = 1e-6;
				const double slope = (g(v + dv) - gv) / dv;
				const double step = std::clamp(gv / slope, -0.5, 0.5);
				v -= step;
				if (std::abs(step) < 1e-9) {
					converged = true;
					break;
				}
			}
			tally(stats[kSolverC42], converged, converged ? it + 1 : it);
			c42 = v;
		}
	}

	// The VCA's I_ABC input (IC15 pin 1) and what feeds it: Q31, the VEG's current source, from
	// GATE_INT through D35, R133 2.2k and R131 220k, and the accent current from C36 through R120
	// 22k and D27. Pin 1 is the BA662's diode-connected input with ~450 ohm in its emitter (~0.7 V,
	// tools/spice/ba662.lib), and Q31's base (C42) starts each note near 0 V, so Q31 starts
	// saturated: its base-collector junction conducts, and part of the accent current goes
	// through it into C42 instead of the VCA until C42 has charged (SPICE: tools/spice/env.cir).
	// Sets iVeg (Q31's collector current), iAcc (D27's), iE31, iB31 and q31Ve.
	// How close pin 1's current must settle (A). The solve's own noise (the D27 diode inside it) is
	// about 1e-9, so asking for 1e-11 only makes it iterate ~11 times where one step is as good as it
	// gets. The original tolerance stays for one voice (its exact output is kept); POLY (lite) uses 1e-9.
	double pinTolerance = 1e-11;
	void solvePin1()
	{
		// The 222.2k from GATE_INT sets the emitter current; V_E is last step's (a 0.1 V error
		// in it moves the current by 1 %).
		const double head = gateInt - q31Ve;
		double iE = 0;
		if (head > 0) {
			vdD35 = kSignalDiode.solve(head, 222.2e3, vdD35, stats[kSolverD35]);
			iE = std::max(0.0, (head - vdD35) / 222.2e3);
		}
		// Q31 (2SA733, Ebers-Moll, tools/spice/models-datasheet.lib) with its emitter current
		// given; iEC is the base-collector junction's transport current.
		constexpr double is31 = 3.3e-14, bf31 = 300, br31 = 5;
		double iC = 0, iD = 0, iEC = 0;
		// Pin 1's current i balances Q31's collector and D27: f(i) falls with i.
		const auto f = [&](double i) {
			const double vP = kVt * std::log1p(i / 5e-16) + 450 * i + cal.pin1ShiftV;
			iEC = is31 * junctionExpm1((vP - c42) / kVt);
			iC = (iE + iEC) / (1 + 1 / bf31) - iEC * (1 + 1 / br31);
			const double drive = c36 - vP;
			iD = 0;
			if (drive > 0) {
				vdD27 = kSignalDiode.solve(drive, 22e3, vdD27, stats[kSolverD27]);
				iD = std::max(0.0, (drive - vdD27) / 22e3);
			}
			return iC + iD - i;
		};
		double lo = 0, hi = iE + iAcc + 1e-6;
		int k = 0;
		for (; k < 60 && f(hi) > 0; ++k)
			hi *= 2;
		const bool bracketed = k < 60;
		double i = std::clamp(iAbcNow, lo, hi);
		double iPrev = i, fiPrev = 0;
		bool havePrev = false;
		int it = 0;
		bool converged = false;
		for (; it < 40; ++it) {
			const double fi = f(i);
			if (fi > 0)
				lo = i;
			else
				hi = i;
			// After the first step, use the secant from the previous pair: one f()
			// evaluation per iteration instead of two. The first step keeps the local
			// finite difference, and the bracket/bisection fallback below is unchanged.
			// A non-finite or non-negative slope falls back to bisection.
			double slope;
			if (havePrev && std::isfinite(fi) && std::isfinite(fiPrev)) {
				const double dx = i - iPrev;
				slope = dx != 0.0 ? (fi - fiPrev) / dx : 0.0;
			} else {
				const double di = 1e-3 * i + 1e-10;
				slope = (f(i + di) - fi) / di;
			}
			double next = slope < 0 ? i - fi / slope : 0.5 * (lo + hi);
			if (!(next > lo && next < hi))
				next = 0.5 * (lo + hi);
			const bool done = std::abs(next - i) < pinTolerance;
			iPrev = i;
			fiPrev = fi;
			havePrev = true;
			i = next;
			if (done || hi - lo < pinTolerance) {
				converged = true;
				break;
			}
		}
		// With the VCA all but shut (i under a nanoamp) the slope's difference step (1e-10) is a
		// third of i, and Newton can bounce between the bracket's ends for ever, ~2e-11 apart
		// (2026-11-16: a few samples in a million with the knobs jumping). Bisection finishes it.
		// The tolerance is absolute (1e-11 A): below a nanoamp, in a note's first ~0.2 ms and
		// the end of its release, it leaves i good to tens of per cent only (docs/improvements.md).
		int iterations = converged ? it + 1 : it;
		while (!converged && iterations < 100) {
			i = 0.5 * (lo + hi);
			if (f(i) > 0)
				lo = i;
			else
				hi = i;
			converged = hi - lo < pinTolerance;
			++iterations;
		}
		tally(stats[kSolverPin1], bracketed && converged, k + iterations);
		f(i);
		iVeg = iC;
		iAcc = iD;
		iE31 = iE;
		iB31 = iE - iC;
		q31Ve = c42 + kVt * std::log1p(std::max(0.0, (iE + iEC) / (1 + 1 / bf31)) / is31);
	}

	// ------------------------------------------------------------------ VCA (runs at fs)
	double vcaStep(double iAbc)
	{
		// Two series R-C branches into R124 2.2k: VCF OUT via R121 220k + C21 10 nF, and the
		// resonance wiper via R122 100k + C22 10 nF.
		const double r1 = 220e3 + 2.2e3, r2 = 100e3 + 2.2e3, c = 10e-9;
		// Trapezoidal series RC: i = (v - vc)/r, vc' = i/c
		const double g1 = h / (2 * r1 * c), g2 = h / (2 * r2 * c);
		const double i1 = (vcfOut - c21) / (r1 * (1 + g1));
		const double i2 = (vcfWiper - c22) / (r2 * (1 + g2));
		c21 += h / c * i1;
		c22 += h / c * i2;
		double vin = 2.2e3 * (i1 + i2);
		if (noiseSigma > 0)
			vin += noiseSigma * gaussian();
		// BA662 (tools/spice/ba662.lib: the chip as reverse engineered from an original, with its
		// clones' data sheets): a bipolar pair into Wilson mirrors, output current
		// I_ABC tanh(vin/2Vt) into ~52.5k, less the pair's losses. Its base currents through
		// R124/R125 and its emitter resistance attenuate the input more as I_ABC rises (-0.15 dB
		// at 48 uA, -0.6 dB at 170 uA), and the output saturates at 98.5 % of I_ABC (SPICE).
		const double vEff = vin / (1 + iAbc / 2.5e-3);
		const double v = 0.985 * iAbc * std::tanh(vEff / (2 * kVt)) * 52.5e3;
		// Swing about the ~5.3 V bias at pin 8: down to ~0.8 V, where the OTA's NPN mirror and
		// the buffer's current sink saturate; up as far as the buffer's 10k pull-up from the rail
		// can lift pin 8 against its load through C38 (VOLUME, R155 and the mixer): 4.7 V at full
		// VOLUME, 5.4 V lower down (setVolume).
		// The units Lemus plays saturate sooner (cal.vcaSwing, docs/model.md).
		return sharpLimit(v, (v >= 0 ? vcaTop : 4.5) * cal.vcaSwing);
	}

	// VOLUME (VR8 50k A, pin 1 to ground) with R155 47k and Q34's emitter (~3.4k) on its wiper:
	// the load on the BA662's output, which sets its top (vcaTop), and the wiper's share.
	static constexpr double kMixerIn = 50.4e3;
	double volShare = 1, vcaTop = 4.7;
	void setVolume(double volumeKnob)
	{
		const double x = taperA(volumeKnob);
		const double ra = 50e3 * x + 1, rb = 50e3 * (1 - x) + 1; // ra: wiper to ground
		const double rw = ra * kMixerIn / (ra + kMixerIn);
		volShare = rw / (rb + rw);
		vcaTop = (kV12 - 5.29) * (rb + rw) / (rb + rw + 10e3);
	}

	double outputStage(double vca)
	{
		// C38 -> VR8 50k A -> R155 47k into Q34's emitter, gain -R153/(R155 + Z_in): Q34's
		// emitter is not quite a virtual ground (~3.4k at its few uA, SPICE: tools/spice/out.cir),
		// so the stage gains 1.98, not 2.13.
		const double vw = vca * volShare;
		double v = -vw * 100e3 / kMixerIn;
		v = hpOut.process(v);
		// Q33/Q34 class-A mixer: the output idles at ~4.1 V on the 11.8 V rail, so it clips
		// asymmetrically: Q33 saturates ~6.9 V above idle, and the output can't fall far below
		// 0 V (Q33 off, R160 to ground), ~4.25 V below (SPICE).
		return hardLimit(v, v >= 0 ? 6.9 : 4.25);
	}
};

// ====================================================================== Voice

double fullCutOffHz(const Calibration &c)
{
	auto v = std::make_unique<Voice::Impl>();
	v->cal = c;
	v->applyCalibration();
	return v->fullCutOffRingHz();
}

Voice::Voice() : m_impl(std::make_unique<Impl>()) {}
Voice::~Voice() = default;

void Voice::setCalibration(const Calibration &c)
{
	m_cal = c;
	m_impl->cal = c;
	m_impl->applyCalibration();
}

int Voice::baseStagesFor(double hostRate)
{
	int stages = 0;
	while (stages < 3 && hostRate * (1 << stages) < 176000)
		++stages;
	return stages;
}

void Voice::prepare(double hostRate, int maxBlockSize, int wantStages)
{
	m_hostRate = hostRate;
	for (auto &st : m_impl->stats)
		st = {};
	m_restarts = 0;
	m_baseStages = baseStagesFor(hostRate);
	const int stages = wantStages < 0 ? m_baseStages : std::clamp(wantStages, 0, 3);
	m_switchTo = -1;
	m_fadeOut = m_fadeIn = 0;
	// One decimator per stage count, all designed now, so the quality switch can change the
	// oversampling on the audio thread without allocating or designing filters.
	for (int i = 0; i < 4; ++i)
		m_decimators[i].setStages(i);
	m_stages = stages;
	m_factor = 1 << stages;
	m_rate = hostRate * m_factor;
	m_work.assign(8, 0.0f);
	m_lfoBuffer.assign(size_t(std::max(0, maxBlockSize)) * 8u, 0.0f);
	m_lfo2Buffer.assign(size_t(std::max(0, maxBlockSize)) * 8u, 0.0f);
	m_lfo3Buffer.assign(size_t(std::max(0, maxBlockSize)) * 8u, 0.0f);
	m_impl->cal = m_cal;
	m_impl->setRates(m_rate, hostRate);
	reset();
}

void Voice::advanceLfo(int n, double bpm)
{
    if (m_controls.lfo3Depth > 0.0) // LFO 3 first: it may set the pace of LFO 1 or 2
        advanceLfoOne(n, bpm, 2);
    advanceLfoOne(n, bpm, 0);
    if (m_controls.lfo2Depth > 0.0)
        advanceLfoOne(n, bpm, 1);
}

// which = 0: LFO 1, 1: LFO 2 (each with its own rate, wave and mode)
void Voice::advanceLfoOne(int n, double bpm, int which)
{
    std::vector<float> &lfoBuffer = which == 2 ? m_lfo3Buffer : which ? m_lfo2Buffer : m_lfoBuffer;
    double &lfoPhase = which == 2 ? m_lfo3Phase : which ? m_lfo2Phase : m_lfoPhase;
    float &lfoHeld = which == 2 ? m_lfo3Held : which ? m_lfo2Held : m_lfoHeld;
    uint32_t &lfoRandom = which == 2 ? m_lfo3Random : which ? m_lfo2Random : m_lfoRandom;
    if (n <= 0 || lfoBuffer.empty())
        return;

    const Controls &k = m_controls;
    double rateIn = which == 2 ? k.lfo3Rate : which ? k.lfo2Rate : k.lfoRate;
    if (which < 2 && k.lfo3Depth > 0.0 && k.lfo3Destination == 6 + which) // LFO 3 sets the pace: up to half the knob's range either way
        rateIn += 0.5 * double(m_lfo3Last) * std::clamp(k.lfo3Depth, 0.0, 1.0);
    if (which < 2 && k.env2Depth != 0.0 && k.env2Destination == 2 + which) // ENV 2 sets the pace: half the knob's range either way
        rateIn += 0.5 * std::clamp(m_impl->env2, 0.0, 1.0) * std::clamp(k.env2Depth, -1.0, 1.0);
    const double rateControl = std::clamp(rateIn, 0.0, 1.0);
    const double sampleRate = std::max(1.0, m_rate);


    double phaseIncrement = 0.0;
    if ((which == 2 ? k.lfo3Mode : which ? k.lfo2Mode : k.lfoMode) == 1) {
        const int division = std::clamp(
            int(std::lround(rateControl * 15.0)), 0, 15);
        const double safeBpm = std::clamp(bpm, 1.0, 1000.0);
        phaseIncrement = safeBpm /
            (60.0 * tb303::lfo::divisions[size_t(division)].beats * sampleRate);
    } else {
        constexpr double minHz = 0.07;
        constexpr double maxHz = 20000.0;
        const double hz = minHz * std::pow(maxHz / minHz, rateControl);
        phaseIncrement = std::min(hz, sampleRate * 0.45) / sampleRate;
    }

    const double dt = std::clamp(phaseIncrement, 0.0, 0.45);

    auto polyBlep = [](double t, double step) -> double {
        if (step <= 0.0)
            return 0.0;
        if (t < step) {
            const double x = t / step;
            return x + x - x * x - 1.0;
        }
        if (t > 1.0 - step) {
            const double x = (t - 1.0) / step;
            return x * x + x + x + 1.0;
        }
        return 0.0;
    };

    auto nextRandom = [&lfoRandom]() -> float {
        uint32_t x = lfoRandom;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        lfoRandom = x ? x : 0x6D2B79F5u;
        return float(double(lfoRandom) / 2147483647.5 - 1.0);
    };

    auto waveform = [&](int shape, double phase, float held) -> double {
        switch (shape) {
        case 0:
            return std::sin(2.0 * kPi * phase);
        case 1:
            return 1.0 - 4.0 * std::abs(phase - 0.5);
        case 2:
            return 2.0 * phase - 1.0 - polyBlep(phase, dt);
        case 3: {
            double value = phase < 0.5 ? 1.0 : -1.0;
            value += polyBlep(phase, dt);
            double shifted = phase + 0.5;
            if (shifted >= 1.0)
                shifted -= 1.0;
            value -= polyBlep(shifted, dt);
            return value;
        }
        case 4:
            return held;
        case 5:
            return nextRandom();
        default:
            return 0.0;
        }
    };
    m_lfoFactor = m_factor;
    const int totalSamples = n * m_factor;
    const size_t sampleCount = std::min(
        size_t(totalSamples), lfoBuffer.size());

    const bool heard = (which == 2 ? k.lfo3Depth : which ? k.lfo2Depth : k.lfoDepth) > 0.0;
    const float roundK = k.declick ? float(1.0 - std::exp(-1.0 / (0.0015 * sampleRate))) : 1.0f; // (sampleRate is already the oversampled rate)
    float &rounded = m_lfoSmooth[which];
    for (size_t i = 0; i < sampleCount; ++i) {
        const int shape = std::clamp(which == 2 ? k.lfo3Wave : which ? k.lfo2Wave : k.lfoWave, 0, 5);
        // DEPTH at zero: nothing reads the wave but the last value (NOISE still draws its random numbers)
        if (!heard && shape != 5 && i + 1 < sampleCount)
            ;
        else {
            const float raw = float(waveform(shape, lfoPhase, lfoHeld));
            if (k.declick) { rounded += roundK * (raw - rounded); lfoBuffer[i] = rounded; } // DECLICK: no hard corners
            else { rounded = raw; lfoBuffer[i] = raw; }
        }

        lfoPhase += phaseIncrement;
        if (lfoPhase >= 1.0) {
            lfoPhase -= std::floor(lfoPhase);
            lfoHeld = nextRandom();
        }
    }
    if (sampleCount > 0)
        (which == 2 ? m_lfo3Last : which ? m_lfo2Last : m_lfoLast) = lfoBuffer[sampleCount - 1];
}

double Voice::latencySamples() const
{
	return m_decimators[m_stages].latency();
}

// Changes the oversampling (0 to 3 stages = 1x to 8x host rate). Clamped; does nothing if unchanged. The circuit is not
// restarted: its voltages carry over to the new rate, so a held note goes on, and the step is hidden by a fade of a few
// milliseconds (render). `fade` false: the voice is silent, so it changes at once.
void Voice::setStages(int stages, bool fade)
{
	stages = std::clamp(stages, 0, 3);
	if (stages == this->stages())
		return;
	if (stages == m_stages) { // changed back before the switch was made: carry on, coming back up from where the fade had got to
		m_switchTo = -1;
		m_fadeIn = std::max(0, fadeLength() - m_fadeOut);
		m_fadeOut = 0;
		return;
	}
	if (!fade) {
		m_switchTo = -1;
		m_fadeOut = m_fadeIn = 0;
		switchStages(stages);
		return;
	}
	if (m_switchTo < 0)
		m_fadeOut = std::max(1, std::min(fadeLength(), fadeLength() + kSwitchSettle - m_fadeIn)); // (from where a fade-in had got to)
	m_fadeIn = 0;
	m_switchTo = stages;
}

void Voice::switchStages(int stages)
{
	m_stages = stages;
	m_factor = 1 << stages;
	m_rate = m_hostRate * m_factor;
	m_decimators[m_stages].reset();
	m_impl->changeRate(m_rate, m_hostRate);
}

void Voice::reset()
{
	auto &v = *m_impl;
	const Calibration cal = v.cal;
	const double rate = m_rate, host = m_hostRate;
	SolverStats stats[kSolverCount];
	std::copy(v.stats, v.stats + kSolverCount, stats);
	*m_impl = Impl();
	m_impl->cal = cal;
	std::copy(stats, stats + kSolverCount, m_impl->stats);
	m_impl->setRates(rate, host);
	for (auto &d : m_decimators)
		d.reset();
	m_lines = CpuLines();
	m_retrigger = false;
	m_needsReset = false;
	// Settle the bias networks (shaper emitter, coupling caps) with the gate off.
	std::vector<float> scratch(size_t(m_hostRate * 0.05) + 1);
	for (int i = 0; i < 12; ++i)
		renderCore(scratch.data(), int(scratch.size()), nullptr, nullptr, 0);
	m_needsReset = false;
}

void Voice::setLines(const CpuLines &lines, unsigned triggers, int velocity, bool midiSource)
{
	const bool newTrigger = triggers != m_triggers &&
		lines.gate && !lines.slide;

	if (newTrigger && m_lines.gate)
		m_retrigger = true;

	m_triggers = triggers;
	m_lines = lines;

	if (newTrigger)
	{
		m_impl->auxEnvVelocity = std::clamp(velocity, 1, 127) / 127.0;
		m_impl->midiVelocity = midiSource
			? std::clamp(velocity, 1, 127) / 127.0
			: 1.0;
		m_impl->midiVelocityActive = midiSource;
	}
}

Voice::Probe Voice::probe() const
{
	const auto &v = *m_impl;
	Probe p;
	p.cvVolts = v.vCv;
	p.vcoHz = v.vcoHz;
	p.vcfHz = Impl::ringHzForCurrent(v.ifNow);
	p.meg = v.meg;
	p.veg = std::max(0.0, v.iVeg);
	p.gate = v.gateInt;
	p.accentSweep = v.sweepWiper;
	for (int s = 0; s < kSolverCount; ++s) {
		p.solvers[s] = v.stats[s];
		p.solver += v.stats[s];
	}
	p.restarts = m_restarts;
	return p;
}

void Voice::render(float *out, int n, float *s1, float *tp6)
{
	int done = 0;
	if (m_switchTo >= 0) { // a change of oversampling: 2 ms down to silence, the change, then 2 ms up again (below)
		const int len = fadeLength();
		const int part = std::min(n, m_fadeOut);
		renderCore(out, part, s1, tp6, 0);
		for (int i = 0; i < part; ++i)
			out[i] *= float(--m_fadeOut) / float(len);
		if (m_fadeOut > 0)
			return;
		switchStages(m_switchTo);
		m_switchTo = -1;
		m_fadeIn = len + kSwitchSettle; // first the new down-sampling filter fills, unheard
		done = part;
	}
	if (done >= n)
		return;
	renderCore(out + done, n - done, s1 ? s1 + done : nullptr, tp6 ? tp6 + done : nullptr, done);
	if (m_fadeIn > 0) {
		const int len = fadeLength();
		for (int i = done; i < n && m_fadeIn > 0; ++i, --m_fadeIn)
			out[i] *= std::clamp(float(len - m_fadeIn) / float(len), 0.0f, 1.0f);
	}
}

// lfoFrom: how many host samples into the LFO buffers this call starts.
void Voice::renderCore(float *out, int n, float *s1, float *tp6, int lfoFrom)
{
	if (m_needsReset) {
		m_needsReset = false;
		reset();
	}
	auto &v = *m_impl;
	Controls k = m_controls;
	if (k.mpeCutoff != 0.0)
		k.cutoff = std::clamp(k.cutoff + k.mpeCutoff, 0.0, 1.0);
	if (k.mpeEnvMod != 0.0)
		k.envMod = std::clamp(k.envMod + k.mpeEnvMod, 0.0, 1.0);
	// The knobs through their dials (Calibration::cutoffDialLow ...).
	const auto dial = [](double x, double lo, double hi) { return std::clamp((x - lo) / (hi - lo), 0.0, 1.0); };
	k.resonance = dial(k.resonance, v.cal.resDialLow, v.cal.resDialHigh);
	k.accent = dial(k.accent, v.cal.accentDialLow, v.cal.accentDialHigh);
	k.cutoff = dial(k.cutoff, v.cal.cutoffDialLow, v.cal.cutoffDialHigh);
	k.envMod = dial(k.envMod, v.cal.envModDialLow, v.cal.envModDialHigh);
	k.decay = dial(k.decay, v.cal.decayDialLow, v.cal.decayDialHigh);
	// TUNING: 50k B pot; the expo sees a fraction of its wiper (§3.2).
	v.tuneOct = (taperB(k.tuning) - 0.5) * 2 * v.cal.tuningRangeCents / 1200;
	const double tuneBase = v.tuneOct;
	const double bendStep = 1 - std::exp(-v.hv * m_factor / 0.004); // 4 ms: a stream of bend messages glides
	v.setVolume(k.volume);
	const int waveformMode = std::clamp(k.waveformMode, 0, 2);
	const bool square = waveformMode == 2;
	const bool sidOn = k.sid;
	// LFO 3 > VCO: the wave's shape moves (the SID pulse width here, the user-wave position below), smoothed where it is used
	const double lfo3Shape = k.lfo3Depth > 0.0 && k.lfo3Destination == 4 ? 0.45 * double(m_lfo3Last) * std::clamp(k.lfo3Depth, 0.0, 1.0) : 0.0;
	// ENV 2 > VCO: the same shape moves, swept by the envelope
	const double env2Shape = k.env2Depth != 0.0 && k.env2Destination == 5 ? 0.45 * std::clamp(v.env2, 0.0, 1.0) * std::clamp(k.env2Depth, -1.0, 1.0) : 0.0;
	const double sidPw = std::clamp(k.sidPulseWidth + lfo3Shape + env2Shape, 0.0, 1.0);
	const double slideTau = 22e-3 * (1.0 + 5.0 * std::clamp(k.slideTime, 0.0, 1.0));
	const double slideStep = 1 - std::exp(-v.hv / slideTau);
	// Values that depend only on the controls: worked out once per call, not at every internal sample.
	const double overdriveResistance = 222.2e3; // the stock R62; DIST is a saturator now, not a lower input resistance
	const double distAmount = std::clamp(k.overdrive, 0.0, 1.0);
	const double distBreak = std::clamp(k.overdrive - 1.0, 0.0, 1.0); // the top of the knob: the sound breaks up
	const bool distOn = distAmount > 0.0;
	const int distShape = std::clamp(k.driveShape, 0, 6);
	if (distOn && distShape >= 4)
		v.pedalRate();
	const bool distPost = k.drivePost;
	// Past 1 the drive goes on up, 32 dB more at the top (FOLD: five times the folds), and a second, lopsided stage after the
	// filter breaks up what the filter would have smoothed again: it fades in over the first part of that travel.
	const double distDrive = (distShape == 3 ? 1.0 + 5.0 * std::pow(distAmount, 1.2) : 1.0 + 24.0 * std::pow(distAmount, 1.6)) *
	                         (distBreak > 0.0 ? std::pow(distShape == 3 ? 5.0 : 40.0, distBreak) : 1.0);
	const double brkDrive = distBreak > 0.0 ? 1.5 * std::pow((distShape == 3 ? 30.0 : 60.0) / 1.5, distBreak) : 1.0, brkBias = 0.45 * distBreak, brkMix = std::min(1.0, distBreak / 0.25) * (distShape == 4 ? 0.5 : 1.0); // (OD stays an overdrive: half of it)
	double brkNorm = 1.0;
	if (distBreak > 0.0) { // as distNorm: a filter output of reference size keeps its RMS level
		double acc = 0.0, mean = 0.0;
		constexpr int kN = 64;
		for (int i = 0; i < kN; ++i) {
			const double c = Voice::Impl::breakCurve(distShape, brkDrive * std::sin(6.283185307179586 * (i + 0.5) / kN) + brkBias);
			acc += c * c / kN;
			mean += c / kN;
		}
		brkNorm = std::sqrt(std::max(1e-9, acc - mean * mean)) / 0.7071067811865476;
	}
	// Level: the stage is normalised so a signal of reference size (kDistRef, in stage units) keeps the same RMS level at every
	// drive: turning DIST up changes the tone and not the loudness, and the first notch of the knob no longer jumps. (Dividing by
	// the curve's full-scale value, as before, made quiet signals jump 10 to 20 dB louder.) kDistMatchDb then trims each filter
	// mode to the loudness of the stage this one replaced, measured over the factory presets, ramped in over the first 30 % of the knob.
	static const double kDistMatchDb[4] = {0.0, 0.8, 0.0, 0.0};
	const double distMatch = std::pow(10.0, kDistMatchDb[std::clamp(k.filterMode, 0, 3)] * std::min(1.0, distAmount / 0.3) / 20.0);
	double distNorm = 1.0;
	static const double kShapeLevel[7] = {1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0}; // OD, FUZZ and AMP: as loud as TUBE
	if (distOn) {
		constexpr double kDistRef = 0.5;
		constexpr int kN = 64;
		double acc = 0.0;
		for (int i = 0; i < kN; ++i) {
			const double c = Voice::Impl::driveCurve(distShape, distDrive * kDistRef * std::sin(6.283185307179586 * (i + 0.5) / kN));
			acc += c * c;
		}
		distNorm = std::max(1e-3, std::sqrt(acc / kN) / (kDistRef * 0.7071067811865476)) * distMatch * kShapeLevel[distShape];
	}
	const double distTight = distOn && k.driveTight > 0.0 ? 1.0 - std::exp(-6.283185307 * 15.0 * std::pow(40.0, std::clamp(k.driveTight, 0.0, 1.0)) * v.h) : 0.0;
	const double distDc = distOn ? 1.0 - std::exp(-6.283185307 * 8.0 * v.h) : 0.0;
	const double octaveRatio = std::exp2(double(std::clamp(k.subOctave, -2, 2)));
	const double fineCents = (std::clamp(k.subFineTune, 0.0, 1.0) - 0.5) * 200.0;
	const double fineRatio = std::exp2(fineCents / 1200.0);
	const double subLevelNow = std::clamp(k.subLevel, 0.0, 1.0);
	const int controlDiv = std::clamp(k.controlDiv, 1, 8);
	const bool subHeard = k.subSync || subLevelNow > 0.0; // SUB LEVEL 0 adds exactly nothing: skip the SUB's waveform
	for (int s = 0; s < n; ++s) {
		if (k.pitchBend != 0.0 || v.bendSm != 0.0) { // pitch wheel / MPE; exactly nothing while it is at rest
			v.bendSm += (k.pitchBend - v.bendSm) * bendStep;
			if (k.pitchBend == 0.0 && std::fabs(v.bendSm) < 1e-6)
				v.bendSm = 0.0;
			v.tuneOct = tuneBase + v.bendSm / 12.0;
		}
		// ECO: the envelope circuit is worked out every controlDiv host samples instead of every one (its output is
		// glided between, as it always was across one sample). 1 is the exact path.
		if (v.ctlPos >= controlDiv)
			v.ctlPos = 0;
		if (v.ctlPos == 0) {
			const double hcOne = v.hc;
			v.hc = hcOne * controlDiv;
			v.controlStep(k, m_lines, m_retrigger);
			v.hc = hcOne;
			m_retrigger = false;
		}
		const int ctlAt = v.ctlPos++ * m_factor, ctlSpan = controlDiv * m_factor;
		const double lfoDepth = std::clamp(k.lfoDepth, 0.0, 1.0);
		const int lfoDestination = std::clamp(k.lfoDestination, 0, 3);
		const double lfo2Depth = std::clamp(k.lfo2Depth, 0.0, 1.0);
		const int lfo2Destination = std::clamp(k.lfo2Destination, 0, 3);
		const double lfo3Depth = std::clamp(k.lfo3Depth, 0.0, 1.0);
		const int lfo3Dest = std::clamp(k.lfo3Destination, 0, 7);
		// LFO 3's targets in the LFOs' own numbering (1 VCO pitch, 2 VCA, 3 SUB); FM is handled where the FM is made
		const int lfo3AsDest = lfo3Dest == 0 ? 1 : lfo3Dest == 3 ? 2 : lfo3Dest == 5 ? 3 : -1;
		const bool env2On = k.env2Depth != 0.0;
		const double env2Amount = env2On ? std::clamp(v.env2, 0.0, 1.0) * std::clamp(k.env2Depth, -1.0, 1.0) : 0.0; // ENV 2, signed by its depth
		const double lnPrev = v.lnIfPrev, lnNow = v.lnIfNow;
		for (int j = 0; j < m_factor; ++j) {
            const size_t lfoIndex =
                size_t(s + lfoFrom) * size_t(m_lfoFactor) + size_t(j * m_lfoFactor / m_factor);
            const bool lfoActive =
                lfoDepth > 0.0 && lfoIndex < m_lfoBuffer.size();
            const double lfoAmount = lfoActive
                ? double(m_lfoBuffer[lfoIndex]) * lfoDepth : 0.0;
            const bool lfo2Active =
                lfo2Depth > 0.0 && lfoIndex < m_lfo2Buffer.size();
            const double lfo2Amount = lfo2Active
                ? double(m_lfo2Buffer[lfoIndex]) * lfo2Depth : 0.0;
            const bool lfo3Active = lfo3Depth > 0.0 && lfoIndex < m_lfo3Buffer.size();
            const double lfo3Amount = lfo3Active ? double(m_lfo3Buffer[lfoIndex]) * lfo3Depth : 0.0;
            // Each LFO feeds its own destination; two or three on the same one add.
            auto toDest = [&](int d) {
                return (lfoActive && lfoDestination == d ? lfoAmount : 0.0) +
                       (lfo2Active && lfo2Destination == d ? lfo2Amount : 0.0) +
                       (lfo3Active && lfo3AsDest == d ? lfo3Amount : 0.0);
            };
            const double lfoVcoAmount = toDest(1);
            const bool lfoToVco = (lfoActive && lfoDestination == 1) || (lfo2Active && lfo2Destination == 1) || (lfo3Active && lfo3AsDest == 1);
            // (exp of zero is exactly one: with the LFOs off nothing needs working out)
            const double lfoSubAmount = toDest(3), lfoFilterAmount = toDest(0), lfoVcaAmount = toDest(2);
            const double lfoVcoRatio = lfoVcoAmount == 0.0 ? 1.0 : std::exp2(lfoVcoAmount);
            const double lfoSubRatio = lfoSubAmount == 0.0 ? 1.0 : std::exp2(lfoSubAmount);
            const double lfoFilterGain = lfoFilterAmount == 0.0 ? 1.0 : std::exp(lfoFilterAmount * std::log(4.0));
            const double lfoVcaGain = lfoVcaAmount == 0.0 ? 1.0 : std::exp(lfoVcaAmount * std::log(4.0));

			const double frac = double(ctlAt + j + 1) / ctlSpan;
			const double baseIF = std::exp(lnPrev + (lnNow - lnPrev) * frac);
			const double iAbcBase = v.iAbcPrev + (v.iAbcNow - v.iAbcPrev) * frac;
			const double iAbcShaped = (k.vcaRelease <= 0.0)
				? iAbcBase
				: std::max(iAbcBase, v.vcaReleasePrev +
					(v.vcaReleaseCurrent - v.vcaReleasePrev) * frac);
			const double iAbcRaw = (k.vcaAttack > 0.0 && k.vcaAttackDest != 1)
				? v.iAttPrev + (v.iAttNow - v.iAttPrev) * frac // VCA ATTACK: the pad envelope
				: k.drone ? std::max(iAbcShaped, v.iAbcPeak) : iAbcShaped; // DRONE: the VCA never closes
			const double iAbc = k.declick ? v.declickVca(iAbcRaw) : (v.dcIabc = iAbcRaw); // DECLICK: the VCA's edges rounded
			// VCO at twice the internal rate, halved by a half-band filter.
			const bool userWaveOn = k.userWave && k.userTable != nullptr && k.userTable->valid();
			const int uniVoices = std::clamp(k.unisonVoices, 1, 7);
			const bool uniOn = uniVoices > 1 && waveformMode != 1; // SUB mode stacks the sub oscillator instead (below)
			const double uniScale = 1.0 / std::sqrt(double(uniVoices));
            for (int o = 0; o < 2; ++o) {
                // Slide RC on the CV, then the saw and (always running) the square shaper.
                if (m_lines.slide)
                    v.vCv += (v.vDac - v.vCv) * slideStep;
                else
                    v.vCv = v.vDac;

                const double baseVcoCv = v.vCv;
                if (lfoToVco && std::abs(v.cal.vcoScale) > 1e-12)
                    v.vCv += lfoVcoAmount / v.cal.vcoScale;
                // Pitch envelope: the MEG (the filter's decay envelope) bends the pitch, up to two octaves.
                if (k.pitchEnv != 0.0 && std::abs(v.cal.vcoScale) > 1e-12)
                    v.vCv += k.pitchEnv * 2.0 * std::clamp(v.meg / v.cal.megPeakV, 0.0, 1.0) / v.cal.vcoScale;
                bool mainVcoReset = false;
                const double saw = v.sawStep(mainVcoReset);
                v.vCv = baseVcoCv;
                v.fmPhase += v.vcoHz * v.hv;
                v.fmPhase -= std::floor(v.fmPhase);

                // The square shaper runs even in SAW so that switching to SQUARE finds it settled. In POLY (lite) it
                // is left alone while SAW is selected: its state simply waits where it stopped.
                // SID: the transistor shaper (the costly Newton solve) is skipped; its state waits where it stopped.
                const double sq = (!sidOn && (square || !k.lite)) ? v.squareStep(saw, square, overdriveResistance) : saw;
                double mainOsc = waveformMode == 1 ? kVref : (square ? sq : saw);
                if (sidOn && waveformMode != 1)
                    mainOsc = v.sidStep(square, sidPw);
                // USER WAVE: a layer on top of whichever wave is chosen (SAW, SUB or SQR). The saw's own ramp phase drives the table, so pitch, slide, LFO, pitch envelope and sync all work as for the saw
                const double userPosNow = std::clamp((k.userPosLfo == 0 ? k.userPos : k.userPos + (k.userPosLfo == 1 ? lfoAmount : lfo2Amount)) + (lfo3Dest == 4 ? 0.45 * lfo3Amount : 0.0) + env2Shape, 0.0, 1.0);
                if (userWaveOn)
                    m_userPosShown = float(userPosNow); // for the table display: where the LFOs have moved it
                mainOsc += v.userLayer(userWaveOn ? k.userTable : nullptr, userPosNow, std::clamp(k.userLevel, 0.0, 1.0));
                // UNISON: copies of the main waveform, detuned and mixed in; scaled so the stack's loudness stays about level
                if (uniOn) {
                    constexpr double centre = 0.5 * (10.85 + 5.6), jump = 10.85 - 5.6;
                    double extra;
                    if (sidOn) {
                        const double pw = v.sidPwSm < 0 ? sidPw : v.sidPwSm;
                        extra = v.unisonRun(v.uniPhase, uniVoices, k.unisonSpread, v.vcoHz, [&](double ph, double dt) {
                            double w;
                            if (square) {
                                const int reg = std::clamp(int(pw * 4096.0), 0, 4095);
                                const double edge = reg / 4096.0;
                                w = ph >= edge ? 1.0 : 0.0;
                                if (reg > 0) { double q = ph - edge; q -= std::floor(q); w += 0.5 * polyBlep(q, dt); }
                                w -= 0.5 * polyBlep(ph, dt);
                                if (reg == 0) w = 1.0;
                            } else {
                                w = double(Voice::Impl::sidDac()[size_t(std::min(int(ph * 4096.0), 4095))]) - 0.5 * polyBlep(ph, dt);
                            }
                            return jump * (w - 0.5);
                        });
                    } else if (square) {
                        constexpr double amp = 1.66; // the square shaper's swing is about 3.3 V
                        extra = v.unisonRun(v.uniPhase, uniVoices, k.unisonSpread, v.vcoHz, [&](double ph, double dt) {
                            double q = ph - 0.5; q -= std::floor(q);
                            return (ph < 0.5 ? amp : -amp) + amp * polyBlep(ph, dt) - amp * polyBlep(q, dt);
                        });
                    } else {
                        extra = v.unisonRun(v.uniPhase, uniVoices, k.unisonSpread, v.vcoHz, [&](double ph, double dt) { return 0.5 * jump * (1.0 - 2.0 * ph) + 0.5 * jump * polyBlep(ph, dt); });
                    }
                    if (userWaveOn) { // the user wave's layer is stacked too, at its own level
                        const WaveTable *tbl = k.userTable;
                        extra += v.userLvSm * v.unisonRun(v.uniPhase, uniVoices, k.unisonSpread, v.vcoHz, [&](double ph, double dt) { return 0.5 * jump * tbl->sample(v.userPosSm, ph, dt); });
                    }
                    mainOsc = centre + ((mainOsc - centre) + extra) * uniScale;
                }
                // The main oscillator's own pitch envelope is divided out, so the SUB follows only the SUB PITCH ENV.
                const double envNorm = std::abs(v.cal.megPeakV) > 1e-12 ? std::clamp(v.meg / v.cal.megPeakV, 0.0, 1.0) : 0.0;
                const double mainEnvRatio = (k.pitchEnv != 0.0 && std::abs(v.cal.vcoScale) > 1e-12) ? std::exp2(k.pitchEnv * 2.0 * envNorm) : 1.0;
                const double subEnvRatio = k.subPitchEnv != 0.0 ? std::exp2(std::clamp(k.subPitchEnv, -1.0, 1.0) * 2.0 * envNorm) : 1.0;
                const double baseVcoHz = v.vcoHz / (lfoVcoRatio * mainEnvRatio);
                // SUB SYNC: the SUB becomes a hard-synced slave of the main oscillator. Its own
                // pitch moves away from the master's (an interval above it, swept further up by the
                // filter's decay envelope on every note, and SUB FINE spans +-1.5 octaves instead
                // of +-1 semitone), so every reset cuts the slave's cycle at a different place:
                // the classic sync sweep. Off, the SUB is untouched.
                double syncOctaves = 0.0;
                if (k.subSync) {
                    const double megNorm = std::abs(v.cal.megPeakV) > 1e-12
                        ? std::clamp(v.meg / v.cal.megPeakV, 0.0, 1.0) : 0.0;
                    syncOctaves = 0.585 + 2.0 * megNorm +
                        (std::clamp(k.subFineTune, 0.0, 1.0) - 0.5) * 3.0;
                }
                const double subHz = baseVcoHz * octaveRatio *
                    (k.subSync ? std::exp2(syncOctaves) : fineRatio) * lfoSubRatio * subEnvRatio;
                // HARD sync resets the slave to zero at every main-oscillator cycle; SOFT sync does not reset it, it
                // turns it round (the slave's ramp changes direction), so the slave's waveform stays continuous.
                const bool softSync = k.subSync && k.softSync;
                if (!softSync)
                    v.subReverse = false;
                if (k.subSync && !softSync && mainVcoReset)
                    v.subPhase = 0.0;
                else {
                    if (softSync && mainVcoReset)
                        v.subReverse = !v.subReverse;
                    v.subPhase += (v.subReverse ? -subHz : subHz) * v.hv;
                    v.subPhase -= std::floor(v.subPhase);
                }
                const double subDelta = std::min(subHz * v.hv, 0.5);
                // With SUB SYNC on the slave is always heard (SUB LEVEL only raises it from 60%) and is
                // at least a sawtooth, whose rich harmonics are what a hard-sync sweep is made of.
                double mixedOsc = mainOsc;
                if (subHeard) {
                    const double subWave = subMorphWave(v.subPhase, k.subSync ? std::max(k.subWaveMorph, 1.0 / 3.0) : k.subWaveMorph, subDelta, sidOn, v.subReverse);
                    const double subAmplitude = 0.5 * (10.85 - 5.6);
                    const double subOsc = subAmplitude * subWave;
                    const double subGain = k.subSync ? 0.6 + 0.4 * subLevelNow : subLevelNow;
                    double subExtra = 0.0;
                    if (uniVoices > 1 && waveformMode == 1) // the SUB waveform: stack the sub oscillator itself
                        subExtra = v.unisonRun(v.uniSubPhase, uniVoices, k.unisonSpread, subHz, [&](double ph, double dt) {
                            return subGain * subAmplitude * subMorphWave(ph, k.subSync ? std::max(k.subWaveMorph, 1.0 / 3.0) : k.subWaveMorph, dt, sidOn, false);
                        });
                    mixedOsc = mainOsc + (subGain * subOsc + subExtra) * (subExtra != 0.0 ? uniScale : 1.0);
                }
                v.vcoBuf[o] = float(mixedOsc);
			}
			const double osc = v.vcoDown.process(v.vcoBuf);
          // Audio-rate oscillator-to-filter FM; zero leaves the original cutoff unchanged.
          constexpr double fmCentre = (10.85 + 5.6) * 0.5;
          constexpr double fmRange = (10.85 - 5.6) * 0.5;
            const double env2Fm = env2On && k.env2Destination == 4 ? 0.6 * env2Amount : 0.0; // ENV 2 > FM
            const double fmAmt = (lfo3Active && lfo3Dest == 1) || env2Fm != 0.0 ? std::clamp(k.filterFm + (lfo3Active && lfo3Dest == 1 ? 0.6 * lfo3Amount : 0.0) + env2Fm, 0.0, 1.0) : k.filterFm; // LFO 3 > FM
            const double fmTerm = fmAmt != 0.0 ? fmAmt * fmMorphWave(v.fmPhase, k.fmWaveMorph) : 0.0;
            const double velocityControl = std::clamp(k.auxVelocity, 0.0, 1.0);
            const double velocityScale = (1.0 - velocityControl) +
                velocityControl * std::clamp(v.auxEnvVelocity, 0.0, 1.0);
            const double auxEnvelope = std::clamp(v.auxEnv, 0.0, 1.0) * velocityScale;
            const double auxFilterDepth = std::clamp(k.auxFilter, -1.0, 1.0);

            // Independent external MIDI velocity modulation.
            // Sequencer notes remain neutral; auxiliary-envelope velocity is untouched.
            const double midiVelocity = v.midiVelocityActive
                ? std::clamp(v.midiVelocity, 0.0, 1.0)
                : 1.0;
            const double velocityDepth = std::clamp(k.velocityDepth, 0.0, 1.0);
            const bool velocityToVcf =
                k.velocityDestination == 2 || k.velocityDestination == 3;
            const bool velocityToVca =
                k.velocityDestination == 1 || k.velocityDestination == 3;

            const double velocityFilterGain = velocityToVcf
                ? std::exp(velocityDepth * midiVelocity * std::log(4.0))
                : 1.0;

            const double filterModulation = fmTerm + auxFilterDepth * auxEnvelope * std::log(4.0) +
                (env2On && k.env2Destination == 1 ? env2Amount * std::log(8.0) : 0.0); // ENV 2 > VCF: up to three octaves either way
            const double iF = baseIF * (filterModulation == 0.0 ? 1.0 : std::exp(filterModulation)) *
                lfoFilterGain * velocityFilterGain;
			// Input network: R62 220k, C17 1 uF, R70 2.2k to the bias node.
            const double inputResistance = overdriveResistance;
            const double i17 = (osc - kVref - v.c17) / inputResistance;
			v.c17 += v.h / 1e-6 * i17;
			double xIn = 2.2e3 * i17;
			if (distOn && !distPost) // DIST before the filter: on its input (peak about 0.35 V)
				xIn = v.driveStage(xIn, 0.35, distDrive, distNorm, distShape, distTight, distDc, false);
            const double mutateAmount = std::clamp(k.mutate, 0.0, 1.0);
            const double mutateResonanceWave =
                0.50 * v.mutateNoiseA + 0.20 * v.mutateNoiseB + 0.30 * v.mutateNoiseC;
            const double mutateResonance = mutateAmount > 0.0
                ? std::clamp(k.resonance + 0.15 * mutateAmount * mutateResonanceWave, 0.0, 1.0)
                : k.resonance;
            const double vcf = v.vcfStep(xIn, iF, mutateResonance, k.accentSweepMode,v.accent, k.extendedResonance, k.feedback, k.filterSlope, k.filterMode, k.filterType);
			if (distOn && distPost) // DIST after the filter, before the VCA (peak about 2.5 V)
				v.vcfOut = v.driveStage(v.vcfOut, 2.0, distDrive, distNorm, distShape, distTight, distDc, true);
			if (distBreak > 0.0) {
				constexpr double kBrkRef = 1.0; // the filter output's reference peak (V)
				double y = Voice::Impl::breakCurve(distShape, brkDrive * v.vcfOut / kBrkRef + brkBias) / brkNorm * kBrkRef;
				if (distShape == 6)
					y = v.cabinet(y, v.pedalBreak);
				v.drDcBreak += (y - v.drDcBreak) * distDc;
				v.vcfOut += brkMix * (y - v.drDcBreak - v.vcfOut);
			} else {
				v.drDcBreak = 0.0;
			}
			const double auxVcaDepth = std::clamp(k.auxVca, -1.0, 1.0);
			const double auxVcaAmount = auxVcaDepth * auxEnvelope * std::log(4.0) +
				(env2On && k.env2Destination == 0 ? env2Amount * std::log(4.0) : 0.0); // ENV 2 > VCA
			const double auxVcaGain = auxVcaAmount == 0.0 ? 1.0 : std::exp(auxVcaAmount);
            const double velocityVcaGain = velocityToVca
                ? (1.0 - velocityDepth + velocityDepth * midiVelocity)
                : 1.0;
			const double vca = v.vcaStep(iAbc) * auxVcaGain *
                lfoVcaGain * velocityVcaGain;
			const double o = v.outputStage(vca);
			m_work[size_t(j)] = float(o / kFullScaleVolts);
			if (j == m_factor - 1 && s1 != nullptr) {
				s1[s] = float(osc);
				tp6[s] = float(vcf);
			}
		}
		out[s] = m_decimators[m_stages].process(m_work.data());
		if (!std::isfinite(out[s])) {
			// Never pass a numerical failure to the host: silence, and restart the circuit
			// on the next call.
			for (int r = s; r < n; ++r)
				out[r] = 0;
			m_needsReset = true;
			++m_restarts;
			return;
		}
	}
}

} // namespace tb303
