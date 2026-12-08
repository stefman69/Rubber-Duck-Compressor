# R077 — round 3 of 10, optical gain cell
Base: cumulative R076 over gluey commit 703f60898700739185a28f5d644dcc475caa4f4e.

Replaced the optical dual dB smoothing envelope with reversible nonlinear conductance states, fast and slow carrier populations, illumination-dependent charge speed, dose-dependent recovery time and weighting. The static gain law is preserved; the attack knob sets nominal response and the release knob controls both recovery paths within optical-family bounds. All poles prepared at block rate. Reset on model, detector, spectral-mode and glue override transitions; no new parameters, delay or allocations. Internal conventional path only; external and narrow-peak routes remain unchanged.

The optical learning policy now uses measured run duration, event spacing, strong-duty occupancy and spread to set attack, release, ratio and leveling demand. Measured dynamics also scale the depth ceiling, so even material does not saturate at the same automatic target as dynamic material. Shorter nominal release avoids doubling the runtime memory tail. External model automation is unchanged this round.

R077 test at 44.1/48/96/192 kHz: static transfer, linked stereo, monotone recovery, illumination-dependent attack, reset and transition continuity. At 48 kHz remaining GR after short 100ms vs held 2s events: 49.72% vs 64.37% at 60ms, 14.19% vs 40.44% at 500ms, 1.57% vs 11.67% at 2s. After 8ms, normalized attack engagement at 3 vs 18 dB demand is 59.20% vs 68.46%. Moderate learned release short vs sustained profile: 170.54 vs 295.6ms. Dynamic vs even profile planned GR: 3.17094 vs 2.628dB.

All eight targeted C++ suites (r070/r071/r073/r074/r075/r076/r077/ui_contract) compiled and passed; r070 accepted 11/11 synthetic phrase recommendations. Native VST3 compilation, full suite and subjective/reference listening pending. This is a photoconductive envelope approximation, not a measured LA-2A/T4 component-level model; tube coloration remains inherited from R076.

Next round: variable-mu nonlinear gain and recovery. Continue cumulative changes; final changed-files ZIP after round 10.
