# Rubber Duck Compressor R047 — 0.1.47

Release candidate source, not a precompiled VST3. All authored inputs and original graphics are included. No previous revision or dependency folder is needed.

## Windows x64 build
1. Extract the **entire** standalone ZIP to a new writable directory. Close Waveform/FL Studio before installing.
2. Prerequisites: Python 3.8+, Git, CMake, Visual Studio 2022 (Desktop development with C++, MSVC x64 and Windows SDK), internet access. The builder acquires its own pinned iPlug2 and Steinberg VST3 SDK in `deps/`.
3. Double-click `BUILD_WINDOWS.cmd`. This checks the source, runs the portable Python and C++ regression tests, builds the native VST3, verifies embedded artwork/font resources, and runs a native editor smoke test. Only after validation succeeds does it stage and install the plugin to `%LOCALAPPDATA%\Programs\Common\VST3\Rubber Duck.vst3`, backing up previous user-level copies outside that scan location. Existing system-wide copies may need separate attention; do not delete them blindly.
4. For build-only (no installation), open a terminal in this folder and run `BUILD_WINDOWS.cmd --no-install`. The validated bundle is in `dist/Rubber Duck.vst3` if successful.
5. If the build fails, the console remains open. Send `BUILD_LOG.txt` and, if created, `build-vst3/RUBBER_DUCK_BUILD_RECEIPT.txt`. Do not install any partial output. On a machine with no `py` launcher, run `python -u BUILD.py --no-install` from a terminal instead.

`python BUILD.py --check-source` checks the authored inventory without downloads. `python BUILD.py --dsp-only` builds and runs the portable tests without downloading the SDK. `python VERIFY_SOURCE.py` verifies the original distribution files against the SHA-256 manifest; after intentional edits it should report differences.

## GitHub Actions alternative
Use the separate `Rubber_Duck_R047_GitHub_Update.zip`, not the standalone ZIP, when uploading the tracked source tree. Extract it, create a new branch from your current main, and upload the contents at the repository root (the archive has `plugin/BUILD.py`, not a nested release folder). Commit to that branch. In the existing Windows workflow (`Build Rubber Duck for Windows`), choose **Run workflow** and select the new branch. It runs `plugin/BUILD.py --no-install` and publishes `Rubber-Duck-Windows-x64` only after the native load check succeeds; diagnostics are in `Rubber-Duck-build-logs`. No need to overwrite main. A push to main would trigger its existing workflow automatically, but is not recommended until validation. The repository branch operation was forbidden to the assistant, so no remote branch or workflow has been created.

## What changed
R047 freezes the R046 production DSP, host adapter, state handling, and editor. Version/launcher metadata and release packaging were updated. See `Documentation/R046_BUILD_READINESS.md` and `Documentation/R047_RELEASE_VALIDATION.md` for test provenance, and earlier notes for the R030–R045 feature and review history.

Actual Waveform 13 / FL Studio loading, session restoration, CPU use and loudness-matched listening remain acceptance tests. Do not interpret portable tests or the R029 historical Windows receipt as an R047 native build receipt.
