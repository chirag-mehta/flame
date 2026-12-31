# Flame

A keyboard launcher for Apple Silicon Macs and a working [Blood desktop experiment](BLOOD.md). Blood owns the executable, interaction model, layout, search, snippets and project scanner. Flame is on its way to being all Blood: [mac.blood](mac.blood) calls macOS directly, and Mac/ holds the Objective-C that hasn't moved yet. There is no Swift.

## Use it

| Shortcut | Action |
| --- | --- |
| Command Space | Show or hide search (default) |
| Option Command C | Show clipboard history (default) |
| Command , | Open Flame Settings |
| Right Arrow | Browse the selected folder when the caret is at the end |
| Left Arrow or Backspace | Go back at a trailing slash |
| Tab / Shift Tab | Cycle through search, clipboard, snippets and emoji |
| Up / Down | Change selection |
| Return / Command 1 through 8 | Open or paste a visible result |
| Command K | Show everything you can do with the selected result. Type to filter, or press the keys shown beside an action |
| Command Y | Toggle a file preview with Quick Look |
| Command Shift C | Copy the file or application path |
| Command Shift F | Add a folder to search |
| Shift Return | Use a clipboard item's plain text when available |
| Command K, then Command H, Option Command R, Command Delete or Option Command Delete | Hide, restart, quit or force quit the selected app while it is running |
| Command Return or Command R | Show the selected file, folder or app in Finder |
| Option Return | Search Google from search, even with a local match |
| Command C | Copy selected text, or copy a clip, snippet or emoji without pasting |
| : | Find a snippet by its trigger or an emoji by its name |
| > | Run a command in Ghostty, or in Terminal without it |
| Command N | Create a snippet from the snippets tab |
| Hold Command | Show ⌘1 through ⌘8 and shortcuts for this selection |
| Escape | Close the preview, go back through visited folders, then dismiss |

Return acts on the red row. In clipboard history, it pastes into the app you came from. If macOS has not granted paste access, the footer says **Copy**. Press Command V in the destination to paste manually.

If Spotlight owns Command Space, press Return on Flame’s setup screen and turn off **Show Spotlight search**. Flame retries automatically. While its default keys are busy, Flame tries Control Option Space for search and Control Option V for clipboard history. Custom shortcuts stay in place.

### Settings

Press Command-comma inside Flame, search for `Flame Settings`, or choose **Settings** from the menu bar flame. In Settings, use Command 1, 2 or 3 for General, Snippets or Access.

- **General** opens Flame at login, which is on by default. It then starts quietly in the menu bar. Turn it off here or in **System Settings → General → Login Items** and it stays off. The same page lets you record a new key combination for search or clipboard history. Include Control, Option or Command with a letter, number or Space. Escape cancels recording. Reset restores the default. If macOS rejects a shortcut, Flame keeps the previous one. System shortcuts may intercept keys before Flame sees them.
- **Snippets** lets you find, add, rename, edit and delete replacements. Type to filter, use the arrow keys to select and press Return to edit. Command N starts a snippet. Command S saves it. To delete one, click its trash can or press Command Delete. In Flame’s own snippets tab, press Command E to edit the selected snippet or Command Delete to delete it. Flame asks before deleting. The editor and CLI use the same local file. Reopen the entry if another app changed it while you were editing.
- **Access** opens the macOS controls for Full Disk Access and Accessibility. Each grant is optional. For a single project, try **Add Folder** first. Full Disk Access can expose protected data including mail and messages. To grant it, choose **Open Settings** beside Full Disk Access, then enable Flame in System Settings. If Flame is missing, use + to add `/Applications/Flame.app`. Relaunch if macOS asks. macOS owns that switch. Flame refreshes the index when you return. Granting access does not expand the scan limits.

### Browse files

Type `~` or `~/` for home and `/` for the filesystem root. Paste an absolute path or type a fragment such as `~/Documents/Trip/tick`. Flame reads the directory directly, including entries outside the search index. Type a leading dot in the last component to see dotfiles. A missing path stays local. Path mode never falls back to Google.

