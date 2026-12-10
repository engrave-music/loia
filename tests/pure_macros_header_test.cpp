// Verifies that include/loia/macros/{assert,try,test}.h are pure-preprocessor companion headers:
// zero #include directives and zero C++ declarations (in particular, `namespace loia` is NOT declared).
#include <loia/macros/assert.h>
#include <loia/macros/test.h>
#include <loia/macros/try.h>

#if !defined(LOIA_ASSERT) || !defined(LOIA_DEBUG_ASSERT)
#error "macros/assert.h did not define LOIA_ASSERT / LOIA_DEBUG_ASSERT"
#endif

#if !defined(LOIA_TRY) || !defined(LOIA_TRY_VOID) || !defined(LOIA_TRY_ASSIGN) || !defined(LOIA_TRY_LET) || !defined(LOIA_TRY_BORROW) || \
    !defined(LOIA_CONSTEVAL_FAIL) || !defined(LOIA_COLD_ERROR) || !defined(LOIA_PRESERVE_MOST)
#error "macros/try.h did not define expected LOIA_TRY* / annotation macros"
#endif

#if !defined(LOIA_TEST) || !defined(LOIA_CHECK) || !defined(LOIA_REQUIRE) || !defined(TEST) || !defined(CHECK)
#error "macros/test.h did not define expected LOIA_TEST* / short macros"
#endif

// If any macros/*.h header had #included a loia header or declared `namespace loia`,
// declaring a plain variable named `loia` at global scope would fail to compile.
int loia = 0;

int main() { return loia; }
