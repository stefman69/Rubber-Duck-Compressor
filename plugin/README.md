# Rubber Duck Compressor R096 — 0.1.96

Release candidate source, not a precompiled VST3. The R096 changed-files archive updates the current combined R095 source. See Documentation/R096_PERFORMANCE.md for the processing and visual changes. Apply at the repository root before building. See Documentation/R095_PRESETS.md for presets and verification, and Documentation/R094_DYNAMIC_FOCUS.md for peak defaults and sidechain focus. The R092 strength improvements are retained.

## Windows x64 build
1. Extract the R096 changed-files archive over your combined R095 repository. Close Waveform/FL Studio before installing.
2. Prerequisites: Python 3.8+, Git, CMake, Visual Studio 2022 (Desktop development with C++, MSVC x64 and Windows SDK), internet access. The builder acquires its own pinned iPlug2 and Steinberg VST3 SDK in `deps/`.
3. Double-click `BUILD_WINDOWS.cmd`. This checks the source, runs the portable Python and C++ regression tests, builds the native VST3, verifies embedded artwork/font resources, and runs a native editor smoke test. Only after validation succeeds does it stage and install the plugin to `%LOCALAPPDATA%\Programs\Common\VST3\Rubber Duck.vst3`, backing up previous user-level copies outside that scan location. Existing system-wide copies may need separate attention; do not delete them blindly.
4. For build-only (no installation), open a terminal in this folder and run `BUILD_WINDOWS.cmd --no-install`. The validated bundle is in `dist/Rubber Duck.vst3` if successful.
5. If the build fails, the console remains open. Send `BUILD_LOG.txt` and, if created, `build-vst3/RUBBER_DUCK_BUILD_RECEIPT.txt`. Do not install any partial output. On a machine with no `py` launcher, run `python -u BUILD.py --no-install` from a terminal instead.

`python BUILD.py --check-source` checks the authored inventory without downloads. `python BUILD.py --dsp-only` builds and runs the portable tests without downloading the SDK. `python VERIFY_SOURCE.py` verifies the original distribution files against the SHA-256 manifest; after intentional edits it should report differences.

## GitHub Actions alternative
Use `Rubber_Duck_R096_Changed_Files_Only.zip` when updating the tracked source tree. Extract it, create a new branch from the matching gluey source, and upload the contents at the repository root (the archive has changed files under `plugin/`, not a nested release folder). Commit to that branch. In the existing Windows workflow (`Build Rubber Duck for Windows`), choose **Run workflow** and select the new branch. It runs `plugin/BUILD.py --no-install` and publishes `Rubber-Duck-Windows-x64` only after the native load check succeeds; diagnostics are in `Rubber-Duck-build-logs`. No need to overwrite main. A push to main would trigger its existing workflow automatically, but is not recommended until validation. The repository branch operation was forbidden to the assistant, so no remote branch or workflow has been created.

## What changed
R074–R090 revise the named model DSP, five-level adaptive learner, coloration, sidechain envelopes, local output review and tile layout. R086–R090 repair automatic application after a style, intensity or band-count selection, separate review from manual gain staging, retry conservative candidates, and improve per-band timing and continuous porcelain surfaces. See `Documentation/R090_INTEGRATION.md` and the earlier revision notes for verification and limitations.

Actual Waveform 13 / FL Studio loading, session restoration, CPU use and loudness-matched listening remain acceptance tests. Do not interpret portable tests or historical Windows receipts as an R096 native build receipt.
