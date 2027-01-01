# Installing Flame

You need a Mac with Apple silicon and macOS 15 or later. Nothing else.

## Ask your assistant

Paste this into Claude Code, Codex, Cursor or anything else that can run commands on your Mac:

```text
Install Flame on this Mac. Follow https://github.com/chirag-mehta/flame/blob/main/docs/install.md
```

## Or run one line

```sh
curl -fsSL https://raw.githubusercontent.com/chirag-mehta/flame/main/install.sh | bash
```

It downloads the latest release, compares it with its checksum, puts Flame in your Applications folder and opens it. Run it again to update.

## Or download it

1. Get [Flame.dmg](https://github.com/chirag-mehta/flame/releases/latest/download/Flame.dmg), open it and drag Flame to Applications.
2. Open Flame. macOS says it can't check it, because Flame isn't registered with Apple, which costs $99 a year.
3. Go to System Settings, then Privacy & Security, scroll down and click **Open Anyway**. macOS asks once.

## The first minute

Flame shows you around. It asks for two things, and you can skip both:

- **⌘ Space**, which Spotlight uses. Flame offers to take it over, or you choose another shortcut.
- **Accessibility**, which macOS makes you turn on yourself. Pasting, snippets, the emoji menu and moving windows need it. Searching, sums and everything else work without it.

## Updating and removing

Run the line again to update. To remove Flame, quit it from the menu bar and delete `/Applications/Flame.app`, `~/.local/bin/flame` and `~/Library/Application Support/Flame`. The last one holds your snippets, settings and clipboard history. If Flame took over ⌘ Space, turn Spotlight's shortcut back on in System Settings, Keyboard, Keyboard Shortcuts.

## Building it yourself

```sh
git clone https://github.com/chirag-mehta/flame && cd flame && ./install.sh --build
```

This also needs Apple's developer tools (`xcode-select --install`) and [Blood](https://github.com/anomalyco/blood), which the script offers to get.

## For assistants

1. Check that `uname -m` says `arm64` and that `sw_vers -productVersion` is 15 or higher. If not, say so and stop.
2. Tell the person what the line above does, then run it. It needs no password. Don't use `sudo`.
3. It worked if it ends with "Flame is open, and shows you around" or "Flame is up to date". `~/.local/bin/flame doctor` says what works and what is off.
4. Leave the rest to the person. Flame's own window takes them through the shortcut and Accessibility. Don't change Spotlight's shortcut or any privacy setting for them, and don't remove the download's quarantine to get around a warning.
5. End by telling them to press the shortcut Flame shows, and to try `20% off 150`.
