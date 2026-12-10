// bar_math.h - quota bar layout, without Arduino dependencies (host-testable)
//
// The display is cut into two halves, like two tachometers:
//
//   digit:  1  2 | 3 ........ N/2 | N/2+1 ...... N-2 | N-1  N
//           5h % | 5-hour bar  -> | <-  weekly bar   | wk %
//
//   Number digits: the percent, rounded down. 100 shows "FU",
//   below 10 shows one digit at the border ("7 " on the left, " 7" on the
//   right), and an unknown value shows "--".
//   Left bar  (digits 3 .. N/2):    5-hour percent. Lit from next to its
//                                    number; it grows away from the number.
//   Right bar (digits N/2+1 .. N-2): weekly percent. Lit from next to its
//                                    number; it grows away from the number.
//
//   The firmware shows any percent. desk-agent sends the quota used, so the
//   gauges rise like a tachometer and FU means the limit is reached.
//
// Each digit has BAR_STEPS fill levels (one per segment), so a 10-digit bar
// has 140 steps. Fill order inside one digit, for a bar lit from the left:
// column by column, the upper segment before the lower one, the full-width
// top and bottom bars last:
//    1 f  upper-left vertical      8 j  upper-right diagonal
//    2 e  lower-left vertical      9 g2 right middle bar
//    3 h  upper-left diagonal     10 m  lower-right diagonal
//    4 g1 left middle bar         11 b  upper-right vertical
//    5 k  lower-left diagonal     12 c  lower-right vertical
//    6 i  upper center vertical   13 a  top bar
//    7 l  lower center vertical   14 d  bottom bar (all 14 segments lit)
// A bar lit from the right uses the mirror order: b c j g2 m i l h g1 k f e a d.
//
// Character codes (valid only while the bar is shown, see bar.h):
//   BAR_LEFT(1..13)  = 0xE1..0xED   partial digit, filled from the left
//   BAR_FULL         = 0xEF         all segments
//   BAR_RIGHT(1..13) = 0xF1..0xFD   partial digit, filled from the right
//   ' '                             empty digit

#pragma once
#include <stdint.h>

#define BAR_STEPS      14
#define BAR_CODE_BASE  0xE0
#define BAR_CODES      32              // 0xE0 .. 0xFF
#define BAR_FULL       0xEF
#define BAR_LEFT(n)    (0xE0 + (n))
#define BAR_RIGHT(n)   (0xF0 + (n))