Right Arrow or **Browse Folder** in Command K opens the selected directory in Flame. Return opens the selection in its default app. Escape retraces navigation and restores the selection. Left Arrow at a trailing slash moves back or up.

### Search

Search for an app, a filename or one of the 30 [System Settings panes](settings.blood). Try `Displays`. For a common name like `assets`, try `studio assets`, `assets studio` or `studio/assets`. Try word initials or a single typing error in a longer word. At least one term must match the name. The other terms can match anywhere in the path. A direct parent match gets priority. Generated copies rank lower unless requested explicitly, as in `dist assets`. When several results share a name, the folders that tell them apart are brighter. The footer shows the selection's full location. Quick Look reads the selected file on demand. With the preview open, use the arrow keys to compare results. Search shows up to 32 matches, eight at a time. Return on an unmatched search opens Google after Spotlight finishes. An early Return while the list is empty waits for results.

The home list starts with macOS usage and recency estimates. Flame gives each observed app switch 32 points and each successful open through Flame 128 points. The macOS estimate contributes at most 112 points, so four switches or one intentional launch can outrank an app seen only by macOS. Typed searches use their own scoring. Choosing a result teaches Flame to prefer that path for the same query. Successful local choices, including the query and path, and usage counts persist in the app's local preferences. Web searches and clipboard history are not saved there.

### Answers

Type a question and the answer is the first result. Return copies it.

- **Sums:** `20% off 150`, `150 + 10%`, `2(3 + 4)^2`, `sqrt 2`, `150k * 4%`. A date like `2026-08-13` or a phone number stays a search. Put spaces around the minus to subtract.
- **Temperatures:** `72 F to C`, `20 °C`, `300 K in C`.
- **Colors:** `#ff6b35`, `rgb(255, 107, 53)`, `hsl(16, 100%, 60%)` or `oklch(55% 0.186 23)` shows the color and the other ways to write it.
- **Times:** `3pm PST in EST`, `9am London to SF`, `time in Tokyo`. PST means whatever the clocks say on the Pacific coast that day, in summer too. The line under the answer names the city Flame used.

[answers.blood](answers.blood) works all of this out in Blood. It reads the time zone files that macOS keeps up to date.

### Commands

Type `>` and a command, such as `> git status`. Nothing runs until you choose it, with Return, ⌘1 or a click. Flame then opens a tab in Ghostty, or a window if none is open, and types the command into your usual shell. The tab stays open. macOS asks once whether Flame may control Ghostty.

## Windows

Type `snap left` or `snap` in Flame, or choose Window in the menu bar. Allow Accessibility to move windows. Drag a window by its title bar to the side for a half, a corner for a quarter, the top to maximize or the bottom for the lower half. Hold Option to skip snapping.

Hold Control Option and press an arrow for halves, U/I/J/K for corners, Return to maximize, C to center or Delete to restore the original frame. D/F/G select thirds and E/T select two thirds. Add Command to the left or right arrow to change displays. The Window menu lists registered shortcuts. Rectangle takes priority while running. You can turn shortcuts and edge snapping off in that menu.

## Clipboard, snippets and emoji

Allow pasteboard access if macOS asks. Use the menu bar to pause or clear history. Command K lets you copy an item without pasting or remove just that item from history. New copies are captured every 350 ms, so rapid successive copies can be missed. History and the pause setting survive relaunches. Flame keeps copies for 30 days, with no item count or total history size cap. Older copies expire while Flame runs or on its next launch. Rich formats and images are restored together. The receiving app chooses the format. A preview can show plain text even when the restored item has HTML. Concealed and transient types are skipped. Unmarked sensitive data can still be captured.

History is local to this Mac. Flame encrypts each title and its original pasteboard data separately. The key is a file only your Mac account can read, `~/Library/Application Support/Flame/Clipboard/history.key`, so updating Flame never locks your history or asks for approval. Software running under your account could read that file, and FileVault protects it while the Mac is off. The private database beside it, `history.sqlite`, exposes timestamps and approximate sizes. Back up both files together, because clips can’t be opened without the key.

