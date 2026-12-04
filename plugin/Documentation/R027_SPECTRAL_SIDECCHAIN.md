# R027 — conventional compression and spectral sidechain

GitHub tracked-source update, not a standalone package. Upload the entire plugin directory from this archive at the repository root, in a single commit. Existing Windows and macOS workflows must remain unchanged.

Three modes: internal conventional compression (ordinary band envelope); full-band external (legacy external detector); spectral external (quarter-octave filterbank, real-time frequency-dependent cuts). Spectral toggle sits in the band title row, enabled only for external detectors. Both external detector selections use the spectral bank when selected. Fresh instances default to spectral sidechain ON; R025 state migration appends OFF flags, preserving old external mode. 86 original parameter IDs are unchanged, 4 added (86–89). Older R025 state payload migration is implemented but native DAW serialization not tested here.

Focus remains a distinct dynamic EQ applied after base compression. It uses raw main audio in internal mode and raw auxiliary audio in external modes; it does not depend on ordinary threshold or ratio. External mode releases when sidechain disconnects; internal ignores unrelated auxiliary. Previous tests that implicitly selected the internal detector while intending external focus now explicitly select the external detector; their assertions were not weakened. Existing auto-learning and copy/restore guards retained.

No additional block latency or audio-thread allocation. Spectral bank uses 41 logarithmically spaced detector/EQ cells, stereo-linked gain, control-rate updates, and local leakage weighting. It is a finite-resolution dynamic EQ approximation, not FFT bin-by-bin separation. Frequency response skirts overlap; the ordinary range limit applies per spectral cell rather than a strict maximum for the summed response. Very brief transients, broadband/complex real-world sources and DAW CPU consumption require real-world tuning. UI predicted response is approximate, measured output spectrum remains independent.

Native Windows/Mac compile, editor, project restore and audio playback have not been run for R027 in this Linux environment; the GitHub jobs retain their validation gates.

19 original files checked byte-for-byte against the live repository using Git blob SHA-1. Only changed source and new tests/docs are included. No dependency or workflow edits, no assets altered.

## Test results
Existing 17 C++ suites passed in the same build; new R027 suite passed in a separate invocation after the aggregate command timed out while executing it. Four Python packaging/mouse tests passed. R027 tests cover all four sample rates and all three modes, separate manual focus, spectral switch/threshold/ratio/range-zero/mix/bypass/disconnect, external frequency shift, ordinary internal threshold law and all crossover topologies.

44100 mode 0 manual -18 dB stacked -18 dB
44100 mode 1 manual -18 dB stacked -18 dB
44100 mode 2 manual -18 dB stacked -17.9999 dB
44100 Hz spectral 30/60/75/250 -0.625334 / -15.553 / -6.95988 / -0.0869017 dB; whole 30/60 -19.8489 / -19.8577 dB
internal -8.24439 dB expected -8.22683 dB
48000 mode 0 manual -18 dB stacked -18 dB
48000 mode 1 manual -18 dB stacked -18 dB
48000 mode 2 manual -18 dB stacked -18 dB
48000 Hz spectral 30/60/75/250 -0.625239 / -15.5521 / -6.95538 / -0.0868854 dB; whole 30/60 -19.8488 / -19.8575 dB
internal -8.24441 dB expected -8.22683 dB
96000 mode 0 manual -18 dB stacked -18 dB
96000 mode 1 manual -18 dB stacked -18 dB
96000 mode 2 manual -18 dB stacked -18 dB
96000 Hz spectral 30/60/75/250 -0.625299 / -15.5526 / -6.95971 / -0.0869182 dB; whole 30/60 -19.8489 / -19.8571 dB
internal -8.24433 dB expected -8.22683 dB
192000 mode 0 manual -18 dB stacked -18 dB
192000 mode 1 manual -18 dB stacked -18 dB
192000 mode 2 manual -18 dB stacked -18 dB
192000 Hz spectral 30/60/75/250 -0.625325 / -15.5531 / -6.96031 / -0.0869274 dB; whole 30/60 -19.8489 / -19.8569 dB
internal -8.24433 dB expected -8.22683 dB
PASS R027 three modes and manual focus at four sample rates

Existing suite output:
Internal ctest changing into directory: /tmp/rd_spec/build
Test project /tmp/rd_spec/build
      Start  6: mb4_focus
      Start  9: mb4_r013
      Start 17: mb4_r025
      Start  7: mb4_r009
      Start  3: mb4_learn
 1/18 Test  #3: mb4_learn ........................   Passed    5.08 sec
      Start  1: mb4_dsp
 2/18 Test  #1: mb4_dsp ..........................   Passed    2.75 sec
      Start  4: mb4_r006
 3/18 Test  #7: mb4_r009 .........................   Passed    8.70 sec
      Start 13: mb4_rounded_focus
 4/18 Test  #4: mb4_r006 .........................   Passed    2.10 sec
      Start 15: mb4_r022
 5/18 Test #13: mb4_rounded_focus ................   Passed    1.70 sec
      Start 12: mb4_flat_focus
 6/18 Test #17: mb4_r025 .........................   Passed   11.23 sec
      Start 16: mb4_r023
 7/18 Test #15: mb4_r022 .........................   Passed    1.59 sec
      Start 11: mb4_r019
 8/18 Test #12: mb4_flat_focus ...................   Passed    1.52 sec
      Start  8: mb4_auto
 9/18 Test  #8: mb4_auto .........................   Passed    0.39 sec
      Start 14: mb4_r021
10/18 Test #16: mb4_r023 .........................   Passed    1.23 sec
      Start  2: mb4_telemetry
11/18 Test #11: mb4_r019 .........................   Passed    1.06 sec
      Start  5: mb4_ui_contract
12/18 Test  #5: mb4_ui_contract ..................   Passed    0.03 sec
      Start 10: mb4_brand
13/18 Test #10: mb4_brand ........................   Passed    0.00 sec
      Start 18: mb4_r027
14/18 Test #14: mb4_r021 .........................   Passed    0.42 sec
15/18 Test  #2: mb4_telemetry ....................   Passed    0.41 sec
16/18 Test  #9: mb4_r013 .........................   Passed   15.69 sec
17/18 Test  #6: mb4_focus ........................   Passed   17.74 sec