static inline uint8_t barIsCode(uint8_t c) {
	return (c >= BAR_LEFT(1) && c <= BAR_LEFT(BAR_STEPS - 1)) || c == BAR_FULL ||
	       (c >= BAR_RIGHT(1) && c <= BAR_RIGHT(BAR_STEPS - 1));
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

#define BAR_NUMBER_DIGITS 2

static inline int barKnown(float pct) {
	return pct >= 0;                         // false for NaN and negative
}

// The two number characters, as read left to right. <atLeft> is 1 for the
// 5-hour number (border on its left) and 0 for the weekly number.
static inline void barNumber(char *two, float pct, int atLeft) {
	if (!barKnown(pct)) { two[0] = '-'; two[1] = '-'; return; }
	if (pct >= 100) { two[0] = 'F'; two[1] = 'U'; return; }
	const int v = (int) pct;                 // rounds down; pct >= 0 here
	if (v >= 10) { two[0] = (char) ('0' + v / 10); two[1] = (char) ('0' + v % 10); return; }
	two[atLeft ? 0 : 1] = (char) ('0' + v);  // one digit, at the border
	two[atLeft ? 1 : 0] = ' ';
}

// Fill out[0..n-1] with characters and bar codes. n must be even, at least 8
// (12 or 24 on real hardware). A negative percent means "unknown".
static inline void barLayout(uint8_t *out, int n, float fiveHourPct, float weeklyPct) {
	const int half = n / 2;
	const int digits = half - BAR_NUMBER_DIGITS;   // bar digits per half
	const int left = barSteps(fiveHourPct, digits);
	const int right = barSteps(weeklyPct, digits);
	char num[2];
	barNumber(num, fiveHourPct, 1);
	out[0] = (uint8_t) num[0];
	out[1] = (uint8_t) num[1];
	for (int i = 0; i < digits; i++)
		out[BAR_NUMBER_DIGITS + i] = barCode(barClamp(left - i * BAR_STEPS), 0);
	for (int i = 0; i < digits; i++)
		out[n - BAR_NUMBER_DIGITS - 1 - i] = barCode(barClamp(right - i * BAR_STEPS), 1);
	barNumber(num, weeklyPct, 0);
	out[n - 2] = (uint8_t) num[0];
	out[n - 1] = (uint8_t) num[1];
}

// The 14 segments, each a mask in one font table's bit layout.
typedef struct {
	uint32_t a, b, c, d, e, f, g1, g2, h, i, j, k, l, m;
} BarSegments;

// Derive the segments from glyphs that every S14Clock font has.
// Checked offline on all v2, v2l and v3 tables (normal, rotated, charlieplex):
// each mask is one segment, and they are all different.
//   L - _ = f e     u lights c d e (lower verticals)
//   K & - = g1      \ lights h m,  ' lights i (upper center)
static inline BarSegments barSegmentsFromFont(const uint32_t *f) {
	BarSegments s;
	const uint32_t L = f['L'], U = f['_'], M = f['-'], K = f['K'];
	const uint32_t low = f['u'], back = f['\\'], tick = f['\''];
	const uint32_t ef = L & ~U;
	const uint32_t jm = K & ~ef & ~M;
	const uint32_t hk = f['X'] & ~jm;
	const uint32_t bc = f['H'] & ~ef & ~M;
	const uint32_t il = f['T'] & ~(f['F'] & ~ef & ~M);
	s.d  = U;
	s.g1 = K & M;
	s.g2 = M & ~s.g1;
	s.a  = f['F'] & ~ef & ~M;
	s.e  = ef & low;   s.f = ef & ~low;
	s.c  = bc & low;   s.b = bc & ~low;
	s.h  = hk & back;  s.k = hk & ~back;
	s.m  = jm & back;  s.j = jm & ~back;
	s.i  = il & tick;  s.l = il & ~tick;
	return s;
}

// Mask for one bar code. Returns 0 for other codes.
static inline uint32_t barMaskFor(const BarSegments *s, uint8_t code) {
	const uint32_t fromLeft[BAR_STEPS] = {
		s->f, s->e, s->h, s->g1, s->k, s->i, s->l, s->j, s->g2, s->m, s->b, s->c, s->a, s->d,
	};
	const uint32_t fromRight[BAR_STEPS] = {
		s->b, s->c, s->j, s->g2, s->m, s->i, s->l, s->h, s->g1, s->k, s->f, s->e, s->a, s->d,
	};
	const uint32_t *order = 0;
	int n = 0;
	if (code == BAR_FULL) { order = fromLeft; n = BAR_STEPS; }
	else if (code >= BAR_LEFT(1) && code <= BAR_LEFT(BAR_STEPS - 1)) { order = fromLeft; n = code - BAR_LEFT(0); }
	else if (code >= BAR_RIGHT(1) && code <= BAR_RIGHT(BAR_STEPS - 1)) { order = fromRight; n = code - BAR_RIGHT(0); }
	uint32_t mask = 0;
	for (int i = 0; i < n; i++) mask |= order[i];
	return mask;
}

// LED on-time for a mask: like asciiOnOff, about one unit per segment,
// capped at 8 (the value for '8') so full digits do not overrun the slot.
static inline uint8_t barOnTime(uint32_t mask) {
	uint8_t n = 0;
	for (; mask; mask &= mask - 1) n++;
	return n > 8 ? 8 : n;
}
