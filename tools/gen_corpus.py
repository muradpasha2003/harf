#!/usr/bin/env python3
"""Generate the shaping tables and the test corpus from Unicode data.

Inputs (not committed, download from unicode.org, see UCD_VERSION below):
  UnicodeData.txt          https://www.unicode.org/Public/UCD/latest/ucd/UnicodeData.txt
  DerivedJoiningType.txt   https://www.unicode.org/Public/UCD/latest/ucd/extracted/DerivedJoiningType.txt

Outputs:
  src/harf_tables.c            letter table, ligature table, transparent set
  tests/corpus/shaping.tsv     input hex -> expected hex, one case per line

The expected values are produced by the reference shaper in this file, which
implements the cursive joining rules from the Unicode Standard (section 9.2)
using only the joining types in ArabicShaping.txt and the presentation-form
decompositions in UnicodeData.txt. No third-party library is involved.
"""

import sys
import unicodedata

UCD_VERSION = "18.0.0"

FORMS = ("isolated", "final", "initial", "medial")


# Code point ranges of the Arabic script. The shaper is for Arabic-script
# text, so other joining scripts (Syriac, Mongolian, Adlam, ...) are excluded
# to keep the table small.
ARABIC_RANGES = (
    (0x0600, 0x06FF),
    (0x0750, 0x077F),
    (0x08A0, 0x08FF),
    (0xFB50, 0xFDFF),
    (0xFE70, 0xFEFF),
)


def in_arabic_ranges(cp):
    for start, end in ARABIC_RANGES:
        if start <= cp <= end:
            return True
    return False


def parse_joining_types(path):
    """code point -> joining type (D, R, L, C, T), Arabic script only.

    DerivedJoiningType.txt is the file that carries the transparent marks;
    ArabicShaping.txt only lists the non-default ones.

    Join-causing characters outside the Arabic ranges are collected too: ZWJ
    is script-neutral and appears in ordinary Arabic text, and a shaper that
    ignores it breaks every ZWJ sequence a font or a caller relies on.
    """
    joining = {}
    join_causing = set()
    with open(path, encoding="utf-8") as handle:
        for line in handle:
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            fields = [f.strip() for f in line.split(";")]
            if len(fields) < 2:
                continue
            span = fields[0]
            jt = fields[1]
            if jt not in ("D", "R", "L", "C", "T"):
                continue
            if ".." in span:
                first, last = span.split("..")
                first = int(first, 16)
                last = int(last, 16)
            else:
                first = last = int(span, 16)
            for cp in range(first, last + 1):
                if jt == "C":
                    join_causing.add(cp)
                if in_arabic_ranges(cp):
                    joining[cp] = jt
    return joining, join_causing


def parse_presentation_forms(path):
    """base letter -> {form: presentation code point} and ligature list."""
    forms = {}
    ligatures = []
    with open(path, encoding="utf-8") as handle:
        for line in handle:
            fields = line.split(";")
            if len(fields) < 6:
                continue
            try:
                cp = int(fields[0], 16)
            except ValueError:
                continue
            decomposition = fields[5]
            if not decomposition.startswith("<"):
                continue
            tag, _, rest = decomposition.partition(">")
            tag = tag[1:]
            if tag not in FORMS:
                continue
            parts = rest.split()
            if len(parts) == 1:
                base = int(parts[0], 16)
                forms.setdefault(base, {})[tag] = cp
            elif len(parts) == 2:
                ligatures.append((int(parts[0], 16), int(parts[1], 16), tag, cp))
    return forms, ligatures


def build_letters(joining, forms):
    letters = []
    candidates = set(joining) | {cp for cp in forms if in_arabic_ranges(cp)}
    for cp in sorted(candidates):
        jt = joining.get(cp, "U")
        if jt == "T":
            continue
        if jt == "U" and not forms.get(cp):
            # Non-joining and no presentation form: nothing to shape, and it
            # does not belong in the letter table.
            continue
        entry = forms.get(cp, {})
        letters.append(
            {
                "cp": cp,
                "jt": jt,
                "forms": [entry.get(f, 0) for f in FORMS],
            }
        )
    return letters


def joining_type(joining, cp):
    return joining.get(cp, "U")


def joining_type_with_causing(joining, join_causing, cp):
    if cp in join_causing:
        return "C"
    return joining.get(cp, "U")


def is_transparent(joining, cp):
    return joining_type(joining, cp) == "T"


def joins_forward(jt):
    """Can this character connect to the letter that follows it."""
    return jt in ("D", "L", "C")


def joins_backward(jt):
    """Can this character connect to the letter that precedes it."""
    return jt in ("D", "R", "C")


