# R084 — round 10 of 10: integration and release candidate

Base: original `Rubber-Duck-Compressor-gluey.zip`, commit 703f60898700739185a28f5d644dcc475caa4f4e. The final changed-files archive is cumulative from that base, not an incremental patch requiring R074–R083. Preserve the folder hierarchy. No changes to artwork or third-party SDK dependencies. Version 0.1.84. No production DSP changes after R083 in this integration round: the R084 changes add the regression fixture, CMake registration and release documentation/metadata.

## Verification

A clean base extraction plus the R083 overlay was used to configure and compile the full CMake standalone target set on Linux x86-64, GCC 14.2, C++17, -O2 -UNDEBUG. All 70 executables compiled. CTest: 91/91 passed, 0 failed, total elapsed 182.79 s. Includes the R083 matrix (500/500 accepted on the previous R083 run, identical DSP in the final candidate), legacy detector/focus/sidechain/Adaptive/limiter tests, UI contract and 120 state migration cases. The three packaging and one mouse-adapter Python tests passed. The new R084 test was then configured and compiled through CMake and passed separately: 32 combinations (eight internal response IDs x four sample rates), using mixed conventional internal, broadband external and spectral external bands, optional oversampled coloration and detector filters. It compares one initial settings write to an identical write every 127 samples, including trigger disconnection. All outputs finite; exact zero sample difference. Total registered tests after R084: 92; 91 historical cases and the new case all passed. The original artwork hashes and authored input inventory passed.

## Portable DSP workload spot check

A separate four-band synthetic processing loop (48 kHz, three seconds, three repetitions, median process CPU time, GCC -O2, pinned to logical CPU 4) compared original gluey to cumulative R083/R084. Main signal was a varying-amplitude three-tone mixture with a periodically gated 110 Hz sidechain. Settings: 4:1, -28 dB threshold, 12 dB range, 8/120 ms attack/release, settings re-applied every 256 samples. Standard response measured the following CPU time per stereo sample:

| Route | Original | R084 |
| --- | ---: | ---: |
| Internal conventional | 0.369 us | 0.385 us |
| External conventional | 0.414 us | 0.423 us |
| External spectral | 0.952 us | 0.976 us |

Across the revised response modes the measured CPU time was about 0.36–0.44 us for conventional internal, 0.42–0.54 us for conventional external, and 0.92–1.02 us for spectral external. These are approximate single-machine engine-only values, no GUI, capture, telemetry, warmth, oversampling or native host overhead included. The new code is not claimed to improve CPU use; these numbers show a modest cost for the tested standard response. Native real-time deadlines and CPU use with optional saturation and actual DAW instances still require testing.

## Compatibility and acceptance

The original parameter IDs remain in place. A new applied sidechain response was appended at ID 132, defaulting to the old response for legacy state. The existing AppliedDynamics enum at ID 130 expanded from three to eight choices; raw legacy state values retain their meanings, but preexisting host automation stored as normalized values for this parameter may map differently after the enum expansion. Native state restoration and host automation need verification in Waveform and FL Studio. Strength preference appends Heavy+ at ID 4. Existing true-peak lookahead is unchanged; none of the new response models adds processing latency. Manual legacy paths are covered by regression tests, and the original assets are unchanged.

The emulations are inspired by hardware gain-cell behavior, not calibrated circuit-level reproductions. Synthetic tests do not prove subjective musical quality or exact hardware fidelity. No Windows VST3 binary has been built or loaded in this Linux environment. Use the normal Windows build and native smoke validation, then test loudness-matched audio, actual sidechain routing, old sessions, automation and CPU utilization. Do not deploy on a failed build.
