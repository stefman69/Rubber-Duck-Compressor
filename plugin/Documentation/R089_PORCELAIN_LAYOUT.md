# R089 — porcelain layout cleanup (round 4 of 5)

Based on cumulative R088. UI drawing/layout only; no changes to compression, learning, parameter IDs or latency.

- Replace rounded-panel tile clipping by many half-pixel rectangular strips with one convex clipped path per corner tile. Straight interior tiles still use rectangle fills, and all panels retain their fitted tile pitch, grout and rounded outer silhouette. This removes a plausible source of the thin plaque seams reported in the R085 screenshot; the exact native raster artifact has not been reproduced here.
- Attach a non-interactive continuous porcelain background before the Peak/RMS, Bypass and Solo widgets in each band. All three controls share the same height and one grid; no independently clipped top tile rows or exposed gutters.
- Use a continuous tiled background for Recovery, Glue, Saturation and Detail / Lift. Adjacent widget bounds meet, so the dark bathroom background no longer outlines each lower knob cell. Keep native knob interaction, dial/pointer, text, value readout and button outlines. Only active band-count surfaces are visible.
- Confirmed against the pinned iPlug2 source that region redraw traverses controls in attachment order; the mock regression checks the shared surfaces are attached before their transparent widgets. The original tile image assets and visualizer are untouched.

Verification: optimized assertion-enabled Tests/ui_contract.cpp compiled and passed including R089 corner path containment, no thin strip draws, continuous row geometry/coverage and ordering across all 1–4 band layouts, plus existing automation, review, first-band selection and manual edit regressions. Native Windows rendering at fractional DPI remains unverified. The full historical/comparative suite and all-model editor selection matrix remain for round five.
