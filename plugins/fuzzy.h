#pragma once

/**
 * Fuzzy matching for the launcher (launcher.h), fzf's way with typos on
 * top. The query's characters are found in order in the text, gaps
 * allowed, scored like fzf: a point for each character, a bonus where one
 * starts a word (after a space, '-', '_', '.', '/', at a camelCase hump)
 * or follows the one before, a small penalty for each gap. Case is ignored.
 *
 * Unlike fzf, a few typos still match, of every kind:
 *
 * - a wrong character ("firwfox"),
 * - one too many ("fiirefox"),
 * - two swapped ("fierfox"),
 * - one left out ("frefox") is just a gap, as in fzf.
 *
 * The first three cost an error each, from a budget by the query's length
 * (:c:func:`awl_fuzzy_budget`), and a penalty in the score, so a match without
 * one ranks first. A slip costs half of that: a wrong key next to the right
 * one on the keyboard (:c:type:`awl_fuzzy_keys_t`), or an extra one next to
 * (or the same as) a key typed right before or after it ("asignal", "asgnal"
 * for "Signal"; such an extra one may come first, too, before the start of a
 * word, and needs no exact characters around it: it stands for nothing in
 * the text). A wrong or extra character only counts inside a run of
 * matched ones: right after the one before (a wrong first character at the
 * start of a word), and right before the next, unless it is the last, in
 * a stretch of the text with at least three characters matched exactly
 * (fewer only if the query has fewer); so errors can't glue unrelated parts
 * of a text together.
 *
 * The matcher's tables are the caller's (:c:type:`awl_fuzzy_tables_t`, too
 * large for a stack): one match at a time per tables.
 */

#include <stdint.h>

/** the matcher's limits */
enum awl_fuzzy_limits {
    /** characters of a query that count, the rest is left out */
    AWL_FUZZY_MAX_QUERY = 64,
    /** characters of a text that count, the rest is left out */
    AWL_FUZZY_MAX_TEXT = 256,
    /** errors a query may have at most, however long */
    AWL_FUZZY_MAX_ERRORS = 3,
    /** code points below this may have a key (:c:type:`awl_fuzzy_keys_t`):
     * Latin, Greek, Cyrillic */
    AWL_FUZZY_KEYS_CP = 0x500,
};

/** Where on the keyboard the key is that types a character, for telling a
 * slip from other errors: for each (folded) code point, the key's column in
 * quarter key widths + 1 (0: no key) and its row. Fill it with
 * :c:func:`awl_fuzzy_key`. */
typedef struct awl_fuzzy_keys_t {
    uint8_t col[AWL_FUZZY_KEYS_CP], row[AWL_FUZZY_KEYS_CP];
} awl_fuzzy_keys_t;

/** cp (folded) is typed on the key at x key widths from the left of row
 * (0 the digits); the first key given for a character wins */
void awl_fuzzy_key( awl_fuzzy_keys_t* k, uint32_t cp, float x, int row );

/** the matcher's tables: (half errors + 1) x query x text cells, per kind
 * of cell a score and how it came about; :c:func:`awl_fuzzy_match`'s
 * scratch, about 2.3 MB */
typedef struct awl_fuzzy_tables_t {
#define AWL_FUZZY_CELLS ((2 * AWL_FUZZY_MAX_ERRORS + 1) * AWL_FUZZY_MAX_QUERY * AWL_FUZZY_MAX_TEXT)
    int D[AWL_FUZZY_CELLS], L[AWL_FUZZY_CELLS], O[AWL_FUZZY_CELLS], G[AWL_FUZZY_CELLS];
    uint8_t BD[AWL_FUZZY_CELLS], BL[AWL_FUZZY_CELLS], BO[AWL_FUZZY_CELLS], BG[AWL_FUZZY_CELLS];
} awl_fuzzy_tables_t;

/** a query, folded for matching */
typedef struct awl_fuzzy_query_t {
    uint32_t cp[AWL_FUZZY_MAX_QUERY];
    int n;
    /** errors allowed (:c:func:`awl_fuzzy_budget`) */
    int budget;
    /** the keyboard, NULL: unknown, no error is a slip */
    const awl_fuzzy_keys_t* keys;
} awl_fuzzy_query_t;

/** the errors a query of n characters may have: none up to 2, one up to 4,
 * two up to 7, then :c:enumerator:`AWL_FUZZY_MAX_ERRORS` */
int awl_fuzzy_budget( int n );

/** Folds text (UTF-8) into q, its budget by its length, typed on keys
 * (NULL: unknown; it has to outlive q). */
void awl_fuzzy_query( awl_fuzzy_query_t* q, const char* text, const awl_fuzzy_keys_t* keys );

/** Matches q against text (UTF-8), in tb's tables (whatever they hold). Returns 0 if it doesn't match, else 1
 * with its score in ``*score`` (higher is better; the errors' penalty already
 * in it) and the errors in ``*errors``, in half errors (either may be
 * NULL). An empty query
 * matches everything with score 0. pos (NULL: not wanted) gets, for each
 * of q's characters, the byte offset in text of the character it matched,
 * -1 for one that is an error (wrong or extra); a swapped pair matched
 * both. */
int awl_fuzzy_match( awl_fuzzy_tables_t* tb, const awl_fuzzy_query_t* q, const char* text, int* score, int* errors,
                     int* pos );
