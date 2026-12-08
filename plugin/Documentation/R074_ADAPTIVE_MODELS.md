# R074 adaptive model candidate

Base: gluey 703f60898700739185a28f5d644dcc475caa4f4e

- Model-selected internal learning begins from measured Moderate acoustic calibration. Five evenly spaced model target multipliers: 0.55, 1.00, 1.45, 1.90, 2.35. Signal role, crest, spread, attack, release and detected level constrain the outcome.
- New Heavy+ preference ID 4. Original style IDs remain unchanged. Adaptive internal production uses the previously skipped middle strength steps; legacy Adaptive sidechain depth policy is retained. Named external styles use evenly spaced strength factors and preserve calibrated overlap, focus, blend and detector source.
- FET, VCA and tape get distinct conventional DSP recovery envelopes in addition to existing optical and variable-mu response and saturation stages. These are inspired approximations, not measured circuit replicas.
- Limiters are last in the UI order; the enum is not reordered. Tile pitch fits both axes; rounded clipping is drawn as corner strips.
- No native build or hardware-reference listening has been performed in the ChatGPT environment. The existing full build/test suite and new R074 test must be run before installation.
- Applied dynamics response IDs 0–2 are preserved and 3–5 appended; host normalized automation for that enum needs host verification.
