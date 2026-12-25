# Binocular 1.6.1 – VST3 / AU / CLAP

Multiband correlation meter, goniometer and loudness meter (ITU-R BS.1770 / EBU R128, with timecode measuring)
by dmajorsound (dmajorsound.com) as VST3, CLAP and (macOS) AU.
The audio passes through untouched, no latency.

Binocular is plain C++ (JUCE). There is no JSFX version any more.

## Install on the Mac (no programming needed)

**Installer:** on GitHub, open *Releases* and download `Binocular-1.6.1-mac.dmg` (Mac) or
`Binocular-1.6.1-win64.exe` (Windows). On the Mac, open the .dmg and follow the three steps in its window
(Install, then "Blocked? Open Privacy & Security" if macOS refuses the unsigned installer, then Install again). It installs
VST3, CLAP and (Mac) AU into the common plug-in folders. "Uninstall Binocular" in the .dmg removes it again.

**Download without installer:** on GitHub, open *Actions* → the newest green run → *Artifacts* → `Binocular_1.6.1_mac`. Unzip,
then copy `Binocular.vst3` into `~/Library/Audio/Plug-Ins/VST3/` and `Binocular.component` into
`~/Library/Audio/Plug-Ins/Components/`. In REAPER: *Options → Preferences → Plug-ins → VST → Re-scan*.

**Build yourself:** Terminal, in this folder: `bash build_mac.sh`. The script checks the tools, fetches JUCE,
builds and installs. The first build takes 5–15 minutes.

## Stereo, 5.1 and 7.1

Binocular follows the track: on a stereo track it measures stereo, on a 5.1 track (L, R, C, LFE, Ls, Rs, in whatever
order the host uses) it measures 5.1 by itself – nothing to switch. In 5.1 the correlation pages measure the whole 5.1
as its stereo downmix (Lo / Ro: ITU-R BS.775 with centre and surrounds at -3 dB and no
LFE, Modern with the LFE at -10 dB as well, or your own gains); loudness counts
all channels after ITU-R BS.1770 (surrounds +1.5 dB, LFE not counted); there is a true peak meter for every channel.
In REAPER the track needs at least 6 channels.