Earlier versions kept the key in your login Keychain. If you have clips from then, open Clipboard and choose **Unlock earlier clips** once. macOS asks for approval, Flame copies the old key into the file, and it doesn’t need the Keychain again.

Flame loads titles for search and fetches full copies for preview or paste. A cache holds recent data. To protect the Mac, Flame skips a copy if queued raw data would exceed one sixteenth of physical memory or if free space is below 1 GiB plus twice the incoming size. SQLite also limits individual rows. The menu and clipboard footer show save failures. Clearing history removes Flame’s stored copies and leaves the system clipboard alone.

Snippets, emoji, pasting and window shortcuts need Accessibility. In Flame, choose **Settings → Access → Enable**, then enable Flame in **System Settings → Privacy & Security → Accessibility**. If the switch is already on but Flame reports it off after a rebuild, remove the old entry with − and add `/Applications/Flame.app` with +. Full Disk Access is separate.

Type a trigger at the start of a field or after a space. Flame replaces it as you type the last character. It never reads the text of the app you are typing in, so it doesn’t depend on what an editor, browser or terminal exposes. Anything you type while the text is on its way follows it in order.

Type `:` and two letters, and a menu opens beside the caret with the snippets and emoji that fit. You don’t need to know a name: `:laugh`, `:thanks` and `:ship` all find something. Use the arrow keys to choose, Return or Tab to insert and Escape to dismiss, or click a row. The emoji you use most come first. While the menu is open, those keys don’t reach the app. When nothing fits, there is no menu and Return works as usual.

To place the menu, Flame asks the app where its caret is. Browsers and Electron apps such as Cursor only say where the text box is, so the menu opens there. If an app says nothing, it opens low in the window. Asking wakes the light kind of accessibility in those apps, not the kind that tells them a screen reader is running. Terminals don’t get a menu, because `:wq` is a command there. Slack, Discord, Notion and Linear already open their own. Snippets still expand in all of them, and so do full emoji names such as `:tada:`, which becomes 🎉 at the second colon.

The emoji tab in Flame, one Shift Tab from search, finds them the same way. A snippet expands on its last character, so with a `:cal` snippet you can’t type `:calendar`. Try `:schedule` or use the tab.

To do this, Flame sees each key you press. It remembers the last 64 bytes in memory, holds the keys you press while a paste is on its way, for a second at most, and writes none of it down. Password fields that use macOS secure input hide their keys from it. The replacement is pasted: Flame borrows the clipboard, then puts back what was there once the text has been read, or after about ten seconds. Pressing Command V within about half a second of a snippet pastes the snippet again. If it can’t borrow the clipboard, or you click first, the trigger stays as you typed it. If another app comes forward first, nothing meant for the first app goes to the second. Snippets are plain text in `~/Library/Application Support/Flame/snippets.json`. Keep secrets out of them.

```sh
flame snippet set :linkedin 'https://www.linkedin.com/in/your-handle/'
flame snippet set-stdin :signature < signature.txt
flame snippet list
flame snippet remove :linkedin
flame doctor
```

`flame doctor` asks the running app which version it is and what is working: Accessibility, snippets, where the menu opens in the app in front, clipboard history, the last window move and opening at login. It never prints what you typed or copied.

The [agent skill](skills/flame/SKILL.md) lets a local AI app call these commands. Keys are case sensitive, trigger immediately, and cannot be prefixes of other keys. List prints only keys. Use `set-stdin` for exact file contents, including trailing newlines, without putting the replacement in command arguments.

