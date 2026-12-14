# Infinite for foobar2000

[简体中文](README.zh-CN.md) · [Downloads](https://github.com/SpaceSyt/foo_infinite/releases/latest)

Infinite keeps the playing playlist going with related tracks from your Media Library. It appends regular playlist entries that you can move, remove or undo. No account or extra panel is required.

## Install

| Download | Use |
| --- | --- |
| [foo_infinite.fb2k-component](https://github.com/SpaceSyt/foo_infinite/releases/latest/download/foo_infinite.fb2k-component) | foobar2000 2.x for Windows, both 32-bit and 64-bit |
| [foo_infinite-mac.fb2k-component](https://github.com/SpaceSyt/foo_infinite/releases/latest/download/foo_infinite-mac.fb2k-component) | Experimental universal macOS build for Apple Silicon and Intel |
| [Infinite-Analyzer-Windows.zip](https://github.com/SpaceSyt/foo_infinite/releases/latest/download/Infinite-Analyzer-Windows.zip) | Optional audio analysis on x64 Windows, with either player architecture |

1. In **Preferences → Components → Install**, select the component and restart foobar2000.
2. Add music under **Preferences → Media Library** and play an editable playlist.
3. Choose **Playback → Infinite** or assign the command a keyboard shortcut.

The macOS build is ad-hoc signed and has not been notarized. Core tests and binary checks run on macOS. Playback in the Mac application has not been verified. Use the playback menu on Mac. The toolbar instructions and optional analyzer installer below are for Windows.

### Playback order selector

In the Windows Default UI, right-click the toolbar and add **Playback Order (Infinite)**. It lists the player's playback orders followed by **Infinite**. You can remove the original **Playback Order** toolbar from the same menu. The component leaves existing layouts alone.

Infinite uses Default order internally, so the original selector displays Default. Choosing Default in the extended selector, choosing a different playback order, toggling the menu command off, or exiting foobar2000 ends the session. Already added tracks stay in the playlist.

## How tracks are chosen

With two or fewer tracks left after the current song, Infinite appends up to five more. Browsing another playlist leaves it untouched. Starting playback in a different editable playlist moves recommendations there. Infinite skips locked playlists and leaves the playback queue and Stop After Current alone.

- Artist, genre, label, album and folder matches raise a track's rank. Same-album tracks are welcome.
- Recording IDs, ISRCs, normalized artist and title pairs, and identical audio vectors help identify duplicates. Recognized instrumental and karaoke titles are excluded. An original takes precedence over a matching edit or remix. Inconsistent credits or missing version labels can fool these checks.
- The previous 50 playlist rows are avoided when possible. Small libraries can reuse earlier tracks. Removed recommendations stay excluded for the current playlist session. If nothing is eligible, check **View → Console**.

### Link tracks

Arrange songs in playback order, select them and right-click **Infinite → Always recommend together**. Select any member and choose **Infinite → Unlink tracks** to dissolve the group. Unlink first to change the order or membership.

Groups are saved by file path and subsong index. Moving files can require relinking. A group can extend a batch past five songs. If any member is missing or excluded, Infinite skips the group. Explicit groups may include instrumental tracks. When the playlist ends with the beginning of a group, Infinite can complete it. It never rearranges existing rows or applies fades. Gapless audio depends on the source, decoder and output settings.

## Optional audio analysis

The same component reads a local audio index when available. Unindexed, changed or unsupported tracks use metadata. You can start listening without an index.

1. Extract the analyzer ZIP. From PowerShell in the extracted directory, run `.\Install-Analyzer.ps1`. For a portable installation, pass `-ProfileDir` with the full path of its existing profile directory.
2. The installer needs internet access to fetch uv, a private Python runtime, dependencies and a MusiCNN model. It verifies the uv archive and model against pinned SHA-256 hashes. It does not change system Python.
3. Choose **Library → Analyze audio for Infinite**. Run the command again after adding or editing files. Unchanged tracks are reused. Check **View → Console** for results.

The analyzer samples up to nine seconds near 20%, 50% and 80% of each track and averages 200-dimensional MusiCNN embeddings. Infinite centers these vectors on the library mean, then uses cosine similarity alongside tag matching. Supported local formats include FLAC, WAV, AIFF, MP3, Ogg and Opus where libsndfile can decode them. Subsong entries use tags.

Audio analysis runs locally. The player profile's `foo_infinite_data` directory stores the analyzer, paths, cached vectors, index and error log. Media files are read only.

## Build and test

- On **Windows**, install Visual Studio C++ build tools and extract the [foobar2000 SDK](https://www.foobar2000.org/SDK). Run `.\build.ps1 -SdkRoot <SDK-root>` from PowerShell. The SDK root contains `pfc` and `foobar2000`. The default toolset is v145. Both builds run the selection tests before packaging.
- On **macOS**, run `bash build-mac.sh` with Xcode and Python 3. It downloads the pinned SDK, runs the core tests and builds an ad-hoc signed universal component. The Windows analyzer launcher is excluded.

## License

Project code is [MIT licensed](LICENSE). See [third-party notices](THIRD_PARTY.md) for the SDK, optional runtime and model.
