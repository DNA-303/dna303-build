// DNA-303: twenty built-in wavetables for the USER WAVE layer. Every table is generated here from simple maths (no samples, nothing
// copied from anywhere), 2048 samples a frame, so the TABLE POS knob sweeps through each one. Pure C++ (no JUCE).
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>

namespace tb303 {
namespace factorywaves {

inline constexpr int kCount = 20;
inline constexpr int kFrameLen = 2048;
inline constexpr int kFrames = 16;

inline const char *name(int i)
{
	static const char *const n[kCount] = {"WARM SINE", "DRAWBAR ORGAN", "PULSE SWEEP", "VOWELS", "CHOIR", "GLASS BELL",
	                                      "METAL RING", "WOOD MARIMBA", "REED", "SINE FOLD", "SAW BLOOM", "SYNC SWEEP",
	                                      "TRIANGLE TO SAW", "SQUARE BLOOM", "PWM STRINGS", "FM BELL", "BIT CRUSH", "FORMANT SWEEP", "HARMONIC COMB", "PLUCKED STRING"};
	return n[(i % kCount + kCount) % kCount];
}

// Writes the harmonic amplitudes `a[1..64]` of one frame into the frame as a sum of sines.
inline void addSpectrum(const double *a, float *out)
{
	static std::vector<float> sine;
	if (sine.empty()) {
		sine.resize(kFrameLen);
		for (int n = 0; n < kFrameLen; ++n)
			sine[size_t(n)] = float(std::sin(2.0 * 3.14159265358979323846 * n / kFrameLen));
	}
	for (int n = 0; n < kFrameLen; ++n) {
		double s = 0;
		for (int h = 1; h <= 64; ++h)
			if (a[h] != 0.0)
				s += a[h] * double(sine[size_t((h * n) & (kFrameLen - 1))]);
		out[n] = float(s);
	}
}

inline std::vector<float> generate(int index)
{
	const double pi = 3.14159265358979323846;
	std::vector<float> t(size_t(kFrames) * kFrameLen, 0.0f);
	for (int f = 0; f < kFrames; ++f) {
		const double u = double(f) / double(kFrames - 1); // 0..1 across the table
		float *o = t.data() + size_t(f) * kFrameLen;
		double a[66] = {};
		switch (index) {
		case 0: // sine that slowly gains a second and third harmonic, then a few more
			a[1] = 1.0;
			a[2] = 0.5 * u;
			a[3] = 0.35 * u * u;
			a[4] = 0.2 * u * u * u;
			a[5] = 0.12 * u * u * u;
			addSpectrum(a, o);
			break;
		case 1: { // drawbars (1 2 3 4 6 8) pulled out one after another
			static const int bar[6] = {1, 2, 3, 4, 6, 8};
			for (int b = 0; b < 6; ++b) {
				const double pos = u * 5.0, d = std::fabs(pos - double(b));
				a[bar[b]] = 0.25 + 0.75 * std::fmax(0.0, 1.0 - d * 0.6);
			}
			a[1] = 1.0;
			addSpectrum(a, o);
			break;
		}
		case 2: { // a pulse wave whose width closes from 50% down to about 8%
			const double w = 0.5 - 0.42 * u;
			for (int n = 0; n < kFrameLen; ++n)
				o[n] = (double(n) / kFrameLen < w) ? 1.0f : -1.0f;
			break;
		}
		case 3: { // vowels: AH, EH, EE, OH, OO as bumps in the harmonic spectrum (a voice near 110 Hz)
			static const double fm[5][2] = {{700, 1220}, {530, 1840}, {270, 2290}, {570, 840}, {300, 870}};
			const double pos = u * 4.0;
			const int v0 = int(pos), v1 = v0 < 4 ? v0 + 1 : 4;
			const double k = pos - v0;
			const double f1 = fm[v0][0] * (1 - k) + fm[v1][0] * k, f2 = fm[v0][1] * (1 - k) + fm[v1][1] * k;
			for (int h = 1; h <= 64; ++h) {
				const double fr = 110.0 * h;
				const double e1 = std::exp(-std::pow((fr - f1) / 140.0, 2.0)), e2 = 0.6 * std::exp(-std::pow((fr - f2) / 220.0, 2.0));
				a[h] = (e1 + e2 + 0.02) / double(h) * 3.0;
			}
			addSpectrum(a, o);
			break;
		}
		case 4: { // choir: higher, brighter formants (a voice near 220 Hz), AH to EE to OO with a broader mouth
			static const double fm[4][2] = {{850, 1220}, {610, 2330}, {310, 2790}, {600, 1040}};
			const double pos = u * 3.0;
			const int v0 = std::min(3, int(pos)), v1 = std::min(3, v0 + 1);
			const double k = pos - v0;
			const double f1 = fm[v0][0] * (1 - k) + fm[v1][0] * k, f2 = fm[v0][1] * (1 - k) + fm[v1][1] * k;
			for (int h = 1; h <= 64; ++h) {
				const double fr = 220.0 * h;
				a[h] = (std::exp(-std::pow((fr - f1) / 260.0, 2.0)) + 0.5 * std::exp(-std::pow((fr - f2) / 380.0, 2.0)) + 0.01) / double(h) * 4.0;
			}
			addSpectrum(a, o);
			break;
		}
		case 6: { // metal: a sine ring-modulated by a faster sine, the ratio walking from 2 up to 9 (clangs and gongs)
			const double ratio = 2.0 + 7.0 * u;
			const int r0 = int(ratio);
			const double k = ratio - r0;
			for (int n = 0; n < kFrameLen; ++n) {
				const double c = std::sin(2.0 * pi * n / kFrameLen);
				const double m0 = std::sin(2.0 * pi * r0 * n / kFrameLen), m1 = std::sin(2.0 * pi * (r0 + 1) * n / kFrameLen);
				o[n] = float(c * (m0 * (1 - k) + m1 * k) * 1.4 + 0.35 * std::sin(2.0 * pi * (r0 + 3) * n / kFrameLen));
			}
			break;
		}
		case 7: { // wood: a marimba bar's partials sit at 1, 4 and 10 times the pitch, the upper ones fading with the strike
			a[1] = 1.0;
			a[4] = 0.7 - 0.35 * u;
			a[10] = 0.12 + 0.55 * u * (1.0 - u) * 2.0;
			a[2] = 0.18 * (1.0 - u);
			addSpectrum(a, o);
			break;
		}
		case 5: { // bell: a handful of partials with a bright strike that mellows
			static const int p[8] = {1, 2, 3, 5, 7, 9, 11, 14};
			for (int i = 0; i < 8; ++i)
				a[p[i]] = std::exp(-double(i) * (0.25 + 1.2 * u)) * (i == 0 ? 1.0 : 0.8);
			addSpectrum(a, o);
			break;
		}
		case 8: // reed: odd harmonics (clarinet), the even ones fading in toward an oboe
			for (int h = 1; h <= 40; ++h) {
				const double base = 1.0 / double(h);
				a[h] = (h & 1) ? base : base * 0.9 * u;
			}
			addSpectrum(a, o);
			break;
		case 9: { // a sine pushed through a folder, driven harder across the table
			const double drive = 0.4 + 6.0 * u;
			for (int n = 0; n < kFrameLen; ++n)
				o[n] = float(std::sin(drive * std::sin(2.0 * pi * n / kFrameLen) * 1.5707963));
			break;
		}
		case 10: // saw whose top end blooms open from a soft tone to a full saw
			for (int h = 1; h <= 64; ++h)
				a[h] = (1.0 / double(h)) * std::exp(-double(h) / (1.5 + 40.0 * u * u));
			addSpectrum(a, o);
			break;
		case 12: // triangle (odd harmonics falling as 1/h squared) turning into a saw (every harmonic, 1/h)
			for (int h = 1; h <= 64; ++h) {
				const double tri = (h & 1) ? ((h & 2) ? -1.0 : 1.0) / double(h * h) : 0.0;
				a[h] = tri * (1.0 - u) * 1.8 + (1.0 / double(h)) * u;
			}
			addSpectrum(a, o);
			break;
		case 13: // a square wave whose upper harmonics bloom open
			for (int h = 1; h <= 63; h += 2)
				a[h] = (1.0 / double(h)) * std::exp(-double(h) / (1.0 + 30.0 * u * u));
			addSpectrum(a, o);
			break;
		case 14: { // two saws a little apart in phase, the gap opening: a pulse-width sweep with a string-like comb
			const double shift = 0.02 + 0.48 * u;
			for (int n = 0; n < kFrameLen; ++n) {
				const double x = double(n) / kFrameLen, y = x + shift;
				o[n] = float((2.0 * (x - std::floor(x)) - 1.0) - (2.0 * (y - std::floor(y)) - 1.0));
			}
			break;
		}
		case 15: { // two-operator FM: a sine bent by a sine three times as fast, the bend growing across the table (a metallic bell)
			const double idx = 0.2 + 4.5 * u;
			for (int n = 0; n < kFrameLen; ++n) {
				const double ph = 2.0 * pi * n / kFrameLen;
				o[n] = float(std::sin(ph + idx * std::sin(3.0 * ph)));
			}
			break;
		}
		case 16: { // a sine squeezed down to fewer and fewer levels: a bit-crushed, gritty tone
			const double levels = 64.0 * std::pow(0.06, u);
			for (int n = 0; n < kFrameLen; ++n) {
				const double v = std::sin(2.0 * pi * n / kFrameLen);
				o[n] = float(std::round(v * levels) / levels);
			}
			break;
		}
		case 17: { // a saw run through one narrow vowel-like peak that sweeps up the spectrum (a voice near 110 Hz)
			const double fc = 250.0 + 2800.0 * u;
			for (int h = 1; h <= 64; ++h)
				a[h] = (std::exp(-std::pow((110.0 * h - fc) / 260.0, 2.0)) * 3.0 + 0.03) / double(h);
			addSpectrum(a, o);
			break;
		}
		case 18: { // every k-th harmonic only, k stepping from 1 to 8: the tone grows hollow and the pitch seems to jump up
			const int k = 1 + int(u * 7.0 + 0.5);
			for (int h = 1; h <= 64; ++h)
				if (h % k == 0)
					a[h] = 1.0 / std::sqrt(double(h));
			a[1] = k == 1 ? 1.0 : 0.25;
			addSpectrum(a, o);
			break;
		}
		case 19: { // a plucked string: a saw spectrum with a notch comb from the pluck position moving along the string
			const double pos = 0.08 + 0.4 * u;
			for (int h = 1; h <= 64; ++h)
				a[h] = std::fabs(std::sin(pi * h * pos)) / double(h) * 1.5;
			addSpectrum(a, o);
			break;
		}
		default: { // hard-sync style: a sine restarted 1 to 5 times a cycle
			const double ratio = 1.0 + 4.0 * u;
			for (int n = 0; n < kFrameLen; ++n) {
				const double ph = double(n) / kFrameLen * ratio;
				o[n] = float(std::sin(2.0 * pi * (ph - std::floor(ph))) * (1.0 - 0.3 * (ph - std::floor(ph))));
			}
			break;
		}
		}
	}
	return t;
}

} // namespace factorywaves
} // namespace tb303
