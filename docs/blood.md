# What Flame teaches us about Blood

Blood 0.0.26, macOS 26, Apple Silicon. Measurements come from one Mac. Results depend on its catalog, permissions and system load.

## The decision

Use Blood for a desktop prototype now. Keep the native boundary explicit and the search engine independently testable. For a production decision, first test real text input, Accessibility, window activation, large indexes, crash recovery and signing across OS releases. The biggest user-visible delay in this experiment came from waiting for file metadata. Changing language alone would not fix it.

## Follow one keypress

1. The search field in [window.blood](../src/launcher/window.blood) signals an edit. The [event loop](../src/app/launch.blood) reads the raw text and a case- and accent-folded search key. It starts a cancellable Spotlight lookup and ranks the in-memory catalog immediately.
2. [rank.blood](../src/search/rank.blood) borrows packed UTF-8 names and offsets and writes the best indices into a bounded mutable slice. No full sort or inter-language call per candidate. Exact matches, prefixes, word starts, substrings and app initials have different scores. Usage is bounded so unrelated high-frequency apps cannot become matches. A chosen path gets priority for that query.
3. [draw.blood](../src/launcher/draw.blood) describes the selected row, visible range, preview and footer. [breadcrumbs.blood](../src/browse/breadcrumbs.blood) compares matching names from the end of their paths to retain distinguishing ancestors. [paper.blood](../src/drawing/paper.blood) turns those calls into AppKit views and reuses them across edits and selection changes while the panel is open. [actions.blood](../src/actions/actions.blood) chooses which actions are available for a result and draws their panel. File previews come from Quick Look.
4. Spotlight merges additional results. The top match follows ranking until the user navigates. A test with a weak app match and a late exact folder showed why blindly preserving the first selection can open the wrong thing.

## Which language features earned their place

- **Explicit services.** The [scanner](../src/index/scan.blood) and [snippet store](../src/typing/snippets.blood) declare filesystem access using `needs`. Their tests supply `std.sys.MemFs` using `provide`. The same read, write, rename and enumeration logic can run without real project files. This is especially useful for code written by agents.
- **Ownership.** Borrowed slices make the ranking loop direct. Blood checks the difference between borrowing, mutating and moving. It does not check the lifetime of AppKit pointers. The C ABI and macOS permissions remain integration risks.
- **Compile-time generation.** The snippet record derives a JSON codec. It uses a lock and atomic file replacement. The CLI and running app read one format. There is no separate agent server.
- **Incremental tests.** After adding one breadcrumb test, a run selected eight tests, executed two and reused six verdicts. One earlier run passed the relevant tests while `blood check` still rejected an untested CLI path. Run both. The property test also passed 1,000 generated cases with `blood test --seeds 1000`. That flag skips unseeded tests.
- **FFI.** [package.blood](../package.blood) grants specific native symbols and links Apple frameworks directly. Blood sends Objective-C messages itself, makes classes and blocks, and takes calls back on any thread. Flame began with an Objective-C bridge and lost it piece by piece, so [mac.blood](../src/macos/mac.blood) now calls macOS alone. Blood can't check a foreign signature, so each one is copied from Apple's headers, and each piece ran next to the Objective-C it replaced before that was deleted. The language rejected an attempt to call a restricted exported function from ordinary code. Moving to plain Blood helpers removed that coupling.

## Speed and coverage

### Search quality

The [50-query suite](../tests/challenge.json) was frozen before tuning. It includes synthetic paths, duplicate names, short fragments, typos, installed apps and Mac settings. The [runner](../src/tools/challenge.blood) creates temporary files under a fresh home directory. With `--saved`, it adds one shared ancestor for the entire fixture. The real Mac app list and Spotlight catalog contribute competing results. Scores vary with the host. Each cell counts queries whose expected result was in the first three after Spotlight settled.

| Suite | Earlier build (7f5eeea) | First evaluation of new ranking | After follow-up tuning |
| --- | ---: | ---: | ---: |
| 50 queries, no saved folder | 10 | 47 | 47 |
| 50 queries, common folder saved | 31 | 50 | 50 |
| 32 new queries, common folder saved | 22 | 27 | 30 |

The no-setup run reduced misses from 40 to 3. The old build could not discover most temporary files, so this mainly measures discovery. The new build put 43 targets first without setup and 46 first with the common folder saved. Only the first evaluation on the separate [32-query holdout](../tests/holdout.json) was blind. Misses fell from 10 to 5. After seeing those results we extended typo matching to later words and normalized accented parent names. Two settings queries still missed. None of these are head-to-head relevance measurements against Alfred.

### Opening the launcher before the panel changes

| Warm open | Median | p95 |
| --- | ---: | ---: |
| Alfred 5.8.2 | 32.0 ms | 40.5 ms |
| Flame | 46.4 ms | 64.4 ms |

Both apps were running. After a warmup pair, 20 pairs alternated which app opened first. A separate local probe posted each global shortcut with Core Graphics and polled the onscreen window list for the app's first nontransparent panel wider than 300 points and taller than 35 points. It dismissed each with the same shortcut. Alfred opened a 79-point-high search field and Flame a 514-point-high panel. Polling adds overhead. The endpoint says nothing about when the compositor showed the frame, when typing was accepted or when the desired result appeared.

