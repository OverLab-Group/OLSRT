/*
 * ol_globals.h - project-wide version macros and runtime metadata.
 *
 * This header is the single source of truth for the OLSRT version
 * number. ci/_common.py:read_version() parses the macros below, so
 * keep the format exact:
 *
 *     #define OL_VERSION_MAJOR  <int>
 *     #define OL_VERSION_MINOR  <int>
 *     #define OL_VERSION_PATCH  <int>
 *     #define OL_VERSION_TWEAK  <int>
 *
 * Bump PATCH for bug fixes, MINOR for new features, MAJOR for
 * breaking changes. TWEAK is reserved for hotfix rebuilds of the
 * same release and is normally 0.
 */
#ifndef OLSRT_OL_GLOBALS_H
#define OLSRT_OL_GLOBALS_H

#define OL_VERSION_MAJOR 1
#define OL_VERSION_MINOR 3
#define OL_VERSION_PATCH 5
#define OL_VERSION_TWEAK 0

/* Stringification helpers (double expansion so macros inside the
 * arguments are expanded before being stringified). */
#define OLSRT_STRINGIFY_(x) #x
#define OLSRT_STRINGIFY(x) OLSRT_STRINGIFY_(x)

#if OL_VERSION_TWEAK == 0
#define OL_VERSION_STRING                                                      \
    OLSRT_STRINGIFY(OL_VERSION_MAJOR)                                          \
    "." OLSRT_STRINGIFY(OL_VERSION_MINOR) "." OLSRT_STRINGIFY(OL_VERSION_PATCH)
#else
#define OL_VERSION_STRING                                                      \
    OLSRT_STRINGIFY(OL_VERSION_MAJOR)                                          \
    "." OLSRT_STRINGIFY(OL_VERSION_MINOR) "." OLSRT_STRINGIFY(                 \
        OL_VERSION_PATCH) "." OLSRT_STRINGIFY(OL_VERSION_TWEAK)
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Human-readable version, e.g. "1.3.5". */
static inline const char* ol_version_string(void) {
    return OL_VERSION_STRING;
}

/* Numeric version packed as
 *   (major << 24) | (minor << 16) | (patch << 8) | tweak.
 * Useful for compile-time / run-time version checks. */
static inline unsigned long ol_version_number(void) {
    return ((unsigned long)OL_VERSION_MAJOR << 24) |
           ((unsigned long)OL_VERSION_MINOR << 16) |
           ((unsigned long)OL_VERSION_PATCH << 8) |
           (unsigned long)OL_VERSION_TWEAK;
}

#ifdef __cplusplus
}
#endif

#endif /* OLSRT_OL_GLOBALS_H */
