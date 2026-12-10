// transitions.h - transition names for MQTT, without Arduino dependencies (host-testable)
//
// The numbers are the DISP_* transition values in s14clock_firmware.ino:
//   0 none, 1 shutter, 2 shift, 3 drip, 4 flip, 5 flash, 6 spin

#pragma once
#include <string.h>
#include <ctype.h>

#define TRANSITION_COUNT 7

static const char *const TRANSITION_NAMES[TRANSITION_COUNT] = {
	"none", "shutter", "shift", "drip", "flip", "flash", "spin",
};

// Name (any case) or number "0".."6" -> 0..6. Anything else -> -1.
static inline int transitionFromName(const char *s) {
	if (!s || !*s) return -1;
	if (s[0] >= '0' && s[0] <= '9' && s[1] == 0) return s[0] - '0' < TRANSITION_COUNT ? s[0] - '0' : -1;
	char lower[12];
	size_t n = 0;
	for (; s[n] && n < sizeof(lower) - 1; n++) lower[n] = (char) tolower((unsigned char) s[n]);
	if (s[n]) return -1;                     // too long to be a name
	lower[n] = 0;
	for (int i = 0; i < TRANSITION_COUNT; i++)
		if (!strcmp(lower, TRANSITION_NAMES[i])) return i;
	return -1;
}
