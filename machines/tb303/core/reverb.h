// DNA-303's reverbs. Four characters, each a design of its own (they share nothing but the delay line and the all-pass):
//   SPRING   voiced after two springs: the small two-spring Belton tank in a Moog Grandmother, driven hot through valves the way King
//            Tubby drove his Fisher K-10 SpaceXpander, so a loud hit makes the springs crash. Long chains of stretched
//            all-pass filters inside each spring's echo loop turn every echo into a rising chirp that piles up at the spring's
//            transition frequency: the drip, and the ping. After Valimaki, Parker and Abel, "Parametric Spring Reverberation Effect" (2010).
//   PLATE    a late-eighties rack plate, after the Quadraverb's guitar plates: 45 ms of pre-delay so the note stays clear, little
//            diffusion at the door (a splash, not a wash), long bright mids and a bass that is gone in a second. Dattorro's
//            figure-of-eight tank of modulated all-passes ("Effect Design, Part 1", 1997), behind a short dispersive all-pass chain.
//   HALL     after the Lexicon 224's concert halls (David Griesinger): a slowly building hall whose delays wander at random (the 224's
//            mode enhancement, later its SPIN and WANDER), split decay (bass 4.3 s and mid 3.4 s, crossed over at 260 Hz) and a treble
//            that dies quickly above about 6 kHz. Early reflections off the walls first, then a 16-line feedback network.
//   AMBIENT  after the Quadraverb's TAJ MAHAL: a slow stereo chorus into 81 ms of pre-delay into a huge, fully diffused ring of
//            all-passes, about six seconds, its peaks rounded off a touch, as the old rack's were.
// Pure C++ (no JUCE). Everything is allocated in prepare(); process() does no allocation.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace tb303 {