The table predates the switch to a nonactivating panel and removal of its opening animation. A repeat interrupted during use was discarded.

### Updating Flame's results

The same offscreen test ran once on each build, with 100 edits and 90 selection changes after warmup. The catalog changed by one entry between runs. Edits stayed near 6.5 ms. Moving selection took about 0.6 ms longer at the median. Small differences can vary between runs.

| Build | Entries | Edit median / p95 | Selection median / p95 |
| --- | ---: | ---: | ---: |
| 84aa54c | 42,936 | 6.56 / 9.99 ms | 0.51 / 1.40 ms |
| Redesigned panel | 42,937 | 6.50 / 8.71 ms | 1.11 / 1.66 ms |

The clipboard preserves the original image data for paste. [pictures.blood](../src/clipboard/pictures.blood) uses ImageIO off the main thread to decode small copies for rows and a separate copy sized for the selected preview. A local stress test rendered eight rows with the same 5120 × 2880 PNG. Peak process memory dropped from 541 MiB with full-size images to 129 MiB with 64-pixel thumbnails. This was a single synthetic run during development and measured thumbnails only.

The first launcher window without Objective-C took 7.0 ms for an edit and 1.6 ms for a selection, against 4.9 and 0.7 ms with it. Almost all of the difference was `dlsym`, which found Apple's named constants again for every line of text. Now [values.blood](../src/macos/values.blood) keeps each one after its first use. In a run side by side with 38,354 entries, that brought it to 4.8 and 0.65 ms.

#### Earlier versions

| Offscreen panel | Earlier median / p95 | Prior median / p95 |
| --- | ---: | ---: |
| Local search and panel update | 17.95 / 23.14 ms | 6.71 / 10.97 ms |
| Change selection | 15.20 / 18.20 ms | 0.60 / 0.75 ms |

Run `flame bench ui` with a local build. The [benchmark](../src/tools/bench.blood) warms the real catalog, starts with empty query preferences, then rotates through ten inputs including `chat`, `assets football` and `displays`. After ten warmups, the prior run measured 100 edits and 80 moves from the first to the second result across 30,750 catalog entries. Times start at programmatic input or selection change and include Blood ranking for edits, AppKit layout and a Core Animation flush. They exclude physical key delivery, onscreen presentation and asynchronous Spotlight results. Reusing controls and moving Spotlight work off the main thread reduced the cost. These numbers cannot be compared directly to launcher opening time.

The revised search with 42,934 entries took 7.09 ms median and 11.04 ms p95 over 100 edits, and 0.60 ms median and 1.48 ms p95 over 90 selection moves. This was measured before adding the Settings entry. A larger catalog held roughly the same update time. Live Spotlight searches can still take hundreds of milliseconds.

### Clipboard across launches

[Blood](../src/clipboard/history.blood) owns the ordered list, filtering and age cutoff. The same cutoff applies at startup and while running. [archive.blood](../src/clipboard/archive.blood) serializes writes, reads and removal on a background queue using SQLite. The queue owns the open database and its keys in a shared box, and each job reports back to the launcher as an event with a value. [watch.blood](../src/clipboard/watch.blood) notices what you copy, [paste.blood](../src/clipboard/paste.blood) pastes, and [open.blood](../src/actions/open.blood) opens what you choose. Each record has a timestamp ID in microseconds. Only the small encrypted summary needs to be opened to populate search. The full payload preserves every type on each pasteboard item. A cache miss for a preview starts an asynchronous load. A paste waits for the original data. Removing an item or clearing the list also evicts cached representations. An in-flight save cannot repopulate a cleared list.

[encryption.blood](../src/clipboard/encryption.blood) uses Apple Security's [key encryption APIs](https://developer.apple.com/documentation/security/using-keys-for-encryption) with ECIES and AES-GCM. The key lives in a file with 0600 permissions. It used to live in the login Keychain, which ties access to the exact build when an app has no Apple team ID, so every update locked the history. A stable local certificate fixes Accessibility but not this.

### Snippets as you type

[triggers.blood](../src/typing/triggers.blood) decides when a trigger is complete. macOS calls [keyboard.blood](../src/typing/keyboard.blood) for every key, on a thread of its own, straight into a Blood function marked `@c_fn`. The state it shares with the main loop sits in a `std.hot` box behind an unfair lock. A box that is empty or busy is an answer and not a trap, so the key goes on to the app whatever happens. [caret.blood](../src/typing/caret.blood) asks the app where the caret is on a queue of its own, because a busy app answers late and typing must not wait.

macOS sometimes wants an object of yours to call. [blocks.blood](../src/macos/blocks.blood) makes those classes while Flame runs: `own_class` pairs a method's name with the address of a Blood function. The menu's window and the object that lends your snippet to the clipboard are both made this way.

A few things about being called from C were not obvious. The symbol must be listed in [package.blood](../package.blood). The function can only be called from C, `main` or the body of a test, so it is a thin wrapper around a private function that tests call. macOS drains what Blood borrowed only on threads it runs itself, so every callback on another thread opens and closes a pool of its own.

