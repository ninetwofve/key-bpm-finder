# Key BPM Finder (VST3, macOS)

Put it on the FL Studio Master. It shows the key (with Camelot code) and BPM of what is playing, or drop an audio
file on its window to analyse the whole file. It never changes your audio.

## Get the plugin (no coding, GitHub builds it for you)
1. github.com > New repository (name: key-bpm-finder, Private is fine) > "uploading an existing file".
2. Drag in everything from this folder EXCEPT the hidden `.github` folder (the `Source`, `tests` folders and
   `CMakeLists.txt`, `install.sh`, `README.md`). Commit.
3. Add file > Create new file. Name it `.github/workflows/build.yml`, paste the contents of that file from this zip, commit.
   The build starts by itself (Actions tab). Wait for the green check (about 10 to 15 minutes).
4. Open the finished run, download the artifact `KeyBpmFinder`. Unzip it twice. You get `Key BPM Finder.vst3`.

## Install (pick one)
- Terminal, one line (replace nothing):
  `cp -R ~/Downloads/"Key BPM Finder.vst3" ~/Library/Audio/Plug-Ins/VST3/ && xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"Key BPM Finder.vst3"`
- Or run `./install.sh` from this folder.
Then in FL Studio: Options > Manage plugins > Find installed plugins, and add "Key BPM Finder" to the Master.

## Notes
- Intel Macs, macOS 10.15 and newer. (Apple Silicon needs `-DCMAKE_OSX_ARCHITECTURES="x86_64;arm64"` in the workflow.)
- Half/double-time BPM readings are shown together on purpose. Key detection can confuse a major key with its relative minor.
- Tests: `g++ -O2 -std=c++17 tests/analyzer_test.cpp -o /tmp/at && /tmp/at`