def reference_shape(text, joining, forms, ligature_map, join_causing=frozenset()):
    """Shape Arabic text into presentation forms.

    Returns a list of code points. Non-Arabic characters pass through.
    """
    cps = [ord(ch) for ch in text]
    count = len(cps)

    def prev_significant(index):
        j = index - 1
        while j >= 0 and is_transparent(joining, cps[j]):
            j -= 1
        return j

    def next_significant(index):
        j = index + 1
        while j < count and is_transparent(joining, cps[j]):
            j += 1
        return j

    def jt_of(cp):
        return joining_type_with_causing(joining, join_causing, cp)

    out = []
    i = 0
    while i < count:
        cp = cps[i]
        jt = jt_of(cp)

        if jt == "T" or cp not in forms:
            # Not a shaped letter: pass through. Join-causing characters keep
            # their own code point (tatweel, ZWJ).
            out.append(cp)
            i += 1
            continue

        prev_index = prev_significant(i)
        next_index = next_significant(i)
        prev_can_join = prev_index >= 0 and joins_forward(jt_of(cps[prev_index]))
        next_can_join = next_index < count and joins_backward(jt_of(cps[next_index]))

        # Lam followed by an alef variant becomes one ligature glyph.
        if cp == 0x0644 and next_index < count:
            alef = cps[next_index]
            if (0x0644, alef) in ligature_map:
                isolated_cp, final_cp = ligature_map[(0x0644, alef)]
                out.append(final_cp if prev_can_join else isolated_cp)
                # Marks between the two letters stay, after the ligature.
                out.extend(cps[i + 1 : next_index])
                i = next_index + 1
                continue

        entry = forms[cp]
        if jt == "D":
            if prev_can_join and next_can_join:
                form = entry.get("medial", entry.get("final", cp))
            elif next_can_join:
                form = entry.get("initial", cp)
            elif prev_can_join:
                form = entry.get("final", cp)
            else:
                form = entry.get("isolated", cp)
        elif jt == "R":
            form = entry.get("final", cp) if prev_can_join else entry.get("isolated", cp)
        elif jt == "L":
            form = entry.get("initial", cp) if next_can_join else entry.get("isolated", cp)
        else:
            # Non-joining, but some of them (hamza) have an isolated form.
            form = entry.get("isolated", cp)
        out.append(form)
        i += 1

    return out


def hexseq(cps):
    return " ".join("%04X" % cp for cp in cps)


