# The dialog detector: what it does, what was tested, what is still open

*Written 2026-12-16, with the first test bench (`tests/dialogcheck.cpp`), on Bernd's wish to validate the detector.*

## What it does

Binocular's "Dialog" reading is the loudness of the parts it hears as dialog (Netflix measures dialog-gated, with
Dolby Dialogue Intelligence). Every 100 ms slot is dialog when all of these hold (`Analyzer::detectSpeech`):

- **voiced**: a pitch between 70 and 400 Hz (autocorrelation above 0.5) in at least 3 of the last 10 slots
- **gliding**: the pitch moves from slot to slot by at least 1 % on average (intonation)
- **speech band**: on average at least 40 % of the energy between 250 Hz and 3.5 kHz
- **syllables**: the 25 ms levels of the last second move by at least 4.5 dB (standard deviation)

A decision holds for half a second. In 5.1 and 7.1 the detector listens to C + 0.25 (L + R).

It is Binocular's own detector, not Dolby's. Nobody has compared it with Dolby's on real mixes yet.

## The bench

`tests/dialogcheck.cpp` makes its own material: a synthetic voice (a glottal source with gliding pitch, three moving
formants, syllables of 150–300 ms, consonant bursts, pauses between phrases; male about 110 Hz, female about 210 Hz),
sustained chords, a plucked melody, a singer with vibrato, pink noise, reverb, and mixes of these. It runs in the
GitHub build. Real recordings were not used: none were at hand, and film mixes cannot go into a public repository.

Results of the first run (48 kHz):

| Material | Dialog share | Dialog / integrated (LUFS) | Verdict |
|---|---|---|---|
| male voice alone | 83 % | -30.1 / -30.0 | right |
| female voice alone | 86 % | -28.6 / -28.5 | right |
| quiet voice (20 dB lower) | 79 % | -50.0 / -50.0 | right |
| 5.1, voice in C, ambience in the surrounds | 86 % | -33.7 / -33.2 | right |
| 7.1, voice in C, ambience in the four surrounds | 86 % | -33.6 / -33.2 | right |
| sustained chords (pad, organ) | 0 % | – | right |
| pink noise (wind, rain, room tone) | 0 % | – | right |
| singer, held vowels with vibrato | 0 % | – | right |
| two voices at once | 97 % | -30.3 / -30.3 | right |
| voice in a big hall (about 2 s reverb) | 86 % | -29.8 / -29.2 | right |
| 5.1, voice only in L | 88 % | -33.1 / -33.0 | right |
| voice over a music bed 25 dB down | 99 % | -28.8 / -28.4 | right |
| speech 10 s / loud music 10 s in turns | 47 % (right) | **-21.5**, should be -33.8 | **wrong level** |
| voice over a music bed 15 dB down | **0 %** | – | **missed** |
| voice over a music bed 6 dB down | **0 %** | – | **missed** |
| plucked melody (guitar, piano line) | **99 %** | -15.6 | **taken for dialog** |

## What the bench found

1. **Dialog over a music bed is missed.** The bed fills the gaps between syllables, so the level no longer moves by
   4.5 dB, and the syllable test fails. A bed 15 dB under the voice already hides all dialog. Dialog over score is
   everyday film, so this is the biggest weakness.
2. **Hard cuts from dialog to loud music read too loud.** The decision looks at the last second and then holds for
   half a second, so about a second of music after each cut still counts as dialog. With music 20 LU louder than the
   speech, four such cuts pulled the dialog reading up by 12 LU.
3. **A plucked melody is taken for dialog.** It is voiced, its pitch changes from note to note (the "glide" test
   cannot tell a step from a glide), and every note dies away (the syllable test passes).

None of these is fixed yet. Every fix changes the readings of every mix, so it should be tried on real mixes first
(see below). Ideas for the fixes, for later:

- 1: measure the syllable rhythm as modulation of the level at 2–8 Hz against the level's own floor, rather than as
  the spread of the levels (a steady bed lowers the spread but not the modulation).
- 2: decide a little late and keep the slots of the last second in a short queue, so the end of the dialog can be set
  back to where the speech actually stopped; or end the hold early when the level jumps far above the recent dialog.
- 3: tell steps from glides: speech pitch moves continuously within a slot, a melody jumps between slots and stays.

## What to try on real mixes (for Bernd)

To know how close Binocular is to Dolby's meter, the same material has to be measured with both. Most useful, in
this order:

1. **A dialog scene over score** (a minute or two), with Dolby's dialog-gated reading. This is where finding 1 shows.
2. **A scene that ends on a hard music or effects cut**, the same.
3. **Dialog only** (clean dialog stem): both meters should agree within about 1 LU.
4. **Music only** with a piano or guitar line, and **songs with vocals**: how much Binocular calls dialog.
5. **A whole reel or episode** (5.1 or 7.1), with the Dolby report: the overall difference, and the dialog share.
6. Special cases: whispering, shouting, a crowd (walla), a voice on a phone (band-limited), foreign languages,
   voice-over with music.

For each: the Dolby reading (dialog-gated LKFS, and if shown the speech percentage), Binocular's reading (Dialog and
its share, Integrated), and what the scene is. Short clips (WAV, any channel layout) are enough to reproduce a case in
the bench; they would not be published.