Emoji names come from [gemoji](https://github.com/github/gemoji). Its license is in [emoji-license.txt](emoji-license.txt).

## Indexing

Use **Command Shift F** or **Add Search Folder** in the menu bar. Each folder becomes a shortcut labeled **Saved folder**. The shortcut uses the path you saved, so it can appear before scanning finishes and can outlive a moved or deleted folder. To remove one, delete its line in `~/Library/Application Support/Flame/roots.txt` and choose **Refresh Index**. There are no preset personal paths in this repository.

- **Local results.** Flame ranks installed apps, settings, saved folders and the available catalog immediately. A background scan reads names under saved folders, skipping hidden entries, symlinks and [common build and dependency folders](projects.blood). The budget is 50,000 entries plus any remaining configured roots. The menu reports a missing root or a scan that hits the limit. So does the footer when the search is empty or finds nothing.
- **Automatic discovery.** A separate breadth-first pass reads up to 10,000 names within five levels of home. It skips hidden items, dependencies, common cloud roots and protected standard folders. Flame queries Spotlight across home and keeps up to 5,000 paths in Documents, Desktop and Downloads from the first 8,000 content hits. The local catalog uses Spotlight’s file type for these results.
- **Access.** At startup and every five minutes, Flame skips direct scans of Desktop, Documents and Downloads unless you explicitly selected a folder there in the current picker workflow. Previously saved folders remain shortcuts. To resume direct indexing for one, use **Add Search Folder** once. **Refresh Index** scans all saved folders on demand. macOS may ask for folder access when you browse, preview, or request a direct scan.
- **Live results.** After 25 ms, Spotlight looks for filename prefixes using up to eight terms. The next pass checks substrings after another 55 ms for multiword queries, terms of three or more characters, or fewer than 32 eligible prefix results. Each pass inspects up to 5,000 hits for one term or 20,000 for multiple terms and retains up to 2,000 eligible candidates. The file ranker combines both passes with local matches and keeps up to 32. Very broad queries can still miss items outside the local catalog.

## Build

Tested on macOS 26 with Xcode and Blood 0.0.26. Install Blood from [Anomaly](https://github.com/anomalyco/blood). Blood is pre-alpha and syntax can change.

```sh
./test.sh
./build.sh
./ship.sh
tests/search.sh
open build/Flame.app
build/Flame.app/Contents/MacOS/Flame bench
build/Flame.app/Contents/MacOS/Flame bench ui
bin=build/Flame.app/Contents/MacOS/Flame
"$bin" challenge "$bin" tests/challenge.json --saved
"$bin" challenge "$bin" tests/holdout.json
```

See [performance measurements](BLOOD.md#speed-and-coverage) for what each benchmark includes. `./test.sh` covers the logic written in Blood. The macOS side has no automated tests. Quit the running copy before replacing it.

`./ship.sh` tests, builds, replaces `/Applications/Flame.app`, reopens it and prints `flame doctor`. A failed test leaves the installed copy alone.

The version is in [package.blood](package.blood). Raise the last number for fixes and the middle one for new features. The build number is the number of commits, so every commit gets its own. **Settings → General** and `flame doctor` show both, and doctor also names the commit.

For repeated local installs, save the 40-character certificate fingerprint from `security find-identity -p codesigning` in `~/Library/Application Support/Flame/signing-identity`. The private key stays in Keychain. Set `FLAME_SIGN_IDENTITY` to override the file for a single build. If the configured identity is unavailable, signing fails.

Without either setting, builds use ad hoc signing. A changed binary can then need Accessibility access again. Expect a possible one-time prompt when switching to a stable identity. Check two builds with `codesign -dr - /path/to/Flame.app` and compare the designated requirements. Local development certificates are for your own Mac. Use Developer ID and notarization for direct distribution.

For a first installation, copy build/Flame.app to /Applications and link its Contents/MacOS/Flame executable as ~/.local/bin/flame. Link skills/flame into ~/.agents/skills for compatible agents. Run `open -g /Applications/Flame.app --args --background` to start without opening the panel. With the app running, `flame search Chat` opens a query via a local distributed notification. Do not use that command for private text.

## Diagnose a missing result

Run `flame index` for paths, unavailable roots and the scan limit flag. Run `flame results 'project assets' 'assets project'` to see one JSON object per query. Compare `local` with `settled` after Spotlight finishes. This uses the real catalog and ranking without opening anything, recording a choice or searching the web. Paths and query text appear in the output. The command runs under your terminal's permissions, which may differ from the installed app's access to Documents, Desktop and Downloads.
