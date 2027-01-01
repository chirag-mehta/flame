# Flame

A keyboard launcher for your Mac. It is fast, free, and written entirely in [Blood](https://github.com/anomalyco/blood).

[![Flame opening with Command Space, finding Calendar for “calender”, then a YouTube bookmark and a web address](docs/images/flame.webp)](#the-film)

<p align="center"><a href="#the-film">Watch the film</a> (55 seconds, with sound)</p>

## Install

Paste this into Claude Code, Codex, Cursor or another assistant on your Mac:

```text
Install Flame on this Mac. Follow https://github.com/chirag-mehta/flame/blob/main/docs/install.md
```

Or run one line yourself:

```sh
curl -fsSL https://raw.githubusercontent.com/chirag-mehta/flame/main/install.sh | bash
```

Or download [Flame.dmg](https://github.com/chirag-mehta/flame/releases/latest/download/Flame.dmg). macOS makes you [allow it once](docs/install.md#or-download-it).

Flame then shows you around in a minute. You need a Mac with Apple silicon and macOS 15 or later.

## What it does

<table>
  <tr>
    <td width="50%"><img src="docs/images/search.png" alt="Typing “cal” lists Calendar, Calculator, a California folder and call-notes.md"><br><b>Finds apps, files and folders.</b> Typing mistakes are fine.</td>
    <td width="50%"><img src="docs/images/folders.png" alt="The folder ~/Projects/Orchid open in Flame, with its folders and files"><br><b>Walks through folders.</b> <kbd>→</kbd> goes in and <kbd>←</kbd> goes back.</td>
  </tr>
  <tr>
    <td><img src="docs/images/websites.png" alt="Typing “youtube” puts YouTube first, above a bookmarked video"><br><b>Opens websites.</b> Type an address, or the name of a bookmark.</td>
    <td><img src="docs/images/answers.png" alt="Three answers: a sum, 72f to c, and 9am tokyo to london"><br><b>Answers.</b> Sums, temperatures, colors and times in other cities.</td>
  </tr>
  <tr>
    <td><img src="docs/images/actions.png" alt="The actions for a file: open, preview, reveal in Finder, copy path and copy file"><br><b><kbd>⌘</kbd> <kbd>K</kbd> lists what you can do</b> with any result.</td>
    <td><img src="docs/images/menu.png" alt="A menu with the snippet :hello and five emoji"><br><b>Emoji and snippets as you type.</b> Type <kbd>:</kbd> and two letters.</td>
  </tr>
  <tr>
    <td><img src="docs/images/windows.png" alt="Places for a window: left half, right half, top half, bottom half and more, each with its shortcut"><br><b>Moves windows</b> with the keyboard, or when you drag them to an edge.</td>
    <td><img src="docs/images/snippets.png" alt="A list of snippets such as :addr, :email and :hello, with the text of :hello beside it"><br><b>Keeps your snippets</b> in a plain file on your Mac.</td>
  </tr>
  <tr>
    <td colspan="2"><img src="docs/images/clipboard.png" alt="Clipboard history with text, a picture, a link and a file, and a large preview of the picture"><br><b>Remembers what you copy</b> for 30 days: text, pictures and files. It is encrypted, and stays on your Mac.</td>
  </tr>
</table>

## The film

https://github.com/user-attachments/assets/2e3c85d1-f6cd-4c59-a894-395b6f6da21e

## Next to Alfred

![Shorter is better. Opening: Flame 22 ms, Alfred 39 ms. Each letter: Flame 32 ms, Alfred 67 ms. On disk: Flame 2.9 MB, Alfred 18 MB](docs/images/speed.png)

Flame 0.12 and Alfred 5.8.2 on the same M3 Pro, with the same keys. Both use 64 MB of memory, and Alfred does less while it waits. [How this was measured](docs/speed.md).

![Both find apps, files, folders, sums, web addresses and bookmarks. Clipboard history, snippets, terminal commands, emoji and moving windows are included in Flame, and need the Powerpack in Alfred, the last two with a workflow. Alfred's Powerpack has workflows, themes and sync, which Flame doesn't. Flame is free and runs on Apple silicon with macOS 15 or later. Alfred is free with a Powerpack from £40, and runs on any Mac with macOS 12 or later.](docs/images/comparison.png)

From [Alfred's own pages](https://www.alfredapp.com/help/) about version 6.0.6, read on 1 January 2027. Alfred is from 2010 and does a lot that Flame doesn't, such as workflows, contacts, a dictionary and controls for your music.

## More

- [Shortcuts, settings and windows](docs/shortcuts.md)
- [Searching, browsing, websites and answers](docs/search.md)
- [Clipboard, snippets and emoji](docs/clipboard-and-snippets.md), and what Flame keeps about you
- [Installing, updating and removing](docs/install.md)
- [Working on Flame](docs/contributing.md)
- [What a desktop app in Blood is like](docs/blood.md), with measurements
- [How the film and these pictures are made](film/README.md)

Flame is under the [MIT license](LICENSE).
