# R086 — automation recovery, round 1 of 5

Based on exact original repository plus R085 cumulative archive. User reported native R085 style/intensity selection retaining old band settings, including +13.4 dB master trim, and review caution. This checkpoint is not final native release certification.

- Explicit style/intensity selections invalidate old captures and rearm automatic learning. Stopped selections remain armed until audio resumes. Existing manual edit protection after new capture starts is retained.
- Review dynamics at unity master gain and wet mix with zero manual band makeup. Disable unrelated optional peak guard in non-limiter reviews, but retain deliberate limiter behavior, algorithm latency and existing finite-output/contrast/peak checks. Do not change actual user trim, band makeup, mix or guard settings. This review does not certify post-trim output headroom. Ignore unrelated manual gain changes during review rather than vetoing compression.
- Reset stale core settings on analyzed but unselected bands (unity ratio, zero range, neutral threshold/timing/knee/mix), not hidden bands. Preserve manual focus cuts and band makeup.
- Five displayed names are Weak, Light, Moderate, Aggressive, Heavy. Historical internal Strength enum names and numeric preference values remain unchanged, so existing preferences retain strength rank. No DSP response or saved-parameter IDs changed.

Tests: optimized assertion-enabled Tests/ui_contract.cpp and Tests/r085.cpp passed. Added regression demonstrating R085 review rejection at +13.4 dB output trim with active peak protection, then successful automatic Tape application in R086 with trim/guard retained; stopped rearm; fresh token after selection; neutral unselected first band; all five FET intensity button clicks through actual Learner sample statistics, output review and band-one application. Mock editor is not Windows VST3 host verification. R083 broader comparative run was attempted but exceeded execution time; do not claim it passed this round.

Remaining: more robust review fallback/retries, true main/sidechain routing and model-specific calibration across styles and all band counts, native host notification behavior, requested tile/outline fixes, complete regression and final changed-files-only packaging. No listening or native graphics verification yet.
