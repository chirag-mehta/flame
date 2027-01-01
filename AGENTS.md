# Working on Flame

Flame is a macOS launcher, and a way to learn how far [Blood](https://github.com/anomalyco/blood) goes on the desktop.

## The one rule

**Write everything in Blood.** No Objective-C, C, Swift or anything else, also when macOS seems to ask for it. Blood can call any macOS function, send any Objective-C message, make classes and blocks, and take calls back.

Flame began with an Objective-C bridge. The last of it went on 31 December 2026, and nothing has needed it since.

## Read the rest with care

Everything below is a suggestion. It was tried with Blood 0.0.26 and 0.0.30 around the end of 2026.

Blood is very new and changes fast, with a release every day or two and no promise that old code keeps working. A pattern here may already have a better replacement, or be wrong. So don't copy these as they are. Look up how it is done today, think about what fits the problem in front of you, and make up something better when you can. Then update this file.

A good start:

- `blood --version` and `blood update --check` say how far this file is behind.
- `blood guide list` shows the guides for the version you have. When they disagree with this file, believe the guides.
- After an upgrade, `UPGRADE.md` and `api-diff.txt` in `~/.blood/toolchains/v*/share/migrations/` say what changed.
- A small test answers a language question faster than a guess does.

## Patterns that have worked

**One place owns the state.** `State` in `src/app/state.blood` holds it, and only the main loop changes it. A callback calls `deliver` with an `Event` and returns. Threads stay simple, and Blood has no mutable globals anyway.

**Everything that can happen has a name.** `Event` in `src/app/events.blood` lists what reaches the main loop and carries its values, and `hear` answers each one. `Command` in `src/app/commands.blood` lists what you can ask for. Keys, buttons and menus all name a command, and `obey` does it. So the whole app can be read from two `match`es.

**A file has one job, and its first line says it.** The folders follow what Flame does, not what kind of code it is. Names are shared by every file, so say what a thing is and not where it lives.

**Decisions stay apart from macOS.** Ranking, typing, layout and sums are plain functions with tests beside them. The code that calls macOS is thin.

**Functions say what they use.** With `needs { std.sys.Fs }` in the signature, a test can provide `std.sys.MemFs` and never touch a real file.

**Declarations come from Apple's headers.** Blood can't check them. A wrong type compiles and then breaks at random. The headers are under `xcrun --show-sdk-path`.

**Nullable means `Option`.** Objective-C ignores a message to nothing. Blood stops the app.

**What you need later, you keep.** What macOS returns lasts until the next event. `Mac.keep` holds on to it and `Mac.drop` lets go. `Mac.new` and `Mac.alloc` return something you already hold.

**Callbacks are thin.** `@c_fn("flame_x")` gives a function a name that macOS can call, and `@c_symbol("flame_x")` gives you its address. The callback calls a normal function that a test can call too. Away from the main thread, it opens and closes its own pool.

**Classes are made while Flame runs.** `own_class` in `src/macos/blocks.blood` takes a name, a parent and pairs of method and function. `block` and `block_with` make blocks by hand. Blood also has a typed `@objc_block`, which Flame hasn't tried and which may be better.

**A type can have methods.** `pub fn Paper.label(p: Paper, …)` is called as `on.label(…)`. Other files only see them if both the type and the method aren't `priv`.

**Do the work before somebody waits for it.** Flame draws its first list while it is closed, so opening only has to show a window. That brought opening from 55 to 22 ms, which no faster drawing would have done.

**Ask Spotlight for little.** A word of one or two letters matches tens of thousands of files and keeps Spotlight busy for seconds after Flame stopped listening. `narrows` in `src/index/spotlight.blood` decides which words are worth asking for.

**Measure what you draw.** `flame bench ui` found a slowdown that no picture showed: `constant` looked each name up with `dlsym`, again and again. It remembers them now.

**Hidden windows stay out of the way.** `flame play` and `flame screenshots` draw a real launcher that nobody sees. Its window refuses the keyboard, or it would catch what someone is typing elsewhere. It only shows the made-up data in `src/tools/demo.blood`.

**Traps are for bugs, not for input.** Blood stops on overflow, a bad index, division by zero and a cut through the middle of a character. Check first where a value comes from outside.

**Old and new run side by side.** When replacing something, take both versions through the same steps and compare what they show and do. `scripts/pictures.sh` saves a picture of every page and of what every key does, so a folder from before and one from after can be compared file by file. `NSZombieEnabled=YES` finds objects that were let go too early.

## Open questions

- Blood has its own window and drawing package, `pkg/ui`. Flame uses AppKit through `src/macos/mac.blood`. Would `pkg/ui` do for a launcher now?
- `src/macos/mac.blood` is one long list of declarations. Is there a way to generate or check them?

## Finding your way

[docs/contributing.md](docs/contributing.md) has the folders and the commands, and [docs/speed.md](docs/speed.md) how Flame is timed. Start with `src/app/state.blood` and `src/app/hear.blood`. The README's pictures and the film come from `film/`, and the film from `film/script.md`.

The look is solid near-black, bright text, a deep red chosen row and strong contrast. It is keyboard first, with little text.

## Worth reading

- [docs/blood.md](docs/blood.md) is the longer story of this app, with measurements.
- `blood guide ffi`, `traps`, `effects`, `ownership`, `testing` and `style`.
- `~/.blood/toolchains/v*/share/skill/` has examples, and the whole standard library as signatures in `std.sig`.
- [Blood's repository and releases](https://github.com/anomalyco/blood/releases).
- [bloodcast](https://github.com/Noelithub77/bloodcast), another launcher in Blood, for three systems. Its licence is GPL-3.0, so take ideas and not code.
- [Apple's AppKit reference](https://developer.apple.com/documentation/appkit) says what each call does. The headers say what may be nothing.
