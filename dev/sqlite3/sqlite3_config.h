#pragma once

/** @file
 *  Purpose: tell which optional SQLite features the SQLite in use provides.
 *
 *  Intention: the SQLite tier of the configuration gathered by `config.h`, read from `<sqlite3.h>`'s version and the
 *  `SQLITE_ENABLE_*` and `SQLITE_OMIT_*` macros a distribution defines; sqlite_orm's headers test
 *  `SQLITE_ORM_*_SUPPORTED` to offer the functions and tables of a feature.
 */

#include <sqlite3.h>

/*
 *  JSON functions are built into SQLite as of 3.38.0, unless it was built with `SQLITE_OMIT_JSON`.
 *  Before that they had to be requested with `SQLITE_ENABLE_JSON1`, which is a no-op since - which is
 *  why a distribution that has JSON need not define it. vcpkg, for one, reports the feature the modern
 *  way: its `sqlite3-vcpkg-config.h` leaves `SQLITE_OMIT_JSON` undefined and never mentions JSON1.
 *
 *  A distribution that omits JSON therefore has to say so in a header the consumer sees, as vcpkg does
 *  for the features it selects; otherwise sqlite_orm cannot tell and the functions fail to link.
 */
#if defined(SQLITE_ENABLE_JSON1) || (SQLITE_VERSION_NUMBER >= 3038000 && !defined(SQLITE_OMIT_JSON))
#define SQLITE_ORM_JSON_SUPPORTED
#endif

/*
 *  The extension loading API is compiled in unless SQLite was built with `SQLITE_OMIT_LOAD_EXTENSION`.
 *  Apple's system SQLite is such a build, and it also strips `sqlite3_load_extension` from its header
 *  without defining the omit macro, leaving nothing for the preprocessor to test for. Hence extension
 *  loading is off on Apple platforms by default; when building against an unrestricted SQLite there
 *  (e.g. from Homebrew or vcpkg), request it by defining `SQLITE_ORM_ENABLE_LOAD_EXTENSION`.
 */
#if !defined(SQLITE_OMIT_LOAD_EXTENSION) && (!defined(__APPLE__) || defined(SQLITE_ORM_ENABLE_LOAD_EXTENSION))
#define SQLITE_ORM_LOAD_EXTENSION_SUPPORTED
#endif

/*
 *  FTS5 is part of the amalgamation as of SQLite 3.9.0, compiled in by default by the amalgamation's configure script,
 *  but not by the source tree's; other builds request it with `SQLITE_ENABLE_FTS5` [https://sqlite.org/fts5.html].
 *  Since a distribution need not define the latter in a header the consumer sees, sqlite_orm assumes FTS5 as of 3.9.0.
 */
#if defined(SQLITE_ENABLE_FTS5) || SQLITE_VERSION_NUMBER >= 3009000
#define SQLITE_ORM_FTS5_SUPPORTED
#endif

/*
 *  The math functions are part of the amalgamation as of SQLite 3.35.0, compiled in by default by the configure script
 *  on unix and by `Makefile.msc` on Windows; other builds request them with `SQLITE_ENABLE_MATH_FUNCTIONS`
 *  [https://sqlite.org/compile.html]. As with FTS5, sqlite_orm assumes them as of 3.35.0.
 */
#if defined(SQLITE_ENABLE_MATH_FUNCTIONS) || SQLITE_VERSION_NUMBER >= 3035000
#define SQLITE_ORM_MATH_FUNCTIONS_SUPPORTED
#endif

/*
 *  The features below are compiled into SQLite only on request, so sqlite_orm offers them only if the requesting macro
 *  is visible to it, e.g. through vcpkg's `sqlite3-vcpkg-config.h`, or defined by the project.
 */
#ifdef SQLITE_ENABLE_DBSTAT_VTAB
#define SQLITE_ORM_DBSTAT_SUPPORTED
#endif

#ifdef SQLITE_ENABLE_RTREE
#define SQLITE_ORM_RTREE_SUPPORTED
#endif

#ifdef SQLITE_ENABLE_PERCENTILE
#define SQLITE_ORM_PERCENTILE_SUPPORTED
#endif

#ifdef SQLITE_ENABLE_OFFSET_SQL_FUNC
#define SQLITE_ORM_OFFSET_SQL_FUNC_SUPPORTED
#endif

#ifdef SQLITE_SOUNDEX
#define SQLITE_ORM_SOUNDEX_SUPPORTED
#endif

//  `sqlite3_normalized_sql()` exists as of SQLite 3.26.0
#if SQLITE_VERSION_NUMBER >= 3026000 && defined(SQLITE_ENABLE_NORMALIZE)
#define SQLITE_ORM_NORMALIZE_SUPPORTED
#endif

/*
 *  `sqlite3_serialize()` and `sqlite3_deserialize()` exist as of SQLite 3.23.0, compiled in on request with
 *  `SQLITE_ENABLE_DESERIALIZE` until 3.36.0 and by default since, unless SQLite was built with `SQLITE_OMIT_DESERIALIZE`.
 */
#if !defined(SQLITE_OMIT_DESERIALIZE) &&                                                                               \
    (SQLITE_VERSION_NUMBER >= 3036000 || (SQLITE_VERSION_NUMBER >= 3023000 && defined(SQLITE_ENABLE_DESERIALIZE)))
#define SQLITE_ORM_DESERIALIZE_SUPPORTED
#endif
