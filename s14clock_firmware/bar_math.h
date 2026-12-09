// bar_math.h - quota bar layout, without Arduino dependencies (host-testable)
//
// The display is cut into two halves.
//   Left half  (digits 1 .. N/2):   5-hour quota remaining. Lit from the left
//                                    border; it drains toward the left border.
//   Right half (digits N/2+1 .. N): weekly quota remaining. Lit from the right
//                                    border; it drains toward the right border.
//
// Each digit has BAR_STEPS fill levels, so a 12-digit half has 60 steps.
// Fill order inside one digit, for a bar lit from the left:
//   1: left verticals          (e f)
//   2: + left diagonals, g1    (h k g1)
//   3: + center verticals      (i l)
//   4: + right diagonals, g2   (j m g2)
//   5: + right verticals, a, d (b c a d) = all 14 segments
// A bar lit from the right uses the mirror order.
//
// Character codes (valid only while the bar is shown, see bar.h):
//   BAR_LEFT(1..4)  = 0xF1..0xF4   partial digit, filled from the left
//   BAR_FULL        = 0xF5         all segments
//   BAR_RIGHT(1..4) = 0xF9..0xFC   partial digit, filled from the right
//   ' '                            empty digit

#pragma once
#include <stdint.h>

#define BAR_STEPS      5
#define BAR_FULL       0xF5
#define BAR_LEFT(n)    (0xF0 + (n))
#define BAR_RIGHT(n)   (0xF8 + (n))

static inline uint8_t barIsCode(uint8_t c) {
	return (c >= BAR_LEFT(1) && c <= BAR_FULL) || (c >= BAR_RIGHT(1) && c <= BAR_RIGHT(4));
}

// Percent (0..100) -> lit steps in a half of <digits> digits, rounded.
static inline int barSteps(float pct, int digits) {
	if (!(pct > 0)) return 0;                // also catches NaN
	if (pct >= 100) return digits * BAR_STEPS;
	int total = digits * BAR_STEPS;
	return (int) (pct * total / 100.0f + 0.5f);
}

// Code for one digit that has <level> (0..BAR_STEPS) steps lit.
static inline uint8_t barCode(int level, int fromRight) {
	if (level <= 0) return ' ';
	if (level >= BAR_STEPS) return BAR_FULL;
	return fromRight ? BAR_RIGHT(level) : BAR_LEFT(level);
}

static inline int barClamp(int v) {
	return v < 0 ? 0 : v > BAR_STEPS ? BAR_STEPS : v;
}

// Fill out[0..n-1] with codes. n must be even (12 or 24).
// A negative percent leaves that half blank.
static inline void barLayout(uint8_t *out, int n, float fiveHourPct, float weeklyPct) {
	const int half = n / 2;
	const int left = barSteps(fiveHourPct, half);
	const int right = barSteps(weeklyPct, half);
	for (int i = 0; i < half; i++)
		out[i] = barCode(barClamp(left - i * BAR_STEPS), 0);
	for (int i = half; i < n; i++)
		out[i] = barCode(barClamp(right - (n - 1 - i) * BAR_STEPS), 1);
}

// Segment groups, each a mask in one font table's bit layout.
typedef struct {
	uint32_t ef, hk, g1, il, jm, g2, bc, a, d;
} BarGroups;

// Derive the groups from glyphs that every S14Clock font has.
// Checked offline on all v2, v2l and v3 tables (normal, rotated, charlieplex):
// the groups are disjoint and hold 14 segments in total.
static inline BarGroups barGroupsFromFont(const uint32_t *f) {
	BarGroups g;
	const uint32_t L = f['L'], U = f['_'], M = f['-'], K = f['K'];
	g.ef = L & ~U;
	g.d  = U;
	g.g1 = K & M;
	g.g2 = M & ~g.g1;
	g.jm = K & ~g.ef & ~M;
	g.hk = f['X'] & ~g.jm;
	g.bc = f['H'] & ~g.ef & ~M;
	g.a  = f['F'] & ~g.ef & ~M;
	g.il = f['T'] & ~g.a;
	return g;
}

// Mask for one bar code, from the groups. Returns 0 for other codes.
static inline uint32_t barMaskFor(const BarGroups *g, uint8_t code) {
	const uint32_t full = g->ef | g->hk | g->g1 | g->il | g->jm | g->g2 | g->bc | g->a | g->d;
	const uint32_t fromLeft[5] = {
		g->ef,
		g->ef | g->hk | g->g1,
		g->ef | g->hk | g->g1 | g->il,
		g->ef | g->hk | g->g1 | g->il | g->jm | g->g2,
		full,
	};
	const uint32_t fromRight[5] = {
		g->bc,
		g->bc | g->jm | g->g2,
		g->bc | g->jm | g->g2 | g->il,
		g->bc | g->jm | g->g2 | g->il | g->hk | g->g1,
		full,
	};
	if (code == BAR_FULL) return full;
	if (code >= BAR_LEFT(1) && code <= BAR_LEFT(4)) return fromLeft[code - BAR_LEFT(1)];
	if (code >= BAR_RIGHT(1) && code <= BAR_RIGHT(4)) return fromRight[code - BAR_RIGHT(1)];
	return 0;
}

// LED on-time for a mask: like asciiOnOff, about one unit per segment,
// capped at 8 (the value for '8') so full digits do not overrun the slot.
static inline uint8_t barOnTime(uint32_t mask) {
	uint8_t n = 0;
	for (; mask; mask &= mask - 1) n++;
	return n > 8 ? 8 : n;
}
