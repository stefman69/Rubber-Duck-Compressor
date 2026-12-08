# R090 — automation restoration integration (round 5 of 5)

Cumulative update against the original uploaded gluey repository, including R074–R089. No new saved parameter IDs or latency in R090.

- Changing the band count through Settings now re-arms automatic learning using the requested layout; unchanged choices are no-ops and failed host writes are reported. Auto Apply off still leaves manual learning as the user's choice.
- The intensity selector uses Weak, Light, Moderate, Aggressive, Heavy; the five numeric ranks and stored preference values retain their previous ordering. This is a label change, not a saved-state remap.
- The R086–R088 fixes remain in place: explicit style/intensity relearn, review independent of manual trim/makeup, bounded fallback candidates, late-sidechain capture and independent per-band timing. Output review is still allowed to withhold unsafe or unvalidated recommendations. Manual edits made during learning and manually placed focus cuts are protected.
- R089 continuous tiled lower rows and polygon corner clipping retained. Native rasterization still needs checking at fractional Windows display scales.

## End-to-end regression

`mb4_ui_contract_tests --automation-matrix` is registered with CTest as `mb4_r090_automation_matrix`. The new fixture uses actual Engine split-band analysis, Learner, Telemetry, Display pump, review rendering and editor parameter write handlers, with a mock host/graphics layer. A dynamic four-tone signal is processed at 16 kHz with 512-sample blocks; the output review is drained without the wall-clock UI budget for deterministic test execution. It is not a native VST3/DAW test.

65 cases passed in an optimized assertion-enabled build: all 11 styles × 5 ranks in their preferred layout, four explicit VCA band counts (every active band energized and receives a ratio greater than 1), Tape selected while stopped followed by external signal arrival, and the remaining five distinct named external envelopes. For all 11 internal styles, each adjacent rank produced different first-band parameter values. The test verifies applied response IDs, balanced host gestures, and manual +13.4 dB master trim and +2 dB makeup retention. Existing editor tests also cover manual override, late review, stale captures, host rejection, protected restored state, and row geometry.

For native acceptance, ensure Settings > Auto Apply is enabled, start playback with useful audio, select a different intensity or style, and allow the 8-second analysis (plus a second pass when crossovers/focus need recalibration and subsequent output review). Look for `Applied ... bands` rather than `Output review: caution`. If a real host still fails to apply, capture the status line and settings before and after selection, and supply the actual input/sidechain context; do not treat a passing mock-host test as proof of native behavior. No Windows build or subjective listening performed in this environment.
