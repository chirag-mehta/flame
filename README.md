# Flame

A keyboard launcher for Apple Silicon Macs and a working [Blood desktop experiment](BLOOD.md). Blood owns the executable, interaction model, layout, search, snippets and project scanner. The Objective-C host in Mac/ connects those to AppKit and macOS. There is no Swift.

## Use it

| Shortcut | Action |
| --- | --- |
| Control Option Space | Show or hide search |
| Control Option V | Show clipboard history |
| Tab / Shift Tab | Cycle through search, clipboard and snippets |
| Up / Down | Change selection |
| Return / Command 1 through 8 | Open or paste a visible result |
| Command R | Reveal a file or application in Finder |
| Command Return | Search Google in the default browser |
| Escape | Dismiss |

The menu bar flame lists registered shortcuts. A missing shortcut label indicates that registration failed. Use the menu if another launcher owns a shortcut. Run the application after login to start it.

Search for an app, a filename or one of the 30 [System Settings panes](settings.blood). Try `Displays`. For a common name like `assets`, add part of the parent path, as in `assets football`. Hover a file for its full location. Search shows up to 32 matches, eight at a time. Return on an unmatched search opens Google after Spotlight finishes. An early Return while the list is empty waits for results.

The home list uses macOS usage and recency estimates, app activations and launches through Flame. Choosing a result teaches Flame to prefer that path for the same query. Successful local choices, including the query and path, and usage counts persist in the app's local preferences. Web searches and clipboard history are not saved there.

## Clipboard and snippets

Allow pasteboard access if macOS asks. Use the menu bar to pause or clear history. New copies are captured every 350 ms, so rapid successive copies can be missed. The session keeps up to 80 items, 64 MiB of representations, and roughly 24 hours. Rich formats and images are restored together. The receiving app chooses the format. A preview can show plain text even when the restored item has HTML. Concealed and transient types are skipped. Unmarked sensitive data can still be captured.

Select **Enable Accessibility** in the menu and grant Flame access in System Settings for automatic paste and expansion. Otherwise selecting a clip or snippet copies it for manual paste. Expansion needs a text control that supports macOS Accessibility text ranges and replacement. It avoids secure input and checks the selected text before replacing it. Unsupported editors can use the snippets list.

With snippets configured and permission granted, a global key monitor schedules a check of up to 50 preceding characters at the caret. Flame does not write typed text to a log. Snippets are plain text in ~/Library/Application Support/Flame/snippets.json. Keep secrets out of them.

```sh
flame snippet set :linkedin 'https://www.linkedin.com/in/your-handle/'
flame snippet list
flame snippet remove :linkedin
```

The [agent skill](skills/flame/SKILL.md) lets a local AI app call these commands. Keys are case sensitive, trigger immediately, and cannot be prefixes of other keys. List prints only keys.

## Indexing

Flame reads Spotlight metadata for home-folder directories and recently used items, then asks Spotlight for up to 2,000 candidates for the first word of a live query. The background index also reads a local roots.txt file beside snippets.json. Add one absolute directory per line to cover projects that Spotlight misses. There are no preset personal paths in the repo. Scanning reads names, skips hidden paths, symlinks and [common build and dependency folders](projects.blood), and stops at 50,000 entries across all roots. The catalog refreshes every five minutes. Restart for immediate refresh. The live Spotlight search can still surface some build output.

## Build

Tested on macOS 26 with Xcode and Blood 0.0.26. Install Blood from [Anomaly](https://github.com/anomalyco/blood). Blood is pre-alpha and syntax can change.

```sh
./test.sh
./build.sh
open build/Flame.app
build/Flame.app/Contents/MacOS/Flame bench
```

The host checks use a private pasteboard and a real macOS Spotlight index. Use `blood test` for isolated logic tests. The build is ad hoc signed for local use. Quit the running copy before replacing it. Rebuilding can require granting Accessibility again.

For a first installation, copy build/Flame.app to ~/Applications and link its Contents/MacOS/Flame executable as ~/.local/bin/flame. Link skills/flame into ~/.agents/skills for compatible agents. With the app running, `flame search Chat` opens a query via a local distributed notification. Do not use that command for private text.