namespace verb {
constexpr double kTau = 6.283185307179586;

// A delay line (a power of two long). at(n): what went in n pushes ago (1 = the last one).
struct Delay {
	std::vector<float> buf;
	uint32_t mask = 0, w = 0;
	void alloc(double n)
	{
		uint32_t size = 16;
		while (double(size) < n + 8.0)
			size <<= 1;
		buf.assign(size, 0.0f);
		mask = size - 1;
		w = 0;
	}
	void clear() { std::fill(buf.begin(), buf.end(), 0.0f); }
	void push(float x) { buf[w++ & mask] = x; }
	float at(int n) const { return buf[(w - uint32_t(n)) & mask]; }
	float frac(float d) const // four-point (Hermite) interpolation: a moving tap keeps its treble
	{
		const int i = int(d);
		const float f = d - float(i), a = at(std::max(1, i - 1)), b = at(i), c = at(i + 1), e = at(i + 2);
		const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
		return ((c3 * f + c2) * f + c1) * f + b;
	}
};

// A Schroeder all-pass: flat in level, smeared in time.
struct Allpass {
	Delay d;
	int len = 1;
	float g = 0.5f;
	void set(double n, float gain, double room = 0.0)
	{
		len = std::max(1, int(n + 0.5));
		g = gain;
		d.alloc(double(len) + room);
	}
	float run(float x)
	{
		const float z = d.at(len), v = x - g * z;
		d.push(v);
		return z + g * v;
	}
	float run(float x, float off) // the delay moved by `off` samples
	{
		const float z = d.frac(float(len) + off), v = x - g * z;
		d.push(v);
		return z + g * v;
	}
};

struct Lowpass { // one pole
	float k = 1.0f, s = 0.0f;
	void set(double hz, double sr) { k = float(1.0 - std::exp(-kTau * std::min(hz, 0.49 * sr) / sr)); }
	float run(float x) { return s += k * (x - s); }
};

struct Biquad {
	float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
	float run(float x)
	{
		const float y = b0 * x + z1;
		z1 = b1 * x - a1 * y + z2;
		z2 = b2 * x - a2 * y;
		return y;
	}
	void clear() { z1 = z2 = 0.0f; }
	void lowpass(double hz, double q, double sr)
	{
		const double w = kTau * std::min(hz, 0.45 * sr) / sr, c = std::cos(w), al = std::sin(w) / (2 * q), a0 = 1 + al;
		b0 = b2 = float((1 - c) / 2 / a0);
		b1 = float((1 - c) / a0);
		a1 = float(-2 * c / a0);
		a2 = float((1 - al) / a0);
	}
	void highpass(double hz, double q, double sr)
	{
		const double w = kTau * hz / sr, c = std::cos(w), al = std::sin(w) / (2 * q), a0 = 1 + al;
		b0 = b2 = float((1 + c) / 2 / a0);
		b1 = float(-(1 + c) / a0);
		a1 = float(-2 * c / a0);
		a2 = float((1 - al) / a0);
	}
	void peak(double hz, double q, double db, double sr)
	{
		const double A = std::pow(10.0, db / 40.0), w = kTau * std::min(hz, 0.45 * sr) / sr, c = std::cos(w), al = std::sin(w) / (2 * q), a0 = 1 + al / A;
		b0 = float((1 + al * A) / a0);
		b1 = a1 = float(-2 * c / a0);
		b2 = float((1 - al * A) / a0);
		a2 = float((1 - al / A) / a0);
	}
};

// A slow sine (rotated, no calls per sample).
struct Osc {
	float s = 0.0f, c = 1.0f, ks = 0.0f, kc = 1.0f;
	void set(double hz, double sr, double phase)
	{
		ks = float(std::sin(kTau * hz / sr));
		kc = float(std::cos(kTau * hz / sr));
		s = float(std::sin(kTau * phase));
		c = float(std::cos(kTau * phase));
	}
	float run()
	{
		const float n = s * kc + c * ks;
		c = c * kc - s * ks;
		s = n;
		const float fix = 1.5f - 0.5f * (s * s + c * c); // holds the circle's size
		s *= fix;
		c *= fix;
		return s;
	}
};

// Smoothed random wander, about -1..1.
struct Wander {
	uint32_t rng = 1;
	float to = 0.0f, a = 0.0f, b = 0.0f, k = 0.0f;
	int left = 0, every = 1;
	void set(double hz, double sr, uint32_t seed)
	{
		rng = seed;
		every = std::max(1, int(sr / hz));
		k = float(1.0 - std::exp(-kTau * hz / sr));
		left = 0;
		to = a = b = 0.0f;
	}
	float run()
	{
		if (--left <= 0) {
			left = every;
			rng = rng * 1664525u + 1013904223u;
			to = float(int32_t(rng)) / 2147483648.0f;
		}
		a += k * (to - a);
		return b += k * (a - b);
	}
};

// ------------------------------------------------------------------------------------------------------------------ SPRING
class Spring {
public:
	void prepare(double sr)
	{
		// The transducers: no bass to speak of, and nothing above the springs' transition frequency goes down the chirping path
		// (an eighth-order low-pass: the stretched all-passes repeat their curve above it).
		m_hp.highpass(150, 0.7, sr);
		static const double q[4] = {0.5098, 0.6013, 0.9000, 2.5629};
		for (int i = 0; i < 4; ++i)
			m_lp[i].lowpass(kFc * 0.97, q[i], sr);
		m_ping.peak(3300, 1.8, 8.0, sr);      // the tank's bright, nasal ring
		m_body.peak(520, 1.2, 3.0, sr);       // and the box round it
		static const double ms[2] = {26.5, 31.0}; // the two springs: a mini tank's are short and close together
		for (int s = 0; s < 2; ++s) {
			auto &p = m_s[s];
			const double k = sr / (2.0 * kFc) * (s ? 1.045 : 1.0);
			p.k = std::max(1, int(k));
			p.a = s ? 0.60f : 0.63f;
			p.apSize = p.k * (kSections + 1);
			p.ap.assign(size_t(p.apSize) , 0.0f);
			p.delay = ms[s] * 0.001 * sr;
			p.loop.alloc(p.delay * 2.0 + 64);
			p.damp.set(s ? 12000 : 14000, sr); // nearly all the treble comes back, so the pile-up at the transition rings on: the ping
			p.wobble.set(6.0, sr, s ? 0x9E3779B9u : 0x1234567u);
			p.gain = s ? -0.885f : 0.90f;     // (wound in opposite directions: opposite signs)
			p.high.alloc(p.delay + 64);
			p.highGain = s ? -0.62f : 0.58f;
		}
		m_wobbleDepth = float(0.00009 * sr);
		m_hiCut.set(9000, sr);
		m_valve.set(7500, sr); // the recovery valve's top end
		clear();
	}
	void clear()
	{
		m_hp.clear();
		m_valve.s = 0.0f; m_ping.clear(); m_body.clear();
		for (auto &b : m_lp) b.clear();
		m_hiCut.s = 0.0f;
		for (auto &p : m_s) {
			std::fill(p.ap.begin(), p.ap.end(), 0.0f);
			p.pos = 0;
			p.loop.clear(); p.high.clear();
			p.damp.s = 0.0f;
			for (auto &z : p.hz) z = 0.0f;
		}
	}
	void run(float in, float &l, float &r)
	{
		const float x0 = m_hp.run(in);
		// The valve driver: lopsided, and soft until it is hit hard, then the springs are slammed (the dub crash).
		const float drive = x0 * 3.2f + 0.12f;
		const float hot = (std::tanh(drive) - 0.11942729853438588f) * 0.34f;
		float x = hot;
		for (auto &b : m_lp)
			x = b.run(x);
		const float hi = m_hiCut.run(hot - x); // what is above the transition: a faint, quick sizzle
		float y[2];
		for (int s = 0; s < 2; ++s) {
			auto &p = m_s[s];
			const float back = p.loop.frac(float(p.delay) * 1.0f + m_wobbleDepth * p.wobble.run());
			float v = x + p.gain * p.damp.run(back);
			v = chirp(p, v);
			p.loop.push(v);
			// the other, faint family of chirps, over the whole band
			float h = hi + p.highGain * p.high.at(std::max(1, int(p.delay * 0.43)));
			for (auto &z : p.hz) { // highs first
				const float t = h + 0.55f * z, o = z - 0.55f * t;
				z = t;
				h = o;
			}
			p.high.push(h);
			y[s] = back + 0.16f * h;
		}
		// the pick-up hears both springs; each side leans to one of them
		const float mid = m_valve.run(m_body.run(m_ping.run(0.5f * (y[0] + y[1])))), side = 0.5f * (y[0] - y[1]);
		l = mid + 0.8f * side;
		r = mid - 0.8f * side;
	}

private:
	static constexpr double kFc = 4300.0; // the transition frequency
	static constexpr int kSections = 72;
	struct One {
		std::vector<float> ap; // the chain's memory: section i's output is section i+1's input, so one ring of k per tap is enough
		int apSize = 0, k = 1, pos = 0;
		float a = 0.6f, gain = 0.8f, highGain = 0.6f;
		double delay = 1000;
		Delay loop, high;
		Lowpass damp;
		Wander wobble;
		float hz[24] = {};
	} m_s[2];
	// The stretched all-pass cascade: ((a + z^-k) / (1 + a z^-k)) ^ kSections. Tap t keeps its last k values in ap[t * k ...].
	static float chirp(One &p, float x)
	{
		float *m = p.ap.data() + p.pos;
		const float a = p.a;
		const int k = p.k;
		float in = x;
		for (int t = 0; t < kSections; ++t, m += k) {
			const float inOld = m[0], outOld = m[k];
			m[0] = in;
			in = inOld + a * (in - outOld);
		}
		m[0] = in;
		if (++p.pos >= k)
			p.pos = 0;
		return in;
	}
	Biquad m_hp, m_lp[4], m_ping, m_body;
	Lowpass m_hiCut, m_valve;
	float m_wobbleDepth = 4.0f;
};

// ------------------------------------------------------------------------------------------------------------------- PLATE
class Plate {
public:
	void prepare(double sr)
	{
		const double sc = sr / 29761.0; // the rate the lengths below were tuned at
		m_hp.highpass(90, 0.7, sr);
		m_band.set(13500, sr);
		m_pre.alloc(0.06 * sr);
		m_preLen = std::max(1, int(0.045 * sr));
		static const int in[4] = {142, 107, 379, 277};
		for (int i = 0; i < 4; ++i)
			m_in[i].set(in[i] * sc, i < 2 ? 0.42f : 0.36f);
		static const int a1[2] = {672, 908}, d1[2] = {4453, 4217}, a2[2] = {1800, 2656}, d2[2] = {3720, 3163};
		for (int s = 0; s < 2; ++s) {
			m_h[s].a1.set(a1[s] * sc, -0.70f, 64 * sc);
			m_h[s].a2.set(a2[s] * sc, 0.50f);
			m_h[s].n1 = int(d1[s] * sc);
			m_h[s].n2 = int(d2[s] * sc);
			m_h[s].d1.alloc(m_h[s].n1);
			m_h[s].d2.alloc(m_h[s].n2);
			m_h[s].damp.set(s ? 9500 : 10200, sr);
			m_h[s].bass.set(230, sr);
			m_h[s].lfo.set(s ? 0.83 : 1.07, sr, s ? 0.25 : 0.0);
		}
		m_swing = float(9.0 * sc);
		auto t = [sc](int n) { return std::max(1, int(n * sc)); };
		static const int tl[7] = {266, 2974, 1913, 1996, 1990, 187, 1066}, tr[7] = {353, 3627, 1228, 2673, 2111, 335, 121};
		for (int i = 0; i < 7; ++i) {
			m_tl[i] = t(tl[i]);
			m_tr[i] = t(tr[i]);
		}
		clear();
	}
	void clear()
	{
		m_hp.clear();
		m_band.s = 0.0f;
		m_pre.clear();
		for (auto &z : m_disp) z = 0.0f;
		for (auto &a : m_in) a.d.clear();
		for (auto &h : m_h) {
			h.a1.d.clear(); h.a2.d.clear(); h.d1.clear(); h.d2.clear();
			h.damp.s = h.bass.s = 0.0f;
		}
	}
	void run(float in, float &l, float &r)
	{
		m_pre.push(m_band.run(m_hp.run(in)));
		float x = m_pre.at(m_preLen);
		for (auto &z : m_disp) { // bending waves in steel: the highs travel faster
			const float v = x + 0.6f * z, y = z - 0.6f * v;
			z = v;
			x = y;
		}
		for (auto &a : m_in)
			x = a.run(x);
		const float endL = m_h[0].d2.at(m_h[0].n2), endR = m_h[1].d2.at(m_h[1].n2);
		half(m_h[0], x + kDecay * endR);
		half(m_h[1], x + kDecay * endL);
		const auto &A = m_h[0], &B = m_h[1];
		l = 0.6f * (B.d1.at(m_tl[0]) + B.d1.at(m_tl[1]) - B.a2.d.at(m_tl[2]) + B.d2.at(m_tl[3]) - A.d1.at(m_tl[4]) - A.a2.d.at(m_tl[5]) - A.d2.at(m_tl[6]));
		r = 0.6f * (A.d1.at(m_tr[0]) + A.d1.at(m_tr[1]) - A.a2.d.at(m_tr[2]) + A.d2.at(m_tr[3]) - B.d1.at(m_tr[4]) - B.a2.d.at(m_tr[5]) - B.d2.at(m_tr[6]));
	}

private:
	static constexpr float kDecay = 0.715f; // about 3.6 s in the mids
	struct Half {
		Allpass a1, a2;
		Delay d1, d2;
		int n1 = 1, n2 = 1;
		Lowpass damp, bass;
		Osc lfo;
	} m_h[2];
	void half(Half &h, float x)
	{
		h.d1.push(h.a1.run(x, m_swing * h.lfo.run()));
		float v = h.damp.run(h.d1.at(h.n1));
		v -= 0.8f * h.bass.run(v); // the bass loses most of itself each time round
		h.d2.push(h.a2.run(kDecay * v));
	}
	Biquad m_hp;
	Lowpass m_band;
	Delay m_pre;
	int m_preLen = 1, m_tl[7] = {}, m_tr[7] = {};
	float m_disp[10] = {}, m_swing = 8.0f;
	Allpass m_in[4];
};

// -------------------------------------------------------------------------------------------------------------------- HALL
class Hall {
public:
	void prepare(double sr)
	{
		const double ms = 0.001 * sr;
		m_air.set(7500, sr);
		m_hp.highpass(45, 0.7, sr);
		m_pre.alloc(140 * ms);
		// The walls: the first reflections of a shoebox hall, left and right, thinning into the tail.
		static const double el[kEarly] = {19.3, 27.9, 36.1, 43.7, 54.9, 67.3, 79.1, 93.7}, er[kEarly] = {17.1, 30.7, 33.9, 47.3, 58.1, 63.7, 83.9, 97.3};
		static const float eg[kEarly] = {0.84f, -0.66f, 0.71f, 0.52f, -0.49f, 0.41f, -0.33f, 0.28f};
		for (int i = 0; i < kEarly; ++i) {
			m_el[i] = int(el[i] * ms);
			m_er[i] = int(er[i] * ms);
			m_eg[i] = eg[i];
		}
		m_tailAt = int(34.0 * ms);
		static const double df[4] = {7.13, 11.71, 17.93, 4.37};
		for (int i = 0; i < 4; ++i)
			m_diff[i].set(df[i] * ms, 0.5f); // a hall builds up: less diffusion at the door than the plate's
		static const double len[kLines] = {43.1, 47.7, 51.1, 55.9, 59.3, 62.9, 67.1, 71.9, 75.7, 79.9, 83.3, 88.1, 92.9, 97.1, 101.3, 107.9};
		for (int i = 0; i < kLines; ++i) {
			auto &n = m_l[i];
			n.len = len[i] * ms;
			n.d.alloc(n.len + 64);
			// Each line loses what its length should: 3.4 s in the middle, 4.3 s in the bass, about 1.2 s at 6 kHz.
			const double mid = std::pow(10.0, -3.0 * len[i] * 0.001 / 3.4), low = std::pow(10.0, -3.0 * len[i] * 0.001 / 4.3),
			             high = std::pow(10.0, -3.0 * len[i] * 0.001 / 1.2);
			n.mid = float(mid);
			n.low = float(low - mid);
			n.lowF.set(260, sr);
			// one pole with the wanted loss at 6 kHz
			const double h = high / mid, w = std::cos(kTau * std::min(6000.0, 0.45 * sr) / sr), q = (1 - h * h * w) / (1 - h * h);
			n.damp.k = float(1.0 - (q - std::sqrt(std::max(0.0, q * q - 1.0))));
			n.move = i % 2 == 0;
			n.wander.set(0.9 + 0.23 * i, sr, 0x51ED270Bu + 7919u * uint32_t(i));
		}
		m_swing = float(0.65 * ms);
		clear();
	}
	void clear()
	{
		m_hp.clear();
		m_air.s = 0.0f;
		m_pre.clear();
		for (auto &a : m_diff) a.d.clear();
		for (auto &n : m_l) {
			n.d.clear();
			n.damp.s = n.lowF.s = 0.0f;
		}
	}
	void run(float in, float &l, float &r)
	{
		m_pre.push(m_air.run(m_hp.run(in)));
		float el = 0.0f, er = 0.0f;
		for (int i = 0; i < kEarly; ++i) {
			el += m_eg[i] * m_pre.at(m_el[i]);
			er += m_eg[i] * m_pre.at(m_er[i]);
		}
		float x = m_pre.at(m_tailAt);
		for (auto &a : m_diff)
			x = a.run(x);
		float v[kLines];
		for (int i = 0; i < kLines; ++i) {
			auto &n = m_l[i];
			const float y = n.move ? n.d.frac(float(n.len) + m_swing * n.wander.run()) : n.d.at(int(n.len));
			v[i] = n.damp.run(y) * n.mid;
			v[i] += n.lowF.run(y) * n.low;
		}
		l = r = 0.0f;
		for (int i = 0; i < kLines; i += 4) {
			l += v[i] - v[i + 2];
			r += v[i + 1] - v[i + 3];
		}
		l = 0.36f * l + 0.55f * el;
		r = 0.36f * r + 0.55f * er;
		for (int h = 1; h < kLines; h <<= 1) // a Hadamard mix: every line feeds every other
			for (int i = 0; i < kLines; i += 2 * h)
				for (int j = i; j < i + h; ++j) {
					const float a = v[j], b = v[j + h];
					v[j] = a + b;
					v[j + h] = a - b;
				}
		for (int i = 0; i < kLines; ++i)
			m_l[i].d.push(0.25f * v[i] + (i & 1 ? -0.5f : 0.5f) * x);
	}

private:
	static constexpr int kLines = 16, kEarly = 8;
	struct Line {
		Delay d;
		double len = 1000;
		float mid = 0.9f, low = 0.0f;
		Lowpass damp, lowF;
		bool move = false;
		Wander wander;
	} m_l[kLines];
	Biquad m_hp;
	Lowpass m_air;
	Delay m_pre;
	Allpass m_diff[4];
	int m_el[kEarly] = {}, m_er[kEarly] = {}, m_tailAt = 1;
	float m_eg[kEarly] = {}, m_swing = 8.0f;
};

// ----------------------------------------------------------------------------------------------------------------- AMBIENT
class Taj {
public:
	void prepare(double sr)
	{
		const double ms = 0.001 * sr;
		m_hp.highpass(70, 0.7, sr);
		m_chorus.alloc(30 * ms);
		m_chBase = float(11.0 * ms);
		m_chSwing = float(1.9 * ms);
		m_chL.set(1.7, sr, 0.0);
		m_chR.set(1.7, sr, 0.25);
		m_preL.alloc(81 * ms);
		m_preR.alloc(81 * ms);
		m_preLen = int(81 * ms);
		static const double df[2][4] = {{4.73, 7.91, 13.37, 22.1}, {5.21, 8.53, 12.07, 24.3}};
		for (int c = 0; c < 2; ++c)
			for (int i = 0; i < 4; ++i)
				m_diff[c][i].set(df[c][i] * ms, 0.70f);
		// The ring: four stations, each two all-passes and a delay, one after another and round again.
		static const double a1[4] = {31.3, 38.9, 35.7, 42.1}, a2[4] = {61.9, 73.3, 67.1, 80.9}, d[4] = {97.7, 113.9, 127.3, 89.1};
		double total = 0;
		for (int i = 0; i < 4; ++i)
			total += a1[i] + a2[i] + d[i];
		m_turn = float(std::pow(10.0, -3.0 * total * 0.001 / 4.0 / 6.4)); // six seconds
		for (int i = 0; i < 4; ++i) {
			auto &b = m_b[i];
			b.a1.set(a1[i] * ms, 0.60f, 4 * ms);
			b.a2.set(a2[i] * ms, 0.55f);
			b.len = int(d[i] * ms);
			b.d.alloc(b.len + 8);
			b.damp.set(6200 + 350 * i, sr);
			b.bass.set(95, sr);
			b.lfo.set(0.31 + 0.11 * i, sr, 0.25 * i);
			m_tap[0][i] = int(d[i] * ms * (0.23 + 0.17 * i));
			m_tap[1][i] = int(d[i] * ms * (0.81 - 0.19 * i));
		}
		m_swing = float(0.55 * ms);
		clear();
	}
	void clear()
	{
		m_hp.clear();
		m_chorus.clear(); m_preL.clear(); m_preR.clear();
		for (auto &c : m_diff)
			for (auto &a : c) a.d.clear();
		for (auto &b : m_b) {
			b.a1.d.clear(); b.a2.d.clear(); b.d.clear();
			b.damp.s = b.bass.s = 0.0f;
		}
		m_chBack = 0.0f;
	}
	void run(float in, float &l, float &r)
	{
		const float x = m_hp.run(in);
		// the chorus, the dry sound beside it, as the preset has it
		const float cl = m_chorus.frac(m_chBase + m_chSwing * m_chL.run()), cr = m_chorus.frac(m_chBase * 1.21f + m_chSwing * m_chR.run());
		m_chBack = 0.5f * (cl + cr);
		m_chorus.push(x + 0.2f * m_chBack);
		m_preL.push(0.6f * x + 0.8f * cl);
		m_preR.push(0.6f * x + 0.8f * cr);
		float a = m_preL.at(m_preLen), b = m_preR.at(m_preLen);
		for (int i = 0; i < 4; ++i) {
			a = m_diff[0][i].run(a);
			b = m_diff[1][i].run(b);
		}
		float ring = m_b[3].d.at(m_b[3].len);
		l = r = 0.0f;
		float next[4];
		for (int i = 0; i < 4; ++i) {
			next[i] = ring;
			ring = m_b[i].d.at(m_b[i].len);
		}
		for (int i = 0; i < 4; ++i) {
			auto &s = m_b[i];
			float v = m_turn * next[i] + (i == 0 ? a : i == 2 ? b : 0.0f);
			v = s.damp.run(v);
			v -= 0.5f * s.bass.run(v);   // a little bass lost each time round: a long tail that never goes muddy
			v = s.a2.run(s.a1.run(v, m_swing * s.lfo.run()));
			v = std::trunc(v * 262144.0f) * (1.0f / 262144.0f); // cut towards zero far below hearing, so the tail ends in silence
			s.d.push(v / (1.0f + 0.012f * v * v));
			l += (i & 1 ? -1.0f : 1.0f) * s.d.at(std::max(1, m_tap[0][i]));
			r += (i & 2 ? -1.0f : 1.0f) * s.d.at(std::max(1, m_tap[1][i]));
		}
	}

private:
	struct Station {
		Allpass a1, a2;
		Delay d;
		int len = 1;
		Lowpass damp, bass;
		Osc lfo;
	} m_b[4];
	Biquad m_hp;
	Delay m_chorus, m_preL, m_preR;
	Osc m_chL, m_chR;
	Allpass m_diff[2][4];
	int m_preLen = 1, m_tap[2][4] = {};
	float m_chBase = 100, m_chSwing = 10, m_chBack = 0, m_turn = 0.8f, m_swing = 10;
};
} // namespace verb

