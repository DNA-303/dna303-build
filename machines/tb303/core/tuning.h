// Micro tuning: how far (in cents) each MIDI note sits from the usual 12-tone equal temperament.
// Built-in tunings are twelve offsets, one per pitch class (C..B); files (.tun, .scl) and the DAW's MIDI Tuning Standard messages
// give one offset per note.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

namespace tb303 {

struct TuningDef {
	const char *name;
	float cents[12]; // offsets from equal temperament, C..B
};

inline const std::vector<TuningDef> &tunings()
{
	static const std::vector<TuningDef> t = {
	    {"12-TET (NORMAL)", {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
	    {"JUST INTONATION", {0, 11.73f, 3.91f, 15.64f, -13.69f, -1.96f, -9.78f, 1.96f, 13.69f, -15.64f, 17.60f, -11.73f}},
	    {"PYTHAGOREAN", {0, -9.78f, 3.91f, -5.87f, 7.82f, -1.96f, 11.73f, 1.96f, -7.82f, 5.87f, -3.91f, 9.78f}},
	    {"RAST (E AND B HALF-FLAT)", {0, 0, 0, 0, -50, 0, 0, 0, 0, 0, 0, -50}},
	    {"BAYATI (E HALF-FLAT)", {0, 0, 0, 0, -50, 0, 0, 0, 0, 0, 0, 0}},
	    {"SABA (D, G HALF-FLAT)", {0, 0, -50, 0, 0, 0, 0, -50, 0, 0, 0, 0}},
	    {"MEANTONE 1/4 COMMA", {0, -23.95f, -6.84f, 10.26f, -13.69f, 3.42f, -20.53f, -3.42f, -27.37f, -10.26f, 6.84f, -17.11f}},
	    {"WERCKMEISTER III", {0, -9.78f, -7.82f, -5.87f, -9.78f, -1.96f, -11.73f, -3.91f, -7.82f, -11.73f, -3.91f, -7.82f}},
	    {"ARABIC QUARTER-TONES (ALL BLACK KEYS HALF-FLAT)", {0, -50, 0, -50, 0, 0, -50, 0, -50, 0, -50, 0}},
	    {"SLENDRO (GAMELAN, STRONG)", {0, 20, 40, 60, 80, -20, 120, 20, 40, 60, -40, -20}},
	    {"WONKY (OUT OF TUNE, STRONG)", {0, 35, -30, 25, -35, 30, -25, 35, -30, 25, -35, 30}},
	    {"JUST 7-LIMIT (HARMONIC SEVENTH)", {0, 11.73f, 3.91f, 15.64f, -13.69f, -1.96f, -17.49f, 1.96f, 13.69f, -15.64f, -31.17f, -11.73f}},
	    {"OVERTONE SERIES (HARMONICS 8-16)", {0, 4.96f, 3.91f, -2.51f, -13.69f, 51.32f, 28.27f, 1.96f, 40.53f, 5.90f, -31.17f, -11.73f}},
	    {"MEANTONE 1/3 COMMA", {0, 26.07f, -10.43f, 15.64f, -20.86f, 5.21f, -31.28f, -5.21f, 20.86f, -15.64f, 10.43f, -26.07f}},
	    {"MEANTONE 1/5 COMMA", {0, 11.73f, -4.69f, 7.04f, -9.38f, 2.35f, -14.08f, -2.35f, 9.38f, -7.04f, 4.69f, -11.73f}},
	    {"BLACK KEYS HALF-SHARP (STRONG)", {0, 50, 0, 50, 0, 0, 50, 0, 50, 0, 50, 0}},
	    {"PELOG (GAMELAN, STRONG)", {0, 20, -80, -30, -130, 40, -60, -30, -15, -115, -50, -150}},
	    {"THAI 7-EQUAL (STRONG)", {0, 71.4f, -28.6f, 42.9f, -57.1f, 14.3f, -85.7f, -14.3f, -114.3f, -42.9f, -142.9f, -71.4f}},
	};
	return t;
}
inline int tuningCount() { return int(tunings().size()); }

// A whole-keyboard table of offsets, read from a file's text. Returns false (table untouched) when the text is not understood.
// .tun (AnaMark): [Tuning] note0=cents-from-C-1 ... ; [Exact Tuning] too.  .scl (Scala): a repeating scale, degree 0 on middle C.
inline bool parseTuningText(const std::string &text, bool isScl, std::array<float, 128> &out, std::string &name)
{
	std::vector<std::string> lines;
	{
		std::string cur;
		for (size_t k = 0; k < text.size(); ++k) {
			const char c = text[k];
			if (c == '\r' && k + 1 < text.size() && text[k + 1] == '\n')
				continue; // CR LF is one line break
			if (c == '\n' || c == '\r') {
				lines.push_back(cur);
				cur.clear();
			} else {
				cur += c;
			}
		}
		lines.push_back(cur);
	}
	auto trim = [](std::string s) {
		while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
		size_t i = 0;
		while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
		return s.substr(i);
	};
	std::array<float, 128> t{};
	if (!isScl) {
		bool any = false, inTuning = false, exact = false;
		std::array<bool, 128> got{};
		for (auto &raw : lines) {
			const std::string l = trim(raw);
			if (l.empty() || l[0] == ';') continue;
			if (l[0] == '[') {
				std::string h = l;
				std::transform(h.begin(), h.end(), h.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
				inTuning = h.rfind("[tuning]", 0) == 0 || h.rfind("[exact tuning]", 0) == 0;
				exact = h.rfind("[exact tuning]", 0) == 0;
				continue;
			}
			if (!inTuning) continue;
			std::string k = l.substr(0, l.find('='));
			std::transform(k.begin(), k.end(), k.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
			k = trim(k);
			if (l.find('=') == std::string::npos) continue;
			const std::string v = trim(l.substr(l.find('=') + 1));
			if (k.rfind("note", 0) == 0 && k.size() > 4) {
				const int n = std::atoi(k.c_str() + 4);
				if (n < 0 || n > 127) continue;
				const double cents = std::atof(v.c_str()); // from C-1, 0 = 12-TET note 0
				if (!exact || !got[size_t(n)]) {
					t[size_t(n)] = float(cents - 100.0 * n);
					got[size_t(n)] = true;
					any = true;
				}
			}
		}
		if (!any) return false;
		for (int n = 0; n < 128; ++n) // notes the file leaves out stay as equal temperament
			if (!got[size_t(n)]) t[size_t(n)] = 0.0f;
		out = t;
		return true;
	}
	// .scl
	std::vector<std::string> body;
	for (auto &raw : lines) {
		const std::string l = trim(raw);
		if (!l.empty() && l[0] == '!') continue;
		body.push_back(l);
	}
	if (body.size() < 2) return false;
	name = body[0];
	const int count = std::atoi(body[1].c_str());
	if (count < 1 || count > 128 || int(body.size()) < 2 + count) return false;
	std::vector<double> degs{0.0}; // cents above the root
	for (int i = 0; i < count; ++i) {
		std::string l = body[size_t(2 + i)];
		if (l.empty()) return false;
		l = l.substr(0, l.find_first_of(" \t"));
		double c = 0.0;
		if (l.find('.') != std::string::npos) {
			c = std::atof(l.c_str());
		} else {
			const auto slash = l.find('/');
			const double num = std::atof(l.c_str());
			const double den = slash == std::string::npos ? 1.0 : std::atof(l.c_str() + slash + 1);
			if (num <= 0.0 || den <= 0.0) return false;
			c = 1200.0 * std::log2(num / den);
		}
		degs.push_back(c);
	}
	const double period = degs.back();
	if (period <= 0.0) return false;
	degs.pop_back();
	for (int n = 0; n < 128; ++n) { // degree 0 on note 60
		const int rel = n - 60;
		const int cyc = int(std::floor(double(rel) / double(degs.size())));
		const int idx = rel - cyc * int(degs.size());
		const double cents = cyc * period + degs[size_t(idx)];
		t[size_t(n)] = float(cents - 100.0 * rel);
	}
	out = t;
	return true;
}

} // namespace tb303
