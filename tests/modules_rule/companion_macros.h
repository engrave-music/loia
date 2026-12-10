#pragma once

// Pure-macro companion header (zero #includes).
#define MODRULE_APPLY_PAIR(fn, x) ((fn) (x) + (fn) ((x) + 1))