Flame first tried to read the text around the caret through Accessibility. Editors such as Cursor and browsers such as Aside don't expose it reliably, so expansion failed there. Watching the keys instead needs nothing from the app. Ordering is the hard part: the last key of a trigger is held until the replacement is ready, and later keys queue behind it.

### Settings and native controls

[pages.blood](../src/settings/pages.blood) owns the pages, layout, editor state and save flow. The same [snippet store](../src/typing/snippets.blood) handles CLI and UI edits under a lock. Tests provide an in-memory filesystem to reproduce a stale edit without touching real snippets. [window.blood](../src/settings/window.blood) makes the window from AppKit's standard controls, which bring text editing, focus and undo with them. [keys.blood](../src/settings/keys.blood) looks at each key before AppKit does, so it can record a shortcut. [shortcuts.blood](../src/app/shortcuts.blood) holds a new shortcut before it lets go of the old one, and [move.blood](../src/windows/move.blood) moves windows, both by calling macOS directly.

### Search and indexing

| Experiment | Result | What it measures |
| --- | --- | --- |
| `flame bench` | 72 µs median, 140 µs p95 | 500 timed rankings of 5,000 synthetic names, after five warmups, top eight. Excludes UI, Spotlight, directory reads and app startup. |
| Native app catalog | 150 apps in 153 ms | One background scan including metadata for ranking. |
| Initial substring search plus filtering and sorting | 396 to 537 ms | Four initial searches including one miss. This is why local results render first. |
| Earlier prefix-only fast path | 95.8, 109.8, 580.1 and 90.7 ms | Same sequence of `assets`, `saf`, a miss and `assets`. The prefix pass returned 42 and 57 paths versus 114 and 380 with substring search. The miss paid for both passes. |
| Combined prefix and substring search | 580, 607, 522 and 566 ms | Same queries, measured through both passes. The two successful queries now include 114 and 380 total matches again. The UI can display local and prefix results before the second pass finishes. |
| Spotlight warm-up | 25,927 paths in 1.89 s | Background metadata fetch for recent items and folders before the project supplement. |
| Filename audit | 4,089 of 4,238 sampled files found via metadata queries | Four local project folders after exclusions. All 149 misses were SQL. Three exact queries also missed. This does not establish why a particular Alfred query failed. |
| Project supplement | 4,496 unique files and directories | All 149 missed SQL files were present. The sample mixed source folders and personal projects. No content indexing. |

### Search regression checks

1. Run `scripts/test.sh` for the Blood checks. The 30,000-entry test puts a user folder last behind 5,000 duplicate names. Tests also cover remembered choices, generated files, reversed terms, app ranking and incomplete folder scans.
2. Run `scripts/build.sh && tests/search.sh`. This launches the built executable through a symlink with a temporary configuration. It checks five queries before and after Spotlight, including a selected folder, 40 competing paths, a missing root and a nested SQL file.
3. Verify the installed app separately. A terminal can have access to more locations than a Finder-launched app. Save a folder with Command Shift F. Try its name alone, both orders of the parent and name, partial words and a slash. Check the location on the first row, move down and let Spotlight finish. The selection should stay on the same path if it remains in the results.
4. On the test Mac, the installed app originally missed the target in all three visible searches. After the fix, a separate Launch Services run of the installed executable ranked the saved folder first for six variants, both locally and after Spotlight. That check ran while folder access was pending. It did not exercise opening the folder or reading its contents.

The next comparison should time the same queries from keypress to the first visible correct result in both launchers. Measure memory over a normal day. Test a long-running catalog with deletions, external drives and cloud placeholders. Screen-reader behavior and non-Latin input need dedicated checks.

## References and next experiment

The [Blood team](https://blood-lang.org/) demonstrates service substitution, ownership and shrinking property tests. [Kit Langton's interview](https://news.sulat.com/2026/12/24/kit-langton-blood-interview/) explains the motivation for reusing test results. [OpenCode's skill format](https://opencode.ai/docs/skills/) informed the local agent interface.

[Switchblade](https://github.com/anomalyco/switchblade/blob/HEAD/docs/ARCHITECTURE.md) separates desktop services, native hosts and replayable application behavior. Its [simulation notes](https://github.com/anomalyco/switchblade/blob/HEAD/docs/SIMULATION.md) are a useful model for automating the event scenarios tried here. [Raycast](https://manual.raycast.com/file-search) documents file scopes and noisy generated directories. [Alfred](https://www.alfredapp.com/help/troubleshooting/indexing/) distinguishes search configuration from metadata availability.

In a separate sample, installing the official Blood ui package required an explicit native-code grant and a named callback. Inspecting its window API showed panel focus, positioning, global hotkeys, and text clipboard methods. The experiment did not render a full ui toolkit prototype. A useful next test is to build the same palette using that package and compare input latency, drag and focus behavior, accessibility, text composition and native integration size. Rich pasteboard items and cross-app text replacement still need host access. The current app uses AppKit for these controls.
