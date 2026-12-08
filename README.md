# Sample Scout

A one-shot sampler (VST3 / AU instrument, macOS Apple Silicon) that knows what every sample is and what key it's in.

* Scans your sample folders (your SAN DISK `Samples` folder is added automatically) in the background and keeps a saved library
* Detects **type** (kick, snare, clap, hat, cymbal, perc, 808, bass, keys, pad, lead, pluck, synth, vocal, FX, loops), **chords**, the **note** each sample plays and its **key**; key tags in file names (Am, C#min, F# Major...) take priority
* Filters: type, key (or "in song key"), major / minor / single note, length, one-shot / loop, chords, favourites, search, with a live count ("34 samples · BASS · key D · one-shots")
* One-shot vs loop is inferred from the name and folder (loop / one shot / BPM tags), length, whether the length is a whole number of bars, whether the file ends while still sounding, and how many hits it has
* Plays in key: **Song key** mode moves every sample into your song's key (relative major/minor aware), so swapping samples keeps your MIDI part in key; **Keyboard** mode plays the pitch you press
* Auto gain loudness matching, start / end / loop points, ADSR, one-shot or gated playback, octave, fine tune
* Right-click a sample to favourite it, change its type, or show it in Finder

`Tests/SelfTest.cpp` checks note, chord, type and loudness detection against synthetic sounds and the pitch mapping; it runs in CI.