class Reverb {
public:
	enum Type { Off = 0, SpringTank = 1, SteelPlate = 2, ConcertHall = 3, Ambient = 4 };

	void prepare(double sampleRate)
	{
		m_sr = sampleRate > 8000.0 ? sampleRate : 44100.0;
		m_spring.prepare(m_sr);
		m_plate.prepare(m_sr);
		m_hall.prepare(m_sr);
		m_taj.prepare(m_sr);
		m_quiet = 0;
	}

	// 0 = off. The change is made smoothly: the old tail fades out over a few milliseconds, then the new character starts empty and fades in.
	void setType(int t)
	{
		m_want = std::clamp(t, 0, 4);
		if (m_type == Off && m_want != Off) { // nothing is sounding: start at once
			m_type = m_want;
			clear(m_type);
			m_gainNow = 0.0f;
		}
	}
	// MIX 0..1: up to the middle the reverb is added to the whole dry sound (the middle is the plain setting); above it the dry sound
	// fades away and the reverb grows, until at 1 only the cloud is left.
	void setMix(float mix)
	{
		mix = std::clamp(mix, 0.0f, 1.0f);
		m_dryTarget = mix <= 0.5f ? 1.0f : 1.0f - (mix - 0.5f) * 2.0f;
		m_wetTarget = mix <= 0.5f ? mix * 2.0f : 1.0f - (mix - 0.5f) * 0.64f; // all cloud (mix 1) is about as loud as the dry sound was
	}
	int type() const { return m_type; }
	bool active() const { return m_type != Off || m_want != Off; }

