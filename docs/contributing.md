# Working on Flame

Flame is written in Blood 0.0.30, all of it, and tested on macOS 15 and 26. Blood is young and changes fast. [AGENTS.md](../AGENTS.md) has the one rule and the patterns that have worked.

## Where things are

Start with `src/app/state.blood`, which holds everything Flame knows, and `src/app/hear.blood`, which says what happens for each event.

| Folder | What is in it |
| --- | --- |
| `src/app` | Starting up, the main loop, the state, events and commands |
| `src/welcome` | What you see the first time you open Flame |
| `src/launcher` | The launcher's window: its list, its keys and how it is drawn |
| `src/search` | Turning what you typed into ranked results |
| `src/index` | Finding apps, folders and files, and asking Spotlight |
| `src/browse` | Walking through folders |
| `src/web` | Web addresses, websites and bookmarks |
| `src/answers` | Sums, temperatures, colours and times |
| `src/actions` | What ⌘ K offers, and opening things |
| `src/clipboard` | The history, its encryption, and pasting |
| `src/typing` | Snippets and the emoji menu in other apps |
| `src/windows` | Moving windows |
| `src/settings` | The Settings window |
| `src/drawing` | Colours, fonts, labels, icons and shapes |
| `src/macos` | Every call to macOS |
| `src/tools` | The commands below |

## Commands

| | |
| --- | --- |
| `scripts/test.sh` | The tests, the checker and the linter |
| `scripts/build.sh` | Makes `build/Flame.app` |
| `scripts/ship.sh` | Tests, then installs what you have |
| `scripts/release.sh` | Makes what people download: `Flame.dmg`, `Flame.zip` and their checksums |
| `scripts/pictures.sh <folder>` | Saves a picture of every page and of what every key does, from made-up data. Compare a set from before with one from after |
| `tests/search.sh` | Searches with the built app, before and after Spotlight answers |
| `tests/first-start.sh` | Installs Flame on a fresh Mac and goes through the welcome, with a picture of each step. Only for GitHub's Macs |
| `flame bench`, `flame bench ui` | Measures searching, and the launcher itself |
| `flame race`, `flame rest` | Times Flame against another launcher. [How](speed.md) |
| `flame doctor` | What works in the running app, and what is missing |

`tests/keys` holds the scripts that `flame play` follows. It presses real keys in a hidden launcher, so each one is a test that you can look at. To measure how often the right result comes first:

```sh
flame=build/Flame.app/Contents/MacOS/Flame
"$flame" challenge "$flame" tests/challenge.json --saved
"$flame" challenge "$flame" tests/holdout.json
```

The code that calls macOS has no other automated tests, so try what you changed.

## Versions

The version is in `package.blood`. Raise the last number for fixes and the middle one for features. The build number counts commits.

## Releasing

Raise the version and commit. Then build on the Mac that has the certificate, so that Accessibility survives the update for everybody:

```sh
scripts/release.sh
gh release create v0.12.0 build/release/* --title "Flame 0.12"
```

`install.sh` and the links in the README always take the latest release.

## Signing

Builds are signed for your Mac only, and then macOS can ask for Accessibility again after an update. To avoid that, sign with a certificate of your own. Put its fingerprint from `security find-identity -p codesigning` in `~/Library/Application Support/Flame/signing-identity`, or in `FLAME_SIGN_IDENTITY` for one build.

## Removing Flame

See [Installing Flame](install.md#updating-and-removing).
