#pragma once

// A user wavetable for the main oscillator: 2048 samples per frame, up to 64 frames. Built once (off the audio thread) into
// band-limited copies of every frame, one for each octave of harmonics, so reading it at any pitch does not alias. Reading is
// two table lookups per frame with linear interpolation, between two neighbouring frames. Pure C++ (no JUCE).
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <string>
#include <vector>

namespace tb303 {

class WaveTable {
public:
	static constexpr int kSize = 2048;   // samples per frame
	static constexpr int kMaxFrames = 64;
	static constexpr int kLevels = 11;   // 1024, 512, ... 1 harmonics

	// `samples`: frames * 2048 values in -1..1 (any scale: it is normalised, and its mean removed). Returns an empty table
	// (valid() false) for no data.
	static WaveTable build(const std::vector<float> &samples, const std::string &name)
	{
		WaveTable t;
		t.m_name = name;
		const int frames = std::min(kMaxFrames, int(samples.size() / kSize));
		if (frames < 1)
			return t;
		t.m_frames = frames;
		double peak = 1e-9;
		std::vector<float> src(size_t(frames) * kSize);
		for (int f = 0; f < frames; ++f) {
			double mean = 0.0;
			for (int i = 0; i < kSize; ++i)
				mean += samples[size_t(f) * kSize + size_t(i)];
			mean /= kSize;
			for (int i = 0; i < kSize; ++i) {
				const float v = float(samples[size_t(f) * kSize + size_t(i)] - mean);
				src[size_t(f) * kSize + size_t(i)] = v;
				peak = std::max(peak, double(std::abs(v)));
			}
		}
		if (peak < 1e-6) // silence (or nothing but rounding noise): not a wave, and normalising it would only make noise
			return WaveTable();
		const float gain = float(1.0 / peak);
		t.m_raw.resize(src.size());
		for (size_t i = 0; i < src.size(); ++i) {
			src[i] *= gain;
			t.m_raw[i] = int16_t(std::lrint(std::clamp(src[i], -1.0f, 1.0f) * 32767.0f));
		}
		t.buildLevels(src);
		return t;
	}
	// From the 16-bit copy a saved state holds.
	static WaveTable fromRaw(const std::vector<int16_t> &raw, const std::string &name)
	{
		std::vector<float> s(raw.size());
		for (size_t i = 0; i < raw.size(); ++i)
			s[i] = float(raw[i]) / 32768.0f;
		return build(s, name);
	}

	bool valid() const { return m_frames > 0; }
	int frames() const { return m_frames; }
	const std::string &name() const { return m_name; }
	const std::vector<int16_t> &raw() const { return m_raw; }
	// Frame `f`'s unfiltered shape at sample i (for drawing).
	float shape(int f, int i) const { return m_levels[index(f, 0, i)]; }

	// The wave at `phase` (0..1) of the frame position `pos` (0..1 across all frames), read for a phase step of `dphi` per sample
	// (so the harmonics above the Nyquist are left out). Returns -1..1.
	double sample(double pos, double phase, double dphi) const
	{
		if (m_frames < 1)
			return 0.0;
		// Which band-limited copy: the harmonics that fit below the Nyquist, as a position between two copies so the top
		// harmonics fade out smoothly as the pitch rises (a slide or vibrato across a boundary never steps).
		const double allowed = 0.5 / std::max(dphi, 1e-9);
		const double lv = std::clamp(std::log2(1024.0 / std::max(allowed, 1e-9)), 0.0, double(kLevels - 1));
		const int level = std::min(int(lv), kLevels - 2);
		const double lt = lv - double(level);
		const double fp = std::clamp(pos, 0.0, 1.0) * double(m_frames - 1);
		const int f0 = int(fp);
		const int f1 = std::min(f0 + 1, m_frames - 1);
		const double ft = fp - double(f0);
		const double x = (phase - std::floor(phase)) * double(kSize);
		const int i0 = std::min(int(x), kSize - 1); // x can round up to exactly kSize
		const double it = x - double(i0);
		auto read = [&](int frame, int lvl) {
			const float *a = &m_levels[index(frame, lvl, 0)];
			return double(a[i0]) + it * double(a[i0 + 1] - a[i0]);
		};
		auto atLevel = [&](int lvl) {
			double v = read(f0, lvl);
			if (f1 != f0 && ft > 0.0)
				v += ft * (read(f1, lvl) - v);
			return v;
		};
		double v = atLevel(level);
		if (lt > 1e-3)
			v += lt * (atLevel(level + 1) - v);
		return v;
	}

