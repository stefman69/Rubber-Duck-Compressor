# Cloud build agreement

The tracked plugin/ tree is now the primary source. The original R025 ZIP is retained as a baseline. Future revisions edit tracked files, preserving plugin IDs, DSP tests, native resource registration and Windows editor smoke validation. The Windows workflow runs BUILD.py --no-install and uploads the complete VST3 bundle and diagnostic logs. The initial Windows run 47016892742 passed all 17 C++ tests but failed in iPlug2 CMake path parsing; the import changes only BUILD.py and CMakeLists.txt, with no DSP or UI changes. Native compilation remains to be verified.
