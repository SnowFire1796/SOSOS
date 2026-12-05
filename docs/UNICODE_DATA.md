# Unicode data and text conformance

SOSOS vendors generated bidirectional-property data from Unicode 17.0.0:

- `DerivedBidiClass.txt`: complete Bidi_Class ranges, including the normative `@missing` defaults and explicit assignments.
- `BidiBrackets.txt`: paired-bracket mappings and Open/Close types.
- `BidiMirroring.txt`: character-based mirroring mappings.

The generated C++ tables are in `user/include/sosos/unicode_bidi_data.hpp`. They are sorted for bounded binary-search lookup and do not require runtime allocation or filesystem access.

## Sources

- https://www.unicode.org/Public/17.0.0/ucd/extracted/DerivedBidiClass.txt
- https://www.unicode.org/Public/17.0.0/ucd/BidiBrackets.txt
- https://www.unicode.org/Public/17.0.0/ucd/BidiMirroring.txt
- Unicode Standard Annex #9: https://www.unicode.org/reports/tr9/

The files were retrieved from the Unicode Consortium's official Unicode 17.0.0 data mirror in unicode-org/unicodetools. The generated tables are derived from those normative/informative UCD inputs; they are not a substitute for the original source files.

## License

Unicode data files are distributed under the Unicode License v3:
https://www.unicode.org/license.txt

Unicode and the Unicode Logo are registered trademarks of Unicode, Inc.

## Implementation boundary

The text pipeline now uses the full Unicode 17.0.0 Bidi_Class property data, full paired-bracket data for N0, and the complete Bidi_Mirroring_Glyph mapping table. Lookup is allocation-free and bounded.

This does **not** by itself certify full UAX #9 conformance. The implementation still needs complete isolating-run-sequence handling, the remaining algorithmic edge cases and rule interactions, official `BidiTest.txt` / `BidiCharacterTest.txt` conformance runs, and paragraph-level line reordering. Rendering still uses a limited Arabic presentation-form shaper rather than a full OpenType GSUB/GPOS engine.
