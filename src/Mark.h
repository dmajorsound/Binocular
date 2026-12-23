// =====================================================================================================================
//  Binocular - Mark.h
//
//  The dmajorsound mark (the logo in the footer) as a coverage bitmap: one hex digit per pixel, 0 = empty, f = fully
//  covered. The editor scales it to the window and draws it in the theme's text color, so it follows dark and light
//  mode.
// =====================================================================================================================

#pragma once

namespace bn {

inline constexpr int kMarkWidth = 48, kMarkHeight = 32;
inline const char* const kMark[] = {
    "0000000000000bfffffffffffffffffffffffffec9500000", "0000000000000ffffffffffecfffffffffffcefffffe7000",
    "0000000000000ffffffffff309fffffffffa02fffffffc10", "0000000000000ffffffffff207fffffffff900ffffffffc0",
    "0000000000000ffffffffff207fffffffff900fffffffff7", "0000000000000ffffffffff207fffffffff900fffffffffd",
    "0000000000000ffffffffff207fffffffff900ffffffffff", "0000000000000ffffffffff207fffffffff900ffffffffff",
    "0000000000000ffffffffff207fffffffff900ffffffffff", "0000000000000ffffffffff207fffffffff900ffffffffff",
    "0000000000000ffffffffff207fffffffff900ffffffffff", "0000000000000ffffffffff207fffffffff900ffffffffff",
    "0000000000000ffffffffff207fffffffff900ffffffffff", "0000000000000ffffffffff207fffffffff900ffffffffff",
    "0000000000000ffffffffff206fffffffff800cffffffffe", "0000000000000ffffffffff2002333333330001333333331",
    "0000000013000ffffffffff2000000000000000000000000", "000004adff800ffffffffff2000000000000000000000000",
    "0003cfffff900ffffffffff2000000000000000000000000", "005effffff900ffffffffff2000000000000000000000000",
    "04ffffffff900ffffffffff2000000000000000000000000", "0dffffffff900ffffffffff2000000000000000000000000",
    "4fffffffff900ffffffffff2000000000000000000000000", "6fffffffff900ffffffffff2000000000000000000000000",
    "6fffffffff900ffffffffff2000000000000000000000000", "6fffffffff900ffffffffff2000000000000000000000000",
    "4fffffffff900ffffffffff2000000000000000000000000", "0cffffffff900ffffffffff2000000000000000000000000",
    "03efffffff900ffffffffff2000000000000000000000000", "004effffffb02ffffffffff2000000000000000000000000",
    "00019efffffdeffffffffff2000000000000000000000000", "0000016aceffffffffffffc0000000000000000000000000",
};
}  // namespace bn
