# What Flame teaches us about Blood

Blood 0.0.26, macOS 26, Apple Silicon. Measurements are local observations, not comparative benchmarks.

## The decision

Use Blood for a desktop prototype now. Keep the native boundary explicit and the search engine independently testable. For a production decision, first test real text input, Accessibility, window activation, large indexes, crash recovery and signing across OS releases. The biggest user-visible delay in this experiment came from waiting for file metadata. Changing language alone would not fix it.

## Follow one keypress

1. The native field in [Bridge.m](Mac/Bridge.m) signals an edit. The [Blood event loop](launcher.blood) reads the raw text and a case- and accent-folded search key. It starts a cancellable Spotlight lookup and ranks the in-memory catalog immediately.
2. [engine.blood](engine.blood) borrows packed UTF-8 names and offsets and writes the best indices into a bounded mutable slice. No full sort or inter-language call per candidate. Exact matches, prefixes, word starts, substrings and app initials have different scores. Usage is bounded so unrelated high-frequency apps cannot become matches. A chosen path gets priority for that query.
3. [palette.blood](palette.blood) describes the selected row, visible range, preview and footer. [paths.blood](paths.blood) compares matching names from the end of their paths to retain distinguishing ancestors. Native controls handle text editing and icons.
4. Spotlight merges additional results. The top match follows ranking until the user navigates. A test with a weak app match and a late exact folder showed why blindly preserving the first selection can open the wrong thing.

## Which language features earned their place

- **Explicit services.** The [scanner](projects.blood) and [snippet store](snippets.blood) declare filesystem access using `needs`. Their tests supply `std.sys.MemFs` using `provide`. The same read, write, rename and enumeration logic can run without real project files. This is especially useful for code written by agents.
- **Ownership.** Borrowed slices make the ranking loop direct. Blood checks the difference between borrowing, mutating and moving. It does not check the lifetime of AppKit pointers or guarantee that both sides agree on the numeric event protocol. The current native bridge is substantial. The C ABI and macOS permissions remain integration risks.
- **Compile-time generation.** The snippet record derives a JSON codec. It uses a lock and atomic file replacement. The CLI and running app read one format. There is no separate agent server.
- **Incremental tests.** After adding one breadcrumb test, a run selected eight tests, executed two and reused six verdicts. One earlier run passed the relevant tests while `blood check` still rejected an untested CLI path. Run both. The property test also passed 1,000 generated cases with `blood test --seeds 1000`. That flag skips unseeded tests.
- **FFI.** [package.blood](package.blood) grants specific native symbols and links Apple frameworks directly. Blood compiled the executable and the Objective-C bridge in one build. The separate icon generator is a build tool. The language rejected an attempt to call a restricted exported function from ordinary code. Moving to plain Blood helpers removed that coupling.

## Speed and coverage

| Experiment | Result | What it measures |
| --- | --- | --- |
| `flame bench` | 76 µs median, 140 µs p95 | 500 timed rankings of 5,000 synthetic names, after five warmups, top eight. Excludes UI, Spotlight, directory reads and app startup. |
| Native app catalog | 150 apps in 153 ms | One background scan including metadata for ranking. |
| Spotlight plus filtering and sorting | 396 to 537 ms | Four initial searches including one miss. This is why local results render first. |
| Spotlight warm-up | 25,927 paths in 1.89 s | Background metadata fetch for recent items and folders before the project supplement. |
| Filename audit | 4,089 of 4,238 sampled files found via metadata queries | Four local project folders after exclusions. All 149 misses were SQL. Three exact queries also missed. This does not establish why a particular Alfred query failed. |
| Project supplement | 4,496 unique files and directories | All 149 missed SQL files were present. The sample mixed source folders and personal projects. No content indexing. |

The benchmark deliberately reports a narrow cost. Instrument input-to-visible-frame p50/p95 and idle memory over a normal day before claiming parity with Alfred. Test a long-running catalog with deletions, external drives and cloud placeholders. Screen-reader behavior and non-Latin input need dedicated checks.

## References and next experiment

The [Blood team](https://blood-lang.org/) demonstrates service substitution, ownership and shrinking property tests. [Kit Langton's interview](https://news.sulat.com/2026/12/24/kit-langton-blood-interview/) explains the motivation for reusing test results. [OpenCode's skill format](https://opencode.ai/docs/skills/) informed the local agent interface.

[Switchblade](https://github.com/anomalyco/switchblade/blob/HEAD/docs/ARCHITECTURE.md) separates desktop services, native hosts and replayable application behavior. Its [simulation notes](https://github.com/anomalyco/switchblade/blob/HEAD/docs/SIMULATION.md) are a useful model for automating the event scenarios tried here. [Raycast](https://manual.raycast.com/file-search) documents file scopes and noisy generated directories. [Alfred](https://www.alfredapp.com/help/troubleshooting/indexing/) distinguishes search configuration from metadata availability.

In a separate sample, installing the official Blood ui package required an explicit native-code grant and a named callback. Inspecting its window API showed panel focus, positioning, global hotkeys, and text clipboard methods. The experiment did not render a full ui toolkit prototype. A useful next test is to build the same palette using that package and compare input latency, drag and focus behavior, accessibility, text composition and native integration size. Rich pasteboard items and cross-app text replacement still need host access. The current app uses AppKit for these controls.
