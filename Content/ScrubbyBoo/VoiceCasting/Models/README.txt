ScrubbyBooGame — Local Whisper Models Directory

This directory stores local GGML Whisper model files (`ggml-base-q5_1.bin`, `ggml-small-q5_1.bin`).
Binary `.bin` model files are `.gitignore`d to keep Git lightweight.

After pulling `main`, run this command once from the repository root to build the local Whisper DLL
and download the model files into this folder:

    powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\SetupWhisper.ps1
