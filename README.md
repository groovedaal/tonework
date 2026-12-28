# Tonework

An instrument for samples, multisamples, an 8-pad kit and granular synthesis, with effects, modulation and a step sequencer. It is inspired by the ideas in the Elektron Tonverk, with its own code, design and sounds. It is not affiliated with Elektron. By Groovedaal.

## Install on a Mac (Ableton Live 12)

1. Install Apple's command line tools: `xcode-select --install`
2. Install CMake (with Homebrew, or from cmake.org): `brew install cmake`
3. In Terminal, type `bash ` (with the space), drag `install-mac.sh` in and press Return. The first run downloads JUCE and takes a few minutes.
4. In Live, open Settings > Plug-ins, turn on the system VST3 folders and rescan.

## Install on an iPad

iPadOS does not load VST plugins. The iPad version is an AUv3, meant for Logic Pro, AUM, Cubasis, Drambo, Loopy Pro and other AUv3 hosts.

1. Install Xcode and add your Apple ID in Xcode > Settings > Accounts.
2. Connect the iPad and turn on Settings > Privacy & Security > Developer Mode.
3. Run `bash open-ipad.sh YOUR_TEAM com.yourname.tonework`. The team is a 10-character code; you can also leave it out and pick it in Xcode, under Signing & Capabilities for both targets (Standalone and AUv3).
4. In Xcode, choose the `Tonework_Standalone` scheme and your iPad as the destination, then press Run. The AUv3 is installed inside the app.

With a free Apple ID the app expires after 7 days and has to be run from Xcode again. With a developer account it lasts a year.

## Quick start

- **Source**: Sample, Multi, Kit or Grain. Drop audio on the waveform or use the Sounds button. In Multi, drop a folder of files with the note in each name (`Piano C3 v100.wav`). C3 is note 60, as in Live. The kit runs from C1 to G1.
- **Controls**: drag to move, double-tap to reset, Shift for fine adjustment, right-click to type a value.
- **Warmth** (top right): a tape-like stage on the whole output. It rounds peaks, thickens the lows and softens the top.
- **Drift** (Amp): how much each note differs in tuning, tone, level and position. At 0 % every note is identical.
- **Sequence**: tap a step to turn it on. Hold it to edit it; while a step is being edited, any control you move is locked on that step only (blue square) and the keys you play become its notes.
- **Generate**: makes music on its own, in the pattern's steps. Notes writes the melody over your rhythm, Beats writes the rhythm, Steps varies what you have, and All does everything. Density sets how full it is and Change how many steps are new on each pass (0 % repeats, 100 % never does). New idea starts over; Write to pattern keeps what you hear so you can edit it. The same seed always plays the same, so a bounce matches what you heard.
- **Sequencer modes**: Transport follows Live. Key held triggers it and transposes by the note you hold. Play runs it without Live playing.
- **Project**: samples are stored compressed inside the project up to 96 MB. Above that, only the path is stored.

## Sounds

Upright piano, strings, vibraphone, kalimba, pipe organ, FM piano, harp, double bass, wine glass, cellos, bass recorder, wind chimes and both percussion kits are recordings from the Versilian Community Sample Library (VCSL) and VSCO 2 Community Edition, published by Versilian Studios under CC0 1.0 (public domain: free to use, sell and redistribute). Analog Poly and Analog Bass are synthesised for Tonework.

`Tools/build_sounds.py` rebuilds `Resources/Sounds` from clones of the two libraries.

## Known limitations

- One instance is one track: the Tonverk has 8, plus 4 buses. In Live, use one instance per track.
- No live sampling or autosampling.
- No sample slicing.

## Tests

    cmake -S . -B build -DTW_TESTS=ON && cmake --build build --target ToneworkTests

Run `ToneworkTests <folder>` to render the presets and interface into a folder.

## Web version

`Web/` is the same engine compiled to WebAssembly. `Web/build.sh` rebuilds `engine.js`; `ToneworkTests Web web` regenerates `data.js` and `Web/sounds/`, one script per sound so that the page only downloads what it plays.

## Licences

Uses JUCE 9, which is dual-licensed: AGPLv3 or JUCE's commercial licence. Personal use needs nothing; before distributing or selling it, choose one of the two (https://juce.com/get-juce/). The FifteenTwenty typeface, by Stewart C. Russell, is dual-licensed CC0 and WTFPL (stated inside each file).

## Look

Where things go and what they are made of are separate, so the look can change without touching the interface.

- Plugin: `Source/Finish.h` lists what a finish must draw (caps, knobs, display, keys, chassis, type). `Source/Finish.cpp` holds the current one, Halftone: one cold colour, orange for whatever is under the pointer or the finger, and knobs, waveforms and lit edges printed in dots by `Source/Halftone.h`. Each printed picture is kept until what it shows changes. Another look is one more class returned by `finish()`. Colours and type sizes come from `Source/Tokens.h`, copied from the design system.
- Web: `Web/index.html` has the structure and `Web/finish.css` the finish; `Web/halftone.js` prints the dots with WebGL2, and plain shapes replace them where it is missing. `Tools/build_finish.py <design-system folder> halftone` writes both from the design system and `Tools/finish-halftone.css`.
