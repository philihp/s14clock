// Host test for s14clock_firmware/bar_math.h
// Build and run from the repo root:
//   cc -std=c99 -Wall -o /tmp/bar_test test/bar_math_test.c && /tmp/bar_test
//
// Layout notation, one character per digit:
//   .    empty         #    full (14 segments)
//   1-4  filled from the left, that many steps
//   a-d  filled from the right, 1-4 steps
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../s14clock_firmware/map.h"
#include "../s14clock_firmware/bar_math.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int popcount(uint32_t m) { int n = 0; for (; m; m &= m - 1) n++; return n; }

static char sym(uint8_t c) {
	if (c == ' ') return '.';
	if (c == BAR_FULL) return '#';
	if (c >= BAR_LEFT(1) && c <= BAR_LEFT(4)) return (char) ('1' + c - BAR_LEFT(1));
	if (c >= BAR_RIGHT(1) && c <= BAR_RIGHT(4)) return (char) ('a' + c - BAR_RIGHT(1));
	return '?';
}

static void layout(int n, float five, float week, const char *expect) {
	uint8_t out[24];
	char got[25];
	barLayout(out, n, five, week);
	for (int i = 0; i < n; i++) got[i] = sym(out[i]);
	got[n] = 0;
	CHECK(!strcmp(got, expect), "n=%d 5h=%.4f wk=%.4f\n  want %s\n  got  %s", n, five, week, expect, got);
}

static void groups(const char *name, const uint32_t *f) {
	BarGroups g = barGroupsFromFont(f);
	uint32_t parts[] = { g.ef, g.hk, g.g1, g.il, g.jm, g.g2, g.bc, g.a, g.d };
	int sizes[]      = { 2,    2,    1,    2,    2,    1,    2,    1,   1 };
	uint32_t seen = 0;
	for (int i = 0; i < 9; i++) {
		CHECK(popcount(parts[i]) == sizes[i], "%s: group %d has %d segments", name, i, popcount(parts[i]));
		CHECK(!(seen & parts[i]), "%s: group %d overlaps another", name, i);
		seen |= parts[i];
	}
	CHECK(popcount(barMaskFor(&g, BAR_FULL)) == 14, "%s: full digit is not 14 segments", name);
	int prev = 0;
	for (int s = 1; s <= 4; s++) {
		int l = popcount(barMaskFor(&g, BAR_LEFT(s)));
		int r = popcount(barMaskFor(&g, BAR_RIGHT(s)));
		CHECK(l > prev, "%s: left step %d does not add segments", name, s);
		CHECK(l == r, "%s: step %d left %d != right %d", name, s, l, r);
		prev = l;
	}
	// The first step from the left and from the right must not share segments.
	CHECK(!(barMaskFor(&g, BAR_LEFT(1)) & barMaskFor(&g, BAR_RIGHT(1))), "%s: left/right step 1 overlap", name);
	CHECK(barMaskFor(&g, 'A') == 0, "%s: a non-bar code gives a mask", name);
}

int main(void) {
	// The two examples from the request: 2/12 of the 5-hour quota, 50% weekly.
	layout(24, 100.0f * 2 / 12, 50.0f, "##................######");

	layout(24, 100.0f, 100.0f, "########################");
	layout(24, 0.0f, 0.0f,     "........................");
	layout(24, -1.0f, -1.0f,   "........................");   // unknown: blank half
	layout(24, 150.0f, -5.0f,  "############............");   // clamped

	// One step is 1/60 of a half (1.667 %).
	layout(24, 100.0f / 60, 0.0f,    "1.......................");
	layout(24, 100.0f * 13 / 60, 0, "##3.....................");
	layout(24, 0.0f, 5.0f,           ".......................c");
	layout(24, 0.0f, 100.0f * 9 / 60, "......................d#");
	layout(24, 99.0f, 99.0f,         "###########4d###########");

	// 12-digit hardware: 6 digits per half.
	layout(12, 50.0f, 50.0f, "###......###");

	CHECK(!barIsCode('A') && barIsCode(BAR_FULL) && barIsCode(BAR_RIGHT(4)) && !barIsCode(0xF6), "barIsCode");

	groups("asciiA_v2", asciiA_v2);
	groups("asciiB_v2", asciiB_v2);
	groups("asciiA_v2l", asciiA_v2l);
	groups("asciiB_v2l", asciiB_v2l);
	groups("asciiA_v3", asciiA_v3);
	groups("asciiB_v3", asciiB_v3);
	groups("asciiA_v3_c", asciiA_v3_c);
	groups("asciiB_v3_c", asciiB_v3_c);

	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails ? 1 : 0;
}
