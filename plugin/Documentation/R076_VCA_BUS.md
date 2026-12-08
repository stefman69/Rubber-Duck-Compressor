# R076 — round 2 of 10, VCA bus compression
Base: cumulative R075 over exact gluey commit 703f60898700739185a28f5d644dcc475caa4f4e.

Replaced conventional internal VCA single-pole smoothing with a feed-forward two-path gain envelope. Fast and slow release poles follow the public release knob; the slow path contribution increases with sustained measured gain demand. Both share the requested attack and converge to the same static compression curve. Reservoir is cleared on response, detector and spectral-mode transitions; no new host parameters, lookahead, latency, allocations or per-sample coefficient calculations. External and narrow-peak routes remain unchanged. The VCA learner uses event spacing and duration for release, preserves leading transients and moderates reduction on already-even material. The other styles retain R075 behaviour.

R076 test: 44.1/48/96/192 kHz, linked stereo, equilibrium curve, monotonic recovery, attack transient preservation, response switch continuity, external and narrow-peak isolation. At 48 kHz, 27.54% vs 42.04% of initial gain reduction remains after 120 ms for a 70 ms vs 800 ms event. Same-intensity synthetic learned release: 90.56 ms for 160 ms spacing vs 268.76 ms for 700 ms spacing. First 4 ms reduction with 3 ms vs 25 ms attack: 8.84 dB vs 1.77 dB.

Regression: r070 (11/11 style recommendations accepted on synthesized phrase captures), r071, r073, r074, r075, r076 and ui_contract all compiled and passed. Native VST3 build, full suite and hardware-reference listening pending. This is a VCA-inspired envelope, not a circuit-accurate SSL or other hardware reproduction.

Next round: optical model, focusing on photocell response and memory. Continue cumulative development; final changed-files ZIP after round 10.
