// =====================================================================================================================
//  Binocular - Mark.h
//
//  The dmajorsound mark (the logo in the header) as coverage bitmaps: one hex digit per pixel, 0 = empty,
//  f = fully covered. Two sizes, 1x (24 x 16) and 2x (48 x 32); the editor picks the one that fits the window scale
//  and draws it in the theme's text color, so it follows dark and light mode.
// =====================================================================================================================

#pragma once

namespace bn {

// 1x: 24 x 16 pixels
inline const char* const kMark1[] = {
    "0000007fffffefffffefd820", "0000008ffff84ffffc1fffe3", "0000008ffff84ffffc0ffffd", "0000008ffff84ffffc0fffff",
    "0000008ffff84ffffc0fffff", "0000008ffff84ffffc0fffff", "0000008ffff84ffffc0fffff", "0000008ffff8299996089998",
    "0016928ffff8000000000000", "06eff48ffff8000000000000", "5ffff48ffff8000000000000", "bffff48ffff8000000000000",
    "bffff48ffff8000000000000", "9ffff48ffff8000000000000", "1cfff48ffff8000000000000", "006ceefffff7000000000000",
};
// 2x: 48 x 32 pixels
inline const char* const kMark2[] = {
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