7.1 (L, R, C, LFE, Lss, Rss, Lrs, Rrs – side and rear surrounds) works the same way, also by itself. The four
surrounds fold to 5.1 first (Ls = Lss and Lrs at -3 dB each, as Dolby's 7.1 to 5.1 fold-down), then into the downmix
above. Loudness follows the position table of ITU-R BS.1770-4/-5: the side surrounds +1.5 dB, the rear surrounds 0 dB
(they sit behind 120 degrees), LFE not counted. The vectorscope shows seven speakers (sides at 90, rears at 135 degrees,
ITU-R BS.2051), the meters eight channels, in ITU order or Pro Tools' film order (L C R Lss Rss Lrs Rrs LFE). Cubase
and Nuendo's "7.1 Music" (Ls Rs Sl Sr) is read with Sl / Sr as the sides; SDDS 7.1 (Lc / Rc) is not supported. In
REAPER the track needs at least 8 channels.

## Dialog-gated loudness

Netflix measures dialog-gated (-27 LKFS ±2 LU, Dolby Dialogue Intelligence). Binocular has its own dialog detector:
voicing (a pitch between 70 and 400 Hz that moves like speech), most of the energy in the speech band, and a level that
rises and falls with syllables; in 5.1 and 7.1 it listens mainly to the centre. It shows the dialog-gated loudness and how much
of the measurement it found to be dialog; the Netflix verdict uses it once at least 10 % is dialog. It is close to
Dolby's, not the same: for delivery, check with Dolby's meter. What it gets right and wrong on test material is in
[docs/dialog-detector.md](docs/dialog-detector.md); in short: dialog over a music bed is often missed, and a plucked
melody can be taken for dialog.

## Code

Every file starts with a description of what it does. The measuring part (up to `Report`) knows nothing about the window.

- `src/Analyzer.*` – the measuring: one block of audio on its way through the parts below. The audio thread does loudness,
  true peak, dialog detection and the input history; a worker thread does the FFT work (and rests while no window is open).
  `src/Readings.h` holds what is measured, `src/Settings.h` what the measuring needs to know.
  - `src/BandAnalyzer.*` – correlation and mono loss per band from an FFT cross-spectrum (long FFT for the bass, short FFT
    for the rest), time offset and polarity (GCC-PHAT); `src/TotalMeter.*` – the same for the full signal.
  - `src/LoudnessMeter.*` – loudness (ITU-R BS.1770-4 with `src/KWeighting.*`, momentary, short-term, integrated with the
    EBU R128 gates in `src/GatingHistogram.h`, loudness range after EBU Tech 3342), in stereo, 5.1 and 7.1.
  - `src/TruePeak.*` – true peak with 4x oversampling (24 taps per phase, Kaiser window, `src/Upsampler.h`) and the peak
    between the oversampled points.
  - `src/LeqM.*` – Leq(m) for cinema; `src/DialogDetector.*` – dialog detection for the dialog-gated value.
  - `src/Timeline.h` – a 5-hour timeline of 100 ms slots for timecode measuring; `src/HistoryGraph.*` – the graph from it.
  - `src/Scopes.*` – the traces of the goniometer and the vectorscope.
- `src/Targets.h`, `src/SpecCheck.*` – the delivery specs and the check of a mix against them. `src/ShownLoudness.h` – the
  readings in the measure of the target: LUFS, for the two cinema targets dB Leq(m) (momentary, short-term, overall, dialog).
- `src/Report.*`, `src/ReportPdf.*`, `src/PdfPage.*` – the loudness report as CSV and PDF.
- `src/PluginProcessor.*`, `src/Params.h` – parameters (`s1` … `s24`; `s4`, the sidechain switch, is gone), state, audio
  buses (stereo, 5.1 or 7.1).
- `src/Layout.h` – which channel layouts are 5.1 or 7.1, and where each speaker sits in the host's channels.
- `src/PluginEditor.*`, `src/Editor*.cpp` – the window, one file per part (the list is in `PluginEditor.h`): drawn with JUCE
  in units of a 680 × 520 layout, scaled to any size. `src/Look.*` – colors, fonts and drawing helpers.
- `src/UpdateCheck.*` – the update note in the footer (GitHub releases, download and install).
- `src/ErrorLog.*` – the error log: app errors, bugs (exceptions, readings that are not a number) and crashes (a
  session that did not end normally) in `Binocular-errors.log` (Mac: `~/Library/Application Support/dmajorsound/Binocular`,
  Windows: `%APPDATA%\dmajorsound\Binocular`). A note at the left of the footer, before the version, stays quiet for small
  errors (grey dot, "Log"); only serious problems (a crash, an exception) turn it red, blinking slowly for 10 s; its menu exports the log as a file or saves it to the desktop and opens a mail to
  support@dmajorsound.com (nothing is sent by itself; the home folder is written as `~`). Alt-click on the mark adds a
  test entry, Alt-Shift-click a serious one.
- `fonts/` – Atkinson Hyperlegible Next and Atkinson Hyperlegible Mono (SIL Open Font License), embedded.
- `third_party/wdl/` – the FFT.

## Tests

- `tests/update_download.cpp` – the GitHub build downloads a published installer the way the update note does.
- `tests/errorlog.cpp` – the error log: a crash of an earlier session is found, repeats are skipped, the export holds
  no home path, the support mail is well formed (`-DBN_LOG_TEST=ON`, run by the GitHub build).
- Code style: `.clang-format` in the repository root (run `clang-format -i src/*.h src/*.cpp tests/*.cpp`). Every
  file starts with a short description of what it does; every function says what it is for.
- `tests/layout.cpp` – the speaker maps: JUCE / VST3 7.1, Cubase's 7.1 Music, 5.1, and what is not 7.1 (SDDS, 7.0,
  8 discrete channels) (`-DBN_LAYOUT_TEST=ON`, run by the GitHub build).
- `tests/dialogcheck.cpp` – a bench for the dialog detector with synthetic speech, music and noise: checks that must
  hold, and known limits that are only printed (`-DBN_MEASURE_TEST=ON`, run by the GitHub build). See
  [docs/dialog-detector.md](docs/dialog-detector.md).
- `tests/ebucheck.cpp` (`-DBN_MEASURE_TEST=ON`, run by the GitHub build) – EBU Tech 3341 cases 1–6 (integrated, momentary, short-term, 5.0), 7.1 (weights, true peak, downmix, vectorscope), the maxima, EBU Tech 3342
  cases 1–4 (loudness range) and true peak (a sweep of sines from 1 kHz to 0.45 × the sample rate with random phase,
  and phase-locked sines up to 0.45 × the sample rate, the hardest case for any oversampler), at 44.1, 48 and 96 kHz.
  All pass: loudness within ±0.03 LU, range exact, true peak within +0.00 / −0.07 dB (EBU tolerance +0.2 / −0.4;
  1.3 read +0.09 / −0.22 dB). Cases 7 and 8 need the EBU's own recordings and are not part of it.
- The analyzer was checked against the earlier engine with the same test signals (4 to 256 bands, 44.1 to 192 kHz,
  block sizes 33 to 2048, offset, polarity flipped, mono, tone): every reading identical to within
  1e-13 (the goniometer buffer, now stored as float, within 3e-8). Loudness against reference signals: 1 kHz at
  -20 dBFS on both sides reads -19.99 LUFS (EBU tolerance ±0.1), the EBU Tech 3342 range case reads 10.0 LU, 5.1 with
  1 kHz at -28 dBFS in L, R, C, Ls, Rs reads -23.35 LUFS (computed: -23.36). The dialog detector was tried on synthetic
  speech, speech over music, music, a played melody with vibrato, drums and noise only – not yet on real film mixes. Since
  2026-12-16 this is a bench in the build (`tests/dialogcheck.cpp`); its findings are in
  [docs/dialog-detector.md](docs/dialog-detector.md).
