/* harf_tables.h - generated data, see tools/gen_corpus.py */

#ifndef HARF_TABLES_H
#define HARF_TABLES_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Joining types, in the order used by the generated table. */
enum {
    HARF_JT_D = 0, /* dual-joining: joins on both sides */
    HARF_JT_R = 1, /* right-joining: joins to the preceding letter only */
    HARF_JT_L = 2, /* left-joining: joins to the following letter only */
    HARF_JT_C = 3, /* join-causing: tatweel, ZWJ */
    HARF_JT_T = 4, /* transparent: diacritics */
    HARF_JT_U = 5  /* non-joining */
};

typedef struct {
    uint16_t cp;
    uint8_t joining;
    uint16_t iso; /* presentation form, isolated  */
    uint16_t fin; /* presentation form, final     */
    uint16_t ini; /* presentation form, initial   */
    uint16_t med; /* presentation form, medial    */
} harf_letter_t;

typedef struct {
    uint16_t first;
    uint16_t second;
    uint16_t iso;
    uint16_t fin;
} harf_ligature_t;

extern const harf_letter_t harf_letters[];
extern const size_t harf_letters_count;

extern const harf_ligature_t harf_ligatures[];
extern const size_t harf_ligatures_count;

/* Join-causing characters that have no presentation form of their own
 * (ZWJ and the other format characters with joining type C). */
extern const uint16_t harf_join_causing[];
extern const size_t harf_join_causing_count;

extern const uint16_t harf_transparent[];
extern const size_t harf_transparent_count;

#ifdef __cplusplus
}
#endif

#endif /* HARF_TABLES_H */
