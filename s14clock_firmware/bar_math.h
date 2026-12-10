// bar_math.h - quota bar layout, without Arduino dependencies (host-testable)
//
// The display is cut into two halves, like two tachometers:
//
//   digit:  1  2 | 3 ...... N/2-1 | N/2  N/2+1 | N/2+2 ...... N-2 | N-1  N
//           5h % | 5-hour bar  -> |    box     | <-  weekly bar   | wk %
//
//   Number digits: the percent, rounded down. 100 shows "FU",
//   below 10 shows one digit at the border ("7 " on the left, " 7" on the
//   right), and an unknown value shows "--".
//   Left bar  (digits 3 .. N/2-1):   5-hour percent. Lit from next to its
//                                     number; it grows away from the number.
//   Box       (digits N/2, N/2+1):   time left in the 5-hour window (see
//                                     "The box" below).
//   Right bar (digits N/2+2 .. N-2): weekly percent. Lit from next to its
//                                     number; it grows away from the number.
//
//   The firmware shows any percent. desk-agent sends the quota used, so the
//   gauges rise like a tachometer and FU means the limit is reached.
//
// Each digit has BAR_STEPS fill levels (one per segment), so a 9-digit bar
// has 126 steps. Fill order inside one digit, for a bar lit from the left:
// column by column, the upper segment before the lower one; the full-width
// top and bottom bars come before the last column:
//    1 f  upper-left vertical      8 j  upper-right diagonal
//    2 e  lower-left vertical      9 g2 right middle bar
//    3 h  upper-left diagonal     10 m  lower-right diagonal
//    4 g1 left middle bar         11 a  top bar
//    5 k  lower-left diagonal     12 d  bottom bar
//    6 i  upper center vertical   13 b  upper-right vertical
//    7 l  lower center vertical   14 c  lower-right vertical (all 14 lit)
// A bar lit from the right uses the mirror order: b c j g2 m i l h g1 k a d f e.
//
// Character codes (valid only while the bar is shown, see bar.h):
//   BAR_LEFT(1..13)  = 0xE1..0xED   partial digit, filled from the left
//   BAR_FULL         = 0xEF         all segments
//   BAR_RIGHT(1..13) = 0xF1..0xFD   partial digit, filled from the right
//   BAR_BOX_LEFT     = 0xEE         left digit of the box
//   BAR_BOX_RIGHT    = 0xFE         right digit of the box
//   ' '                             empty digit

#pragma once
#include <stdint.h>

#define BAR_STEPS      14
#define BAR_CODE_BASE  0xE0
#define BAR_CODES      32              // 0xE0 .. 0xFF
#define BAR_FULL       0xEF
#define BAR_LEFT(n)    (0xE0 + (n))
#define BAR_RIGHT(n)   (0xF0 + (n))
#define BAR_BOX_LEFT   0xEE
#define BAR_BOX_RIGHT  0xFE

static inline uint8_t barIsCode(uint8_t c) {
	return (c >= BAR_LEFT(1) && c <= BAR_LEFT(BAR_STEPS - 1)) || c == BAR_FULL ||
	       (c >= BAR_RIGHT(1) && c <= BAR_RIGHT(BAR_STEPS - 1)) ||
	       c == BAR_BOX_LEFT || c == BAR_BOX_RIGHT;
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
#define BAR_BOX_DIGITS    2          // one per half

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
	const int digits = half - BAR_NUMBER_DIGITS - BAR_BOX_DIGITS / 2;   // bar digits per half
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
	out[half - 1] = BAR_BOX_LEFT;
	out[half] = BAR_BOX_RIGHT;
	barNumber(num, weeklyPct, 0);
	out[n - 2] = (uint8_t) num[0];
	out[n - 1] = (uint8_t) num[1];
}

// ---- The box --------------------------------------------------------------
//
// The two middle digits make a box. Its 8 border segments are always lit:
// a d f e of the left digit and a d b c of the right digit. The 20 segments
// inside the box (8 diagonals and middle bars per digit, plus the 4 middle
// verticals b c of the left digit and f e of the right digit) show the time
// left in the 5-hour window:
//
//   [**]  window starts: all 20 inside segments lit
//   [  ]  last part of the window, or after it ended: only the border
//
// The window has BAR_BOX_STATES equal parts (21 parts of about 14.3 minutes).
// In part p (0 = first), 20 - p segments are lit.
//
// The segments go out from top to bottom, in 5 levels of 4 segments:
//   1  upper verticals     left i, left b, right f, right i
//   2  upper diagonals     left h, left j, right h, right j
//   3  middle bars         left g1, left g2, right g1, right g2
//   4  lower verticals     left l, left c, right e, right l
//   5  lower diagonals     left k, left m, right k, right m
// Inside each level the order is random, but the same for one window: a
// PCG32 generator, seeded with the window end time rounded to the minute,
// shuffles each level (Fisher-Yates), level 1 first. The next window gets a
// new order.
//
// Inside segment index (bit in a box set):
//   0..9    left digit:  g1 g2 h i j k l m b c
//   10..19  right digit: g1 g2 h i j k l m f e

#define BAR_BOX_INNER    20
#define BAR_BOX_STATES   (BAR_BOX_INNER + 1)
#define BAR_BOX_ALL      ((1UL << BAR_BOX_INNER) - 1)
#define BAR_WINDOW_S     18000            // 5 hours
#define BAR_EPOCH_VALID  1600000000.0     // a clock before Sep 2020 is not set
#define BAR_PCG_STREAM   14u