	// In: the dry mix (mono sum fed to the reverb). Adds the wet sound to l and r (r may be null: mono).
	void process(float *l, float *r, int n)
	{
		if (m_type == Off || n <= 0)
			return;
		// Nothing coming in and the tail gone (under -130 dB for half a second): no need to run it.
		float peak = 0.0f;
		for (int i = 0; i < n; ++i)
			peak = std::max(peak, r != nullptr ? std::abs(l[i]) + std::abs(r[i]) : std::abs(l[i]));
		if (peak < 1e-7f && m_quiet > int(0.5 * m_sr) && m_want == m_type && m_gainNow >= 1.0f)
			return;
		const float step = 1.0f / float(0.03 * m_sr); // 30 ms fades
		const float sm = 1.0f - std::exp(-1.0f / float(0.005 * m_sr)); // the mix glides over 5 ms
		float wetPeak = 0.0f;
		for (int i = 0; i < n; ++i) {
			if (m_want != m_type) { // fading out for a change
				m_gainNow -= step;
				if (m_gainNow <= 0.0f) {
					m_gainNow = 0.0f;
					m_type = m_want;
					if (m_type == Off)
						return;
					clear(m_type);
				}
			} else if (m_gainNow < 1.0f) {
				m_gainNow = std::min(1.0f, m_gainNow + step);
			}
			const float in = m_gainNow * (r != nullptr ? 0.5f * (l[i] + r[i]) : l[i]); // (faded in too: a wave cut in half way would click in every reflection)
			float wl = 0.0f, wr = 0.0f;
			switch (m_type) {
			case SpringTank: m_spring.run(in, wl, wr); break;
			case SteelPlate: m_plate.run(in, wl, wr); break;
			case ConcertHall: m_hall.run(in, wl, wr); break;
			default: m_taj.run(in, wl, wr); break;
			}
			wetPeak = std::max(wetPeak, std::abs(wl) + std::abs(wr));
			m_dryNow += sm * (m_dryTarget - m_dryNow);
			m_wetNow += sm * (m_wetTarget - m_wetNow);
			const float dryG = 1.0f - (1.0f - m_dryNow) * m_gainNow; // the dry sound comes back smoothly when the reverb is switched away
			const float wetG = kLevel[m_type] * m_wetNow * m_gainNow;
			if (r != nullptr) {
				l[i] = l[i] * dryG + wl * wetG;
				r[i] = r[i] * dryG + wr * wetG;
			} else {
				l[i] = l[i] * dryG + 0.5f * (wl + wr) * wetG;
			}
		}
		m_quiet = std::max(peak, wetPeak) < 3e-7f ? std::min(m_quiet + n, 1 << 28) : 0;
	}

private:
	static constexpr float kLevel[5] = {0.0f, 0.9f, 1.0f, 1.1f, 1.15f};
	void clear(int t)
	{
		m_quiet = 0;
		if (t == SpringTank) m_spring.clear();
		else if (t == SteelPlate) m_plate.clear();
		else if (t == ConcertHall) m_hall.clear();
		else if (t == Ambient) m_taj.clear();
	}
	double m_sr = 44100.0;
	int m_type = Off, m_want = Off, m_quiet = 0;
	float m_gainNow = 1.0f, m_dryTarget = 1.0f, m_wetTarget = 1.0f, m_dryNow = 1.0f, m_wetNow = 1.0f;
	verb::Spring m_spring;
	verb::Plate m_plate;
	verb::Hall m_hall;
	verb::Taj m_taj;
};

} // namespace tb303
