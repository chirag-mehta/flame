# Searching, browsing, websites and answers

## Apps, files and folders

Type part of a name, its initials, or a longer word with one typing mistake. Pages of System Settings come up too: try `displays`.

When many files have the same name, add a folder: `studio assets`, `assets studio` and `studio/assets` all work. Folders that tell two results apart are brighter, and the line at the bottom says where the selected one is.

What you choose for a search comes first the next time. This, and how often you use each app, stays on your Mac. Web searches aren't kept.

If nothing matches, Return searches Google.

## Folders

Press → on a folder to look inside, or start with `~` or `/`. You can paste a path, and it needn't be finished: `~/Documents/Trip/tick`. A name that starts with a dot finds hidden files. Nothing you type here goes to Google.

## Websites

Type or paste an address, such as `example.org`, and Return opens it in your default browser. It needs no `https://` and no `www`. A name that could also be a file, such as `notes.md`, is a file first.

Your bookmarks are found by name or address. Flame reads them from your default browser: Chrome, Firefox, Safari, or one built from these. Safari's need Full Disk Access.

To add a website yourself, type its address and press ⌘ D. They are in `~/Library/Application Support/Flame/websites.txt`, one on each line.

## Answers

Return copies the answer.

| | |
| --- | --- |
| Sums | `20% off 150`, `150 + 10%`, `2(3 + 4)^2`, `sqrt 2`, `150k * 4%` |
| Temperatures | `72 F to C`, `20 °C`, `300 K in C` |
| Colors | `#ff6b35`, `rgb(255, 107, 53)`, `hsl(16, 100%, 60%)`, `oklch(55% 0.186 23)` |
| Times | `3pm PST in EST`, `9am London to SF`, `time in Tokyo` |

Dates and phone numbers stay searches. To subtract, put spaces around the minus.

## Commands

Type `>` and a command, such as `> git status`. Return runs it in a new Ghostty tab, or in Terminal if you don't have Ghostty.

## What Flame looks through

- **Apps and System Settings,** always.
- **Your home folder,** five levels deep and up to 10,000 names, without hidden files, cloud folders and the folders that builds and packages fill.
- **Documents, Desktop and Downloads,** through Spotlight.
- **Folders you add** with ⇧ ⌘ F, up to 50,000 names together. They are in `~/Library/Application Support/Flame/roots.txt`. To remove one, delete its line and choose **Refresh Index** in the menu bar.
- **Spotlight,** again while you type, for anything else.

### If something is missing

`flame index` prints what Flame found, which folders it couldn't read, and whether it reached a limit. `flame results 'project assets'` prints what a search finds before and after Spotlight answers, without opening anything. Both run with your terminal's access to files, which can differ from Flame's.