// Lit inside segments at <now> for a window that ends at <resetsAt>, both in
// Unix seconds. -1 when the time or the window end is not known.
static inline int barBoxLit(double now, double resetsAt) {
	if (!(now >= BAR_EPOCH_VALID) || !(resetsAt >= BAR_EPOCH_VALID)) return -1;
	const double left = resetsAt - now;
	if (left <= 0) return 0;
	if (left >= BAR_WINDOW_S) return BAR_BOX_INNER;
	const int part = (int) ((BAR_WINDOW_S - left) * BAR_BOX_STATES / BAR_WINDOW_S);
	const int lit = BAR_BOX_INNER - part;
	return lit < 0 ? 0 : lit > BAR_BOX_INNER ? BAR_BOX_INNER : lit;
}

// PCG32 (pcg-random.org, pcg32_srandom_r and pcg32_boundedrand_r).
typedef struct { uint64_t state, inc; } BarPcg;

static inline uint32_t barPcgNext(BarPcg *r) {
	const uint64_t old = r->state;
	r->state = old * 6364136223846793005ULL + r->inc;
	const uint32_t xs = (uint32_t) (((old >> 18u) ^ old) >> 27u);
	const uint32_t rot = (uint32_t) (old >> 59u);
	return (xs >> rot) | (xs << ((0u - rot) & 31u));
}

static inline void barPcgSeed(BarPcg *r, uint64_t seed, uint64_t stream) {
	r->state = 0;
	r->inc = (stream << 1u) | 1u;
	barPcgNext(r);
	r->state += seed;
	barPcgNext(r);
}

// Uniform in 0 .. bound-1, without modulo bias.
static inline uint32_t barPcgBounded(BarPcg *r, uint32_t bound) {
	const uint32_t threshold = (0u - bound) % bound;
	for (;;) {
		const uint32_t x = barPcgNext(r);
		if (x >= threshold) return x % bound;
	}
}

#define BAR_BOX_LEVELS     5
#define BAR_BOX_PER_LEVEL  4

// Inside segment indexes, by level, top to bottom (see the table above).
static const uint8_t BAR_BOX_LEVEL[BAR_BOX_LEVELS][BAR_BOX_PER_LEVEL] = {
	{ 3, 8, 18, 13 },    // upper verticals:  L i, L b, R f, R i
	{ 2, 4, 12, 14 },    // upper diagonals:  L h, L j, R h, R j
	{ 0, 1, 10, 11 },    // middle bars:      L g1, L g2, R g1, R g2
	{ 6, 9, 19, 16 },    // lower verticals:  L l, L c, R e, R l
	{ 5, 7, 15, 17 },    // lower diagonals:  L k, L m, R k, R m
};

// order[0] goes out first, order[19] last.
static inline void barBoxOrder(uint8_t *order, double resetsAt) {
	BarPcg r;
	barPcgSeed(&r, (uint64_t) ((resetsAt + 30) / 60), BAR_PCG_STREAM);
	for (int lv = 0; lv < BAR_BOX_LEVELS; lv++) {
		uint8_t *o = order + lv * BAR_BOX_PER_LEVEL;
		for (int i = 0; i < BAR_BOX_PER_LEVEL; i++) o[i] = BAR_BOX_LEVEL[lv][i];
		for (int i = BAR_BOX_PER_LEVEL - 1; i > 0; i--) {
			const int j = (int) barPcgBounded(&r, (uint32_t) i + 1);
			const uint8_t t = o[i];
			o[i] = o[j];
			o[j] = t;
		}
	}
}

// Set of lit inside segments (bit per index above), from a lit count.
static inline uint32_t barBoxSet(double resetsAt, int lit) {
	if (lit >= BAR_BOX_INNER) return BAR_BOX_ALL;
	if (lit <= 0) return 0;
	uint8_t order[BAR_BOX_INNER];
	barBoxOrder(order, resetsAt);
	uint32_t set = 0;
	for (int k = BAR_BOX_INNER - lit; k < BAR_BOX_INNER; k++) set |= 1UL << order[k];
	return set;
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
		s->f, s->e, s->h, s->g1, s->k, s->i, s->l, s->j, s->g2, s->m, s->a, s->d, s->b, s->c,
	};
	const uint32_t fromRight[BAR_STEPS] = {
		s->b, s->c, s->j, s->g2, s->m, s->i, s->l, s->h, s->g1, s->k, s->a, s->d, s->f, s->e,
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

// Masks of the two box digits for a set of lit inside segments.
static inline void barBoxMasks(const BarSegments *s, uint32_t set, uint32_t *left, uint32_t *right) {
	const uint32_t inL[10] = { s->g1, s->g2, s->h, s->i, s->j, s->k, s->l, s->m, s->b, s->c };
	const uint32_t inR[10] = { s->g1, s->g2, s->h, s->i, s->j, s->k, s->l, s->m, s->f, s->e };
	uint32_t l = s->a | s->d | s->f | s->e;
	uint32_t r = s->a | s->d | s->b | s->c;
	for (int i = 0; i < 10; i++) {
		if (set & (1UL << i)) l |= inL[i];
		if (set & (1UL << (i + 10))) r |= inR[i];
	}
	*left = l;
	*right = r;
}

// LED on-time for a mask: like asciiOnOff, about one unit per segment,
// capped at 8 (the value for '8') so full digits do not overrun the slot.
static inline uint8_t barOnTime(uint32_t mask) {
	uint8_t n = 0;
	for (; mask; mask &= mask - 1) n++;
	return n > 8 ? 8 : n;
}
