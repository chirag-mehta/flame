# What Flame teaches us about Blood

Blood 0.0.26, macOS 26, Apple Silicon. Measurements come from one Mac. Results depend on its catalog, permissions and system load.

## The decision

Use Blood for a desktop prototype now. Keep the native boundary explicit and the search engine independently testable. For a production decision, first test real text input, Accessibility, window activation, large indexes, crash recovery and signing across OS releases. The biggest user-visible delay in this experiment came from waiting for file metadata. Changing language alone would not fix it.

## Follow one keypress

1. The native field in [Bridge.m](Mac/Bridge.m) signals an edit. The [Blood event loop](launcher.blood) reads the raw text and a case- and accent-folded search key. It starts a cancellable Spotlight lookup and ranks the in-memory catalog immediately.
2. [engine.blood](engine.blood) borrows packed UTF-8 names and offsets and writes the best indices into a bounded mutable slice. No full sort or inter-language call per candidate. Exact matches, prefixes, word starts, substrings and app initials have different scores. Usage is bounded so unrelated high-frequency apps cannot become matches. A chosen path gets priority for that query.
3. [palette.blood](palette.blood) describes the selected row, visible range, preview and footer. [paths.blood](paths.blood) compares matching names from the end of their paths to retain distinguishing ancestors. AppKit reuses controls across edits and selection changes while the panel is open. [actions.blood](actions.blood) chooses which actions are available for a result. The host presents the menu and renders file previews with Quick Look.
4. Spotlight merges additional results. The top match follows ranking until the user navigates. A test with a weak app match and a late exact folder showed why blindly preserving the first selection can open the wrong thing.

## Which language features earned their place

- **Explicit services.** The [scanner](projects.blood) and [snippet store](snippets.blood) declare filesystem access using `needs`. Their tests supply `std.sys.MemFs` using `provide`. The same read, write, rename and enumeration logic can run without real project files. This is especially useful for code written by agents.
- **Ownership.** Borrowed slices make the ranking loop direct. Blood checks the difference between borrowing, mutating and moving. It does not check the lifetime of AppKit pointers or guarantee that both sides agree on the numeric event protocol. The current native bridge is substantial. The C ABI and macOS permissions remain integration risks.
- **Compile-time generation.** The snippet record derives a JSON codec. It uses a lock and atomic file replacement. The CLI and running app read one format. There is no separate agent server.
- **Incremental tests.** After adding one breadcrumb test, a run selected eight tests, executed two and reused six verdicts. One earlier run passed the relevant tests while `blood check` still rejected an untested CLI path. Run both. The property test also passed 1,000 generated cases with `blood test --seeds 1000`. That flag skips unseeded tests.
- **FFI.** [package.blood](package.blood) grants specific native symbols and links Apple frameworks directly. Blood compiled the executable and the Objective-C bridge in one build. The separate icon generator is a build tool. The language rejected an attempt to call a restricted exported function from ordinary code. Moving to plain Blood helpers removed that coupling.

## Speed and coverage

### Opening the launcher

| Warm open | Median | p95 |
| --- | ---: | ---: |
| Alfred 5.8.2 | 32.0 ms | 40.5 ms |
| Flame | 46.4 ms | 64.4 ms |

Both apps were running. After a warmup pair, 20 pairs alternated which app opened first. A separate local probe posted each global shortcut with Core Graphics and polled the onscreen window list for the app's first nontransparent panel wider than 300 points and taller than 35 points. It dismissed each with the same shortcut. Alfred opened a 79-point-high search field and Flame a 514-point-high panel. Polling adds overhead. The endpoint says nothing about when the compositor showed the frame, when typing was accepted or when the desired result appeared.

### Updating Flame's results

| Offscreen panel | Earlier median / p95 | Current median / p95 |
| --- | ---: | ---: |
| Local search and panel update | 17.95 / 23.14 ms | 6.71 / 10.97 ms |
| Change selection | 15.20 / 18.20 ms | 0.60 / 0.75 ms |

Run `flame bench ui` with a local build. The [benchmark](bench.blood) warms the real catalog, starts with empty query preferences, then rotates through ten inputs including `chat`, `assets football` and `displays`. After ten warmups, the current run measured 100 edits and 80 moves from the first to the second result across 30,750 catalog entries. Times start at programmatic input or selection change and include Blood ranking for edits, AppKit layout and a Core Animation flush. They exclude physical key delivery, onscreen presentation and asynchronous Spotlight results. Reusing controls and moving Spotlight work off the main thread reduced the cost. These numbers cannot be compared directly to launcher opening time.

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

1. Run `./test.sh` for Blood and native checks. The 30,000-entry test puts a user folder last behind 5,000 duplicate names. Tests also cover remembered choices, generated files, reversed terms, app ranking and incomplete folder scans.
2. Run `./build.sh && tests/search.sh`. This launches the built executable through a symlink with a temporary configuration. It checks five queries before and after Spotlight, including a selected folder, 40 competing paths, a missing root and a nested SQL file.
3. Verify the installed app separately. A terminal can have access to more locations than a Finder-launched app. Save a folder with Command Shift F. Try its name alone, both orders of the parent and name, partial words and a slash. Check the location on the first row, move down and let Spotlight finish. The selection should stay on the same path if it remains in the results.
4. On the test Mac, the installed app originally missed the target in all three visible searches. After the fix, a separate Launch Services run of the installed executable ranked the saved folder first for six variants, both locally and after Spotlight. That check ran while folder access was pending. It did not exercise opening the folder or reading its contents.

The next comparison should time the same queries from keypress to the first visible correct result in both launchers. Measure memory over a normal day. Test a long-running catalog with deletions, external drives and cloud placeholders. Screen-reader behavior and non-Latin input need dedicated checks.

## References and next experiment

The [Blood team](https://blood-lang.org/) demonstrates service substitution, ownership and shrinking property tests. [Kit Langton's interview](https://news.sulat.com/2026/12/24/kit-langton-blood-interview/) explains the motivation for reusing test results. [OpenCode's skill format](https://opencode.ai/docs/skills/) informed the local agent interface.

[Switchblade](https://github.com/anomalyco/switchblade/blob/HEAD/docs/ARCHITECTURE.md) separates desktop services, native hosts and replayable application behavior. Its [simulation notes](https://github.com/anomalyco/switchblade/blob/HEAD/docs/SIMULATION.md) are a useful model for automating the event scenarios tried here. [Raycast](https://manual.raycast.com/file-search) documents file scopes and noisy generated directories. [Alfred](https://www.alfredapp.com/help/troubleshooting/indexing/) distinguishes search configuration from metadata availability.

In a separate sample, installing the official Blood ui package required an explicit native-code grant and a named callback. Inspecting its window API showed panel focus, positioning, global hotkeys, and text clipboard methods. The experiment did not render a full ui toolkit prototype. A useful next test is to build the same palette using that package and compare input latency, drag and focus behavior, accessibility, text composition and native integration size. Rich pasteboard items and cross-app text replacement still need host access. The current app uses AppKit for these controls.
