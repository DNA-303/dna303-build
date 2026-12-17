// DNA-303: a small stereo reverb with three characters: SPRING, PLATE and HALL. Written for this plugin from the textbook designs
// (Schroeder's comb and all-pass reverberator, as in Freeverb; a dispersive all-pass loop for the spring). No samples, nothing copied.
// Pure C++ (no JUCE). Everything is allocated in prepare(); process() does no allocation.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace tb303 {

class Reverb {
public:
	enum Type { Off = 0, Spring = 1, Plate = 2, Hall = 3, Ambient = 4 };

	void prepare(double sampleRate)
	{
		m_sr = sampleRate > 8000.0 ? sampleRate : 44100.0;
		build();
		clear();
	}

	// 0 = off; the buffers are emptied when the character changes so the old tail never plays through the new one.
	// The change is made smoothly: the old tail fades out over a few milliseconds, then the new character fades in (no click).
	void setType(int t)
	{
		m_want = std::clamp(t, 0, 4);
		if (m_type == Off && m_want != Off) { // nothing is sounding: start at once
			m_type = m_want;
			clear();
			configure();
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
		const float step = 1.0f / float(0.03 * m_sr); // 30 ms fades
		const float sm = 1.0f - std::exp(-1.0f / float(0.005 * m_sr)); // the mix glides over 5 ms
		for (int i = 0; i < n; ++i) {
			if (m_want != m_type) { // fading out for a change
				m_gainNow -= step;
				if (m_gainNow <= 0.0f) {
					m_gainNow = 0.0f;
					m_type = m_want;
					clear();
					if (m_type == Off)
						return;
					configure();
				}
			} else if (m_gainNow < 1.0f) {
				m_gainNow = std::min(1.0f, m_gainNow + step);
			}
			const float in = r != nullptr ? 0.5f * (l[i] + r[i]) : l[i];
			float wl, wr;
			if (m_type == Spring)
				spring(in, wl, wr);
			else
				room(in, wl, wr);
			m_dryNow += sm * (m_dryTarget - m_dryNow);
			m_wetNow += sm * (m_wetTarget - m_wetNow);
			const float dryG = 1.0f - (1.0f - m_dryNow) * m_gainNow; // the dry sound comes back smoothly when the reverb is switched away
			const float wetG = m_wet * m_wetNow * m_gainNow;
			l[i] = l[i] * dryG + wl * wetG;
			if (r != nullptr)
				r[i] = r[i] * dryG + wr * wetG;
		}
	}

private:
	struct Comb {
		std::vector<float> buf;
		int pos = 0;
		float filt = 0.0f;
	};
	struct Allpass {
		std::vector<float> buf;
		int pos = 0;
	};
	static constexpr int kCombs = 8, kAll = 6, kSpringAll = 6, kPre = 2;

	void alloc(std::vector<float> &v, int n)
	{
		v.assign(size_t(std::max(2, n)), 0.0f);
	}

	void build()
	{
		static const int combLen[kCombs] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
		static const int allLen[kAll] = {556, 441, 341, 225, 180, 89};
		static const int spAll[kSpringAll] = {53, 67, 83, 101, 127, 149};
		const double sc = m_sr / 44100.0;
		static const int preLen[kPre] = {142, 107};
		for (int k = 0; k < kPre; ++k)
			alloc(m_pre[k].buf, int(std::ceil(preLen[k] * sc)) + 4);
		for (int ch = 0; ch < 2; ++ch) {
			for (int k = 0; k < kCombs; ++k)
				alloc(m_comb[ch][k].buf, int(std::ceil((combLen[k] + ch * 23) * sc * 2.7)) + 4); // room for the longest (AMBIENT) length
			for (int k = 0; k < kAll; ++k)
				alloc(m_all[ch][k].buf, int(std::ceil((allLen[k] + ch * 23) * sc)) + 4);
			for (int k = 0; k < kSpringAll; ++k)
				alloc(m_spAll[ch][k].buf, int(std::ceil((spAll[k] + ch * 7) * sc)) + 4);
			alloc(m_spDelay[ch], int(std::ceil(0.05 * m_sr)) + 4);
		}
		alloc(m_pd, int(std::ceil(0.1 * m_sr)) + 4);
		configure();
	}

	void clear()
	{
		for (int ch = 0; ch < 2; ++ch) {
			for (auto &c : m_comb[ch]) { std::fill(c.buf.begin(), c.buf.end(), 0.0f); c.pos = 0; c.filt = 0.0f; }
			for (auto &a : m_all[ch]) { std::fill(a.buf.begin(), a.buf.end(), 0.0f); a.pos = 0; }
			for (auto &a : m_spAll[ch]) { std::fill(a.buf.begin(), a.buf.end(), 0.0f); a.pos = 0; }
			std::fill(m_spDelay[ch].begin(), m_spDelay[ch].end(), 0.0f);
			m_spPos[ch] = 0;
			m_spLp[ch] = 0.0f;
		}
		std::fill(m_pd.begin(), m_pd.end(), 0.0f);
		m_pdPos = 0;
		for (auto &a : m_pre) { std::fill(a.buf.begin(), a.buf.end(), 0.0f); a.pos = 0; }
		m_hp = m_hpIn = 0.0f;
	}

	// Lengths and feedback for the chosen character.
	void configure()
	{
		static const int combLen[kCombs] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
		static const int allLen[kAll] = {556, 441, 341, 225, 180, 89};
		static const int spAll[kSpringAll] = {53, 67, 83, 101, 127, 149};
		const double sc = m_sr / 44100.0;
		double stretch = 1.0;
		if (m_type == Hall) { stretch = 1.9; m_fb = 0.945f; m_damp = 0.52f; m_gain = 0.016f; m_wet = 0.75f; m_pdSec = 0.035; } // a vast, dark stone hall: about 6 seconds, a slow bloom
		else if (m_type == Ambient) { stretch = 2.6; m_fb = 0.9757f; m_damp = 0.62f; m_gain = 0.016f; m_wet = 0.55f; m_pdSec = 0.06; } // a long, dark, washy bloom
		else if (m_type == Plate) { stretch = 0.8; m_fb = 0.915f; m_damp = 0.07f; m_gain = 0.016f; m_wet = 0.66f; m_pdSec = 0.008; } // a bright, dense, smooth plate: about 2 seconds
		else { stretch = 1.0; m_fb = 0.78f; m_damp = 0.3f; m_gain = 1.0f; m_wet = 1.2f; m_pdSec = 0.0; } // a spring tank, as in a tape echo: short, dark, drippy
		for (int ch = 0; ch < 2; ++ch) {
			for (int k = 0; k < kCombs; ++k)
				m_combLen[ch][k] = std::max(8, int((combLen[k] + ch * 23) * sc * stretch));
			for (int k = 0; k < kAll; ++k)
				m_allLen[ch][k] = std::max(4, int((allLen[k] + ch * 23) * sc));
			for (int k = 0; k < kSpringAll; ++k)
				m_spAllLen[ch][k] = std::max(4, int((spAll[k] + ch * 7) * sc));
			m_spDelLen[ch] = std::max(8, int((ch == 0 ? 0.034 : 0.038) * m_sr));
		}
		{
			static const int preLen[kPre] = {142, 107};
			for (int k = 0; k < kPre; ++k)
				m_preLen[k] = std::max(4, int(preLen[k] * sc));
		}
		m_pdLen = int(m_pdSec * m_sr);
		m_lpK = 1.0f - std::exp(-6.2831853f * (m_type == Spring ? 2800.0f : 3800.0f) / float(m_sr));
		m_hpK = 1.0f - std::exp(-6.2831853f * 160.0f / float(m_sr));
	}

	// HALL and PLATE: eight damped feedback combs in parallel, four all-passes in series, per side.
	void room(float in, float &wl, float &wr)
	{
		float x = in;
		if (m_pdLen > 0) { // pre-delay
			m_pd[size_t(m_pdPos)] = in;
			int rp = m_pdPos - m_pdLen;
			if (rp < 0)
				rp += int(m_pd.size());
			x = m_pd[size_t(rp)];
			if (++m_pdPos >= int(m_pd.size()))
				m_pdPos = 0;
		}
		for (int k = 0; k < kPre; ++k) { // input diffusion: the sound is smeared before it reaches the combs, so the tail is smooth, not grainy
			auto &a = m_pre[k];
			if (a.pos >= m_preLen[k])
				a.pos = 0;
			const float bo = a.buf[size_t(a.pos)];
			const float v = x - 0.6f * bo;
			a.buf[size_t(a.pos)] = v;
			x = bo + 0.6f * v;
			++a.pos;
		}
		x *= m_gain;
		float out[2];
		for (int ch = 0; ch < 2; ++ch) {
			float s = 0.0f;
			for (int k = 0; k < kCombs; ++k) {
				auto &c = m_comb[ch][k];
				const int len = m_combLen[ch][k];
				if (c.pos >= len)
					c.pos = 0;
				const float y = c.buf[size_t(c.pos)];
				c.filt = y * (1.0f - m_damp) + c.filt * m_damp;
				c.buf[size_t(c.pos)] = x + c.filt * m_fb;
				++c.pos;
				s += y;
			}
			for (int k = 0; k < kAll; ++k) {
				auto &a = m_all[ch][k];
				const int len = m_allLen[ch][k];
				if (a.pos >= len)
					a.pos = 0;
				const float bo = a.buf[size_t(a.pos)];
				const float y = -s + bo;
				a.buf[size_t(a.pos)] = s + bo * 0.5f;
				++a.pos;
				s = y;
			}
			out[ch] = s;
		}
		wl = out[0];
		wr = out[1];
	}

	// SPRING: the sound goes round a short loop whose all-passes smear the highs behind the lows (the "boing" of a spring's dispersion).
	void spring(float in, float &wl, float &wr)
	{
		m_hp += m_hpK * (in - m_hp); // keep the bass out of the tank
		const float x = (in - m_hp) * 0.5f;
		float out[2];
		for (int ch = 0; ch < 2; ++ch) {
			auto &d = m_spDelay[ch];
			const int dl = m_spDelLen[ch];
			int rp = m_spPos[ch] - dl;
			if (rp < 0)
				rp += int(d.size());
			float y = d[size_t(rp)];
			m_spLp[ch] += m_lpK * (y - m_spLp[ch]); // each trip round loses some top
			y = m_spLp[ch];
			float s = x + y * m_fb;
			for (int k = 0; k < kSpringAll; ++k) {
				auto &a = m_spAll[ch][k];
				const int len = m_spAllLen[ch][k];
				if (a.pos >= len)
					a.pos = 0;
				const float bo = a.buf[size_t(a.pos)];
				const float v = s - 0.65f * bo; // all-pass with g = 0.65
				a.buf[size_t(a.pos)] = v;
				s = bo + 0.65f * v;
				++a.pos;
			}
			d[size_t(m_spPos[ch])] = s;
			if (++m_spPos[ch] >= int(d.size()))
				m_spPos[ch] = 0;
			out[ch] = s;
		}
		wl = out[0];
		wr = out[1];
	}

	double m_sr = 44100.0;
	int m_type = Off, m_want = Off;
	float m_gainNow = 1.0f, m_dryTarget = 1.0f, m_wetTarget = 1.0f, m_dryNow = 1.0f, m_wetNow = 1.0f;
	float m_fb = 0.8f, m_damp = 0.3f, m_gain = 0.016f, m_wet = 1.0f, m_lpK = 0.3f, m_hpK = 0.02f;
	float m_hp = 0.0f, m_hpIn = 0.0f;
	double m_pdSec = 0.0;
	int m_pdLen = 0, m_pdPos = 0;
	std::vector<float> m_pd;
	Comb m_comb[2][kCombs];
	Allpass m_all[2][kAll], m_spAll[2][kSpringAll], m_pre[kPre];
	int m_preLen[kPre] = {0, 0};
	int m_combLen[2][kCombs] = {}, m_allLen[2][kAll] = {}, m_spAllLen[2][kSpringAll] = {}, m_spDelLen[2] = {};
	std::vector<float> m_spDelay[2];
	int m_spPos[2] = {0, 0};
	float m_spLp[2] = {0.0f, 0.0f};
};

} // namespace tb303