def main():
    unicode_data = sys.argv[1] if len(sys.argv) > 1 else "/tmp/UnicodeData.txt"
    joining_types = (
        sys.argv[2] if len(sys.argv) > 2 else "/tmp/DerivedJoiningType.txt"
    )
    out_tables = sys.argv[3] if len(sys.argv) > 3 else "src/harf_tables.c"
    out_corpus = sys.argv[4] if len(sys.argv) > 4 else "tests/corpus/shaping.tsv"

    joining, join_causing = parse_joining_types(joining_types)
    forms, ligatures = parse_presentation_forms(unicode_data)

    # The shaper only applies the required Arabic ligatures: lam followed by
    # one of the four alef variants. Everything else in the presentation forms
    # block (lam-meem, yeh-hamza forms, and the rest) is optional typography
    # that a display engine should not apply on its own.
    required_ligature_seconds = {0x0622, 0x0623, 0x0625, 0x0627}
    ligature_map = {}
    for first, second, tag, cp in ligatures:
        if first != 0x0644 or second not in required_ligature_seconds:
            continue
        slot = ligature_map.setdefault((first, second), [0, 0])
        if tag == "isolated":
            slot[0] = cp
        elif tag == "final":
            slot[1] = cp
    ligature_map = {k: tuple(v) for k, v in ligature_map.items() if v[0] and v[1]}

    letters = build_letters(joining, forms)
    transparent = sorted(cp for cp, jt in joining.items() if jt == "T")

    # ---- corpus ----
    cases = []

    # Single letters, isolated.
    for cp in (0x0628, 0x062A, 0x062C, 0x062F, 0x0631, 0x0633, 0x0639, 0x0645, 0x0647, 0x064A):
        cases.append([cp])

    # Two-letter words: dual-joining followed by dual-joining.
    cases.append([0x0628, 0x0628])          # beh beh
    cases.append([0x0628, 0x0631])          # beh reh  (reh is right-joining)
    cases.append([0x0631, 0x0628])          # reh beh  (no join across)
    cases.append([0x0628, 0x0645])          # beh meem
    cases.append([0x0633, 0x0644, 0x0627])  # seen lam alef -> ligature, final form
    cases.append([0x0644, 0x0627])          # lam alef isolated ligature
    cases.append([0x0628, 0x0644, 0x0627])  # beh + lam alef ligature (final)

    # Diacritics are transparent for joining but stay in the output.
    cases.append([0x0628, 0x064E, 0x0631])  # beh fatha reh
    cases.append([0x0645, 0x064F, 0x062D, 0x064E, 0x0645, 0x0651, 0x064E, 0x062F])
    cases.append([0x0643, 0x0650, 0x062A, 0x064E, 0x0627, 0x0628])

    # Words that exercise every form.
    for word in ("بيت", "كتاب", "مدرسة", "سلام", "عربي", "الله", "محمد", "قلم", "شمس", "نور"):
        cases.append([ord(ch) for ch in word])

    # Letters outside the core Arabic block that the table still maps, so a
    # regression in any of them shows up here: heh with yeh above (right-
    # joining, Persian), heh goal (dual-joining, Urdu) and yeh barree (right-
    # joining, Urdu).
    cases.append([0x06C0])                  # heh with yeh above, isolated
    cases.append([0x0628, 0x06C0])          # beh joins it, final form
    cases.append([0x06C0, 0x0628])          # right-joining: no join forward
    cases.append([0x06C1])                  # heh goal, isolated
    cases.append([0x0628, 0x06C1])          # beh + heh goal, final
    cases.append([0x06C1, 0x0628])          # dual-joining: initial form
    cases.append([0x0628, 0x06C1, 0x0628])  # and the medial form
    cases.append([0x06D2])                  # yeh barree, isolated
    cases.append([0x0628, 0x06D2])          # beh + yeh barree, final
    cases.append([0x06D2, 0x0628])          # right-joining: no join forward

    # Tatweel is join-causing and keeps its own code point.
    cases.append([0x0628, 0x0640, 0x0628])

    # ZWJ is join-causing and stays in the output; ZWNJ breaks the join.
    cases.append([0x0628, 0x200D, 0x0628])
    cases.append([0x0628, 0x200D])
    cases.append([0x0628, 0x200C, 0x0628])
    cases.append([0x0644, 0x200C, 0x0627])

    # Non-joining letters that still have an isolated presentation form.
    cases.append([0x0621])
    cases.append([0x0628, 0x0621])

    # Marks between a lam and an alef stay in the output, after the ligature.
    cases.append([0x0644, 0x064E, 0x0627])
    cases.append([0x0628, 0x0644, 0x0650, 0x0627])

    # Mixed script: Latin and digits pass through untouched.
    cases.append([0x0645, 0x0631, 0x062D, 0x0628, 0x0627, 0x0020] + [ord(c) for c in "ESP32"])

    # A full phrase.
    cases.append([ord(ch) for ch in "لوحة ESP32 جاهزة"])

    with open(out_corpus, "w", encoding="utf-8") as handle:
        handle.write("# harf shaping corpus\n")
        handle.write("# generated by tools/gen_corpus.py from Unicode %s\n" % UCD_VERSION)
        handle.write("# input codepoints (hex) <TAB> expected codepoints (hex)\n")
        for case in cases:
            text = "".join(chr(cp) for cp in case)
            expected = reference_shape(
                text, joining, forms, ligature_map, join_causing
            )
            handle.write("%s\t%s\n" % (hexseq(case), hexseq(expected)))

    # ---- C tables ----
    with open(out_tables, "w", encoding="utf-8") as handle:
        handle.write("/* Generated by tools/gen_corpus.py from Unicode %s.\n" % UCD_VERSION)
        handle.write(" * Sources: DerivedJoiningType.txt (joining types) and UnicodeData.txt\n")
        handle.write(" * (presentation-form decompositions). Do not edit by hand. */\n\n")
        handle.write('#include "harf_tables.h"\n\n')

        handle.write("const harf_letter_t harf_letters[] = {\n")
        for entry in letters:
            jt = entry["jt"]
            iso, fin, ini, med = entry["forms"]
            handle.write(
                "    {0x%04X, HARF_JT_%s, 0x%04X, 0x%04X, 0x%04X, 0x%04X},\n"
                % (entry["cp"], jt, iso, fin, ini, med)
            )
        handle.write("};\n\n")
        handle.write("const size_t harf_letters_count = %d;\n\n" % len(letters))

        handle.write("const harf_ligature_t harf_ligatures[] = {\n")
        for (first, second), (iso, fin) in sorted(ligature_map.items()):
            handle.write(
                "    {0x%04X, 0x%04X, 0x%04X, 0x%04X},\n" % (first, second, iso, fin)
            )
        handle.write("};\n\n")
        handle.write("const size_t harf_ligatures_count = %d;\n\n" % len(ligature_map))

        handle.write("const uint16_t harf_join_causing[] = {\n")
        causing = sorted(cp for cp in join_causing if cp <= 0xFFFF)
        for start in range(0, len(causing), 8):
            chunk = causing[start : start + 8]
            handle.write("    " + ", ".join("0x%04X" % cp for cp in chunk) + ",\n")
        handle.write("};\n\n")
        handle.write("const size_t harf_join_causing_count = %d;\n\n" % len(causing))

        handle.write("const uint16_t harf_transparent[] = {\n")
        for start in range(0, len(transparent), 8):
            chunk = transparent[start : start + 8]
            handle.write("    " + ", ".join("0x%04X" % cp for cp in chunk) + ",\n")
        handle.write("};\n\n")
        handle.write("const size_t harf_transparent_count = %d;\n" % len(transparent))

    print("wrote %s (%d letters, %d ligatures, %d transparent, %d join-causing)"
          % (out_tables, len(letters), len(ligature_map), len(transparent),
             len(join_causing)))
    print("wrote %s (%d cases)" % (out_corpus, len(cases)))


if __name__ == "__main__":
    main()