	// One frame of `n` samples (a power of two, 64 to 8192) resampled to kSize samples by FFT: down to fewer harmonics, or up with
	// none added, so a 4096-sample frame comes out without aliasing. Any other length is read by linear interpolation.
	static void resampleFrame(const float *in, int n, float *out)
	{
		if (n == kSize) {
			std::copy(in, in + n, out);
			return;
		}
		if (n < 64 || n > 8192 || (n & (n - 1)) != 0) {
			for (int i = 0; i < kSize; ++i) {
				const double p = double(i) * double(n) / double(kSize);
				const int i0 = std::min(int(p), n - 1), i1 = std::min(i0 + 1, n - 1);
				out[i] = float(in[i0] + (p - double(i0)) * double(in[i1] - in[i0]));
			}
			return;
		}
		std::vector<std::complex<double>> a, b;
		a.resize(size_t(n));
		b.assign(size_t(kSize), std::complex<double>(0.0, 0.0));
		for (int i = 0; i < n; ++i)
			a[size_t(i)] = {double(in[i]), 0.0};
		fft(a, false);
		const int keep = std::min(n, kSize) / 2; // bins 0..keep-1 and their mirror
		for (int k = 0; k < keep; ++k) {
			b[size_t(k)] = a[size_t(k)];
			if (k > 0)
				b[size_t(kSize - k)] = a[size_t(n - k)];
		}
		fft(b, true);
		const double scale = double(kSize) / double(n); // the inverse divides by kSize; the forward summed n samples
		for (int i = 0; i < kSize; ++i)
			out[i] = float(b[size_t(i)].real() * scale);
	}

private:
	size_t index(int frame, int level, int i) const { return (size_t(frame) * kLevels + size_t(level)) * (kSize + 1) + size_t(i); }

	static void fft(std::vector<std::complex<double>> &a, bool inverse)
	{
		const size_t n = a.size();
		for (size_t i = 1, j = 0; i < n; ++i) {
			size_t bit = n >> 1;
			for (; j & bit; bit >>= 1)
				j ^= bit;
			j ^= bit;
			if (i < j)
				std::swap(a[i], a[j]);
		}
		for (size_t len = 2; len <= n; len <<= 1) {
			const double ang = 2.0 * 3.14159265358979323846 / double(len) * (inverse ? 1.0 : -1.0);
			const std::complex<double> wl(std::cos(ang), std::sin(ang));
			for (size_t i = 0; i < n; i += len) {
				std::complex<double> w(1.0, 0.0);
				for (size_t j = 0; j < len / 2; ++j) {
					const auto u = a[i + j], v = a[i + j + len / 2] * w;
					a[i + j] = u + v;
					a[i + j + len / 2] = u - v;
					w *= wl;
				}
			}
		}
		if (inverse)
			for (auto &x : a)
				x /= double(n);
	}

	void buildLevels(const std::vector<float> &src)
	{
		m_levels.assign(size_t(m_frames) * kLevels * (kSize + 1), 0.0f);
		std::vector<std::complex<double>> spec(kSize), work(kSize);
		for (int f = 0; f < m_frames; ++f) {
			for (int i = 0; i < kSize; ++i)
				spec[size_t(i)] = {double(src[size_t(f) * kSize + size_t(i)]), 0.0};
			fft(spec, false);
			for (int level = 0; level < kLevels; ++level) {
				const int h = 1024 >> level; // keep harmonics 1..h
				for (int k = 0; k < kSize; ++k) {
					const int bin = k <= kSize / 2 ? k : kSize - k;
					work[size_t(k)] = (bin >= 1 && bin <= h) ? spec[size_t(k)] : std::complex<double>(0.0, 0.0);
				}
				fft(work, true);
				float *out = &m_levels[index(f, level, 0)];
				for (int i = 0; i < kSize; ++i)
					out[i] = float(work[size_t(i)].real());
				out[kSize] = out[0]; // the guard point for the linear read
			}
		}
	}

	int m_frames = 0;
	std::string m_name;
	std::vector<int16_t> m_raw;  // the 16-bit copy that goes in a saved state
	std::vector<float> m_levels; // [frame][level][2049]
};

} // namespace tb303
