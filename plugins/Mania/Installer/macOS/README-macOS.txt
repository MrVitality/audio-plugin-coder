MANIA - macOS TEST BUILD
========================

This is an unsigned test build (not notarised by Apple), for testers only.

Install
1. Unzip.
2. Double-click "Install Mania.command".
   If macOS says it can't be opened: right-click it > Open > Open.
   (Or open Terminal and run:  bash ~/Downloads/Mania-macOS/"Install Mania.command")
3. Ableton Live: Settings > Plug-Ins > Rescan. Mania is an instrument: put it on a MIDI track.

What's inside
- Mania.vst3       VST3 (Ableton Live, Bitwig, Reaper, Cubase ...)
- Mania.component  Audio Unit (Logic, GarageBand, Live)
- Mania.app        Standalone app (needs no DAW)

Works on Apple Silicon and Intel Macs, macOS 10.15 or newer.

If the plug-in still won't load ("damaged" or "can't be verified")
  Open Terminal and run:
    xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Mania.vst3
    xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/Mania.component
  then rescan in your DAW.

Your exports go to ~/Music/Mania/Exports. Favourites and bans are kept in
~/Library/Application Support/Mania.
