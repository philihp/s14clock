// bar.h - quota bar glyphs for the scan() ISR
//
// While _bar_active is set, scan() draws codes 0xE1..0xFD from the tables
// here, not from the font. When it is clear, those codes are Aurebesh again.
// The tables are made once per font table by barSetup(), from glyphs that
// the font already has, so the bar works on every hardware revision and
// in rotated mode.

#pragma once
#include "bar_math.h"

#define BAR_FONTS 4

static volatile uint8_t _bar_active = 0;
static const uint32_t *_bar_font[BAR_FONTS];
static uint32_t _bar_mask[BAR_FONTS][BAR_CODES];   // index: code - BAR_CODE_BASE
static uint8_t  _bar_on[BAR_FONTS][BAR_CODES];

void barSetup(const uint32_t *a, const uint32_t *b, const uint32_t *ac, const uint32_t *bc) {
	const uint32_t *fonts[BAR_FONTS] = { a, b, ac, bc };
	for (int f = 0; f < BAR_FONTS; f++) {
		_bar_font[f] = fonts[f];
		BarSegments s = barSegmentsFromFont(fonts[f]);
		for (int i = 0; i < BAR_CODES; i++) {
			uint32_t m = barMaskFor(&s, BAR_CODE_BASE + i);
			_bar_mask[f][i] = m;
			_bar_on[f][i] = barOnTime(m);
		}
	}
}

// Called from scan(). Returns 1 and sets *mask, *on for a bar code.
static inline uint8_t barLookup(const uint32_t *font, uint8_t ch, uint32_t *mask, uint8_t *on) {
	if (!_bar_active || !barIsCode(ch)) return 0;
	for (int f = 0; f < BAR_FONTS; f++) {
		if (_bar_font[f] == font) {
			*mask = _bar_mask[f][ch - BAR_CODE_BASE];
			*on = _bar_on[f][ch - BAR_CODE_BASE];
			return 1;
		}
	}
	return 0;
}
