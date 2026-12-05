# Unicode data and text conformance

SOSOS vendors generated bidirectional-property data from Unicode 17.0.0:

- `DerivedBidiClass.txt`: complete Bidi_Class ranges, including the normative `@missing` defaults and explicit assignments.
- `BidiBrackets.txt`: paired-bracket mappings and Open/Close types.
- `BidiMirroring.txt`: character-based mirroring mappings.
- `GraphemeBreakProperty.txt`: extended grapheme-cluster break properties.
- `DerivedCoreProperties.txt` (`InCB`): Indic conjunct-break properties for GB9c, plus `Default_Ignorable_Code_Point` ranges used to suppress non-rendering controls and selectors.
- `emoji-data.txt` (`Extended_Pictographic`): extended pictographic ranges for GB11.

The generated C++ tables are in `user/include/sosos/unicode_bidi_data.hpp` and `user/include/sosos/unicode_grapheme_data.hpp`. They are sorted for bounded binary-search lookup and do not require runtime allocation or filesystem access. The official Unicode 17.0.0 `GraphemeBreakTest.txt` vectors are vendored as compact C++ test data in `tests/unicode_grapheme_conformance.hpp` (766 cases, 1,990 code points).

## Sources

- https://www.unicode.org/Public/17.0.0/ucd/extracted/DerivedBidiClass.txt
- https://www.unicode.org/Public/17.0.0/ucd/BidiBrackets.txt
- https://www.unicode.org/Public/17.0.0/ucd/BidiMirroring.txt
- https://www.unicode.org/Public/17.0.0/ucd/auxiliary/GraphemeBreakProperty.txt
- https://www.unicode.org/Public/17.0.0/ucd/DerivedCoreProperties.txt
- https://www.unicode.org/Public/17.0.0/ucd/emoji/emoji-data.txt
- Unicode Standard Annex #29: https://www.unicode.org/reports/tr29/
- Unicode Standard Annex #9: https://www.unicode.org/reports/tr9/

The files were retrieved from the Unicode Consortium's official Unicode 17.0.0 data mirror in unicode-org/unicodetools. The generated tables are derived from those normative/informative UCD inputs; they are not a substitute for the original source files.

## License

Unicode data files are distributed under the Unicode License v3:
https://www.unicode.org/license.txt

Unicode and the Unicode Logo are registered trademarks of Unicode, Inc.

## Implementation boundary

The text pipeline now uses the full Unicode 17.0.0 Bidi_Class property data, full paired-bracket data for N0, and the complete Bidi_Mirroring_Glyph mapping table. Lookup is allocation-free and bounded. Visual reordering preserves extended grapheme clusters using Unicode 17 Grapheme_Cluster_Break, Indic_Conjunct_Break (GB9c), and Extended_Pictographic (GB11) properties; the implemented boundary rules cover GB3–GB13 and GB999.

This does **not** by itself certify full UAX #9 conformance. The grapheme-boundary engine is exercised against all 766 official Unicode 17.0.0 GraphemeBreakTest vectors; passing CI is required before this is treated as validated. Additional edge-case review is still needed before claiming complete UAX #29 conformance. The implementation still needs complete isolating-run-sequence handling, the remaining algorithmic edge cases and rule interactions, official `BidiTest.txt` / `BidiCharacterTest.txt` conformance runs, and paragraph-level line reordering. Rendering still uses a limited Arabic presentation-form shaper rather than a full OpenType GSUB/GPOS engine.
