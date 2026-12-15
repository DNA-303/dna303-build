// RANDOM: a random acid-style pattern for the internal sequencer. The real TB-303 has no such
// feature; this only produces steps, which the plugin writes into pattern memory with
// Machine::writePattern (the same format the firmware writes from the panel).
//
// The style: 16 steps in the minor pentatonic around C (root heaviest, a few passing tones),
// about a fifth of the steps rests, a third accented, some slides and ties, and octave jumps.
#pragma once

#include "machine.h"

#include <random>
#include <vector>

namespace tb303 {

inline std::vector<Machine::Step> randomPattern(std::mt19937 &rng)
{
	auto chance = [&](double p) { return std::uniform_real_distribution<double>(0.0, 1.0)(rng) < p; };
	// C, D#, F, G, A# and C' as the body (C weighted most), D and G# as passing tones.
	static const int body[] = {0, 0, 0, 0, 3, 3, 5, 5, 7, 7, 10, 10, 12, 2, 8};
	for (int attempt = 0; attempt < 50; ++attempt) {
		std::vector<Machine::Step> steps(16);
		int notes = 0, accents = 0;
		for (int i = 0; i < 16; ++i) {
			Machine::Step &st = steps[size_t(i)];
			const bool prevNote = i > 0 && steps[size_t(i - 1)].time != Machine::Step::Rest;
			if (i > 0 && chance(0.2)) {
				st.time = Machine::Step::Rest;
				continue;
			}
			if (prevNote && chance(0.07)) {
				st.time = Machine::Step::Tie;
				st.key = steps[size_t(i - 1)].key;
				continue;
			}
			st.time = Machine::Step::Note;
			st.key = uint8_t(body[std::uniform_int_distribution<int>(0, int(sizeof(body) / sizeof(body[0])) - 1)(rng)]);
			if (st.key == 12 && chance(0.5))
				st.key = 0;
			const double o = std::uniform_real_distribution<double>(0.0, 1.0)(rng);
			st.down = o < 0.18;
			st.up = !st.down && o < 0.28;
			st.accent = chance(0.3);
			st.slide = chance(0.2);
			++notes;
			accents += st.accent ? 1 : 0;
		}
		if (notes >= 8 && accents >= 1)
			return steps;
	}
	std::vector<Machine::Step> steps(16);
	for (auto &st : steps) {
		st.time = Machine::Step::Note;
		st.key = 0;
	}
	return steps;
}

// WILD: the same kind of pattern, but the pitch goes everywhere: all thirteen keys, DOWN and UP
// on most steps (so the line leaps between the low octave and the high one), fewer rests, more
// accents and slides.
inline std::vector<Machine::Step> wildPattern(std::mt19937 &rng)
{
	auto chance = [&](double p) { return std::uniform_real_distribution<double>(0.0, 1.0)(rng) < p; };
	for (int attempt = 0; attempt < 50; ++attempt) {
		std::vector<Machine::Step> steps(16);
		int notes = 0, down = 0, up = 0;
		for (int i = 0; i < 16; ++i) {
			Machine::Step &st = steps[size_t(i)];
			const bool prevNote = i > 0 && steps[size_t(i - 1)].time != Machine::Step::Rest;
			if (i > 0 && chance(0.1)) {
				st.time = Machine::Step::Rest;
				continue;
			}
			if (prevNote && chance(0.05)) {
				st.time = Machine::Step::Tie;
				st.key = steps[size_t(i - 1)].key;
				continue;
			}
			st.time = Machine::Step::Note;
			st.key = uint8_t(std::uniform_int_distribution<int>(0, 12)(rng));
			const double o = std::uniform_real_distribution<double>(0.0, 1.0)(rng);
			st.down = o < 0.32;
			st.up = !st.down && o < 0.67;
			st.accent = chance(0.4);
			st.slide = chance(0.28);
			++notes;
			down += st.down ? 1 : 0;
			up += st.up ? 1 : 0;
		}
		if (notes >= 10 && down >= 3 && up >= 3)
			return steps;
	}
	return randomPattern(rng);
}

// SAFE: very tame. A short phrase that stays close to one root, moves by small steps, mostly
// repeats the root, keeps to the plain octave and has few accents and slides. The root is C most of
// the time (about two in three patterns); otherwise it is one of the other friendly roots.
inline std::vector<Machine::Step> safePattern(std::mt19937 &rng)
{
	auto chance = [&](double p) { return std::uniform_real_distribution<double>(0.0, 1.0)(rng) < p; };
	static const int roots[] = {2, 3, 5, 7, 8, 10}; // D, D#, F, G, G#, A#
	const int root = chance(0.65) ? 0 : roots[std::uniform_int_distribution<int>(0, 5)(rng)];
	static const int scale[] = {0, 3, 5, 7, 10}; // minor pentatonic degrees above the root
	std::vector<Machine::Step> steps(16);
	int degree = 0, accents = 0;
	for (int i = 0; i < 16; ++i) {
		Machine::Step &st = steps[size_t(i)];
		const bool prevNote = i > 0 && steps[size_t(i - 1)].time != Machine::Step::Rest;
		if (i > 0 && chance(0.14)) {
			st.time = Machine::Step::Rest;
			continue;
		}
		if (prevNote && chance(0.06)) {
			st.time = Machine::Step::Tie;
			st.key = steps[size_t(i - 1)].key;
			st.up = steps[size_t(i - 1)].up;
			continue;
		}
		// Mostly the root; otherwise a step to a neighbouring degree.
		if (chance(0.5))
			degree = 0;
		else
			degree = std::clamp(degree + (chance(0.5) ? 1 : -1), 0, 4);
		const int semis = root + scale[degree];
		st.time = Machine::Step::Note;
		st.key = uint8_t(semis % 12);
		st.up = semis >= 12; // wraps into the next octave, never out of the keyboard's range
		st.accent = accents < 3 && chance(0.15);
		accents += st.accent ? 1 : 0;
		st.slide = chance(0.06);
	}
	steps[0].time = Machine::Step::Note;
	steps[0].key = uint8_t(root % 12);
	steps[0].up = root >= 12;
	return steps;
}

} // namespace tb303
