# Clipboard, snippets and emoji

Pasting, snippets and emoji in other apps need Accessibility, in **Settings → Access**. Without it, Return copies and you paste with ⌘ V.

## Clipboard history

⌥ ⌘ C opens it. Return pastes into the app you came from, with all of the formats you copied. ⇧ Return pastes plain text.

- Flame keeps copies for 30 days. The menu bar pauses or clears the history, and ⌘ K removes one copy.
- It looks at the clipboard about three times a second, so it can miss copies that follow each other faster.
- It skips what apps mark as secret or temporary, as password managers do. It can't recognise a secret that isn't marked.
- A very large copy is skipped if there isn't enough memory or disk space for it.

**Encryption.** Every title and copy is encrypted on disk. The key is a file that only your account can read, `history.key`, next to the history in `~/Library/Application Support/Flame/Clipboard`. So the history is safe from other accounts, and FileVault protects it while your Mac is off, but other software you run could read the key. The times and rough sizes of copies aren't encrypted. If you back it up, take both files.

Early versions kept the key in your Keychain. If you have copies from then, choose **Unlock earlier clips** once.

## Snippets

Type a trigger such as `:email` in any app, at the start or after a space, and Flame replaces it. A snippet expands on its last character, so with `:cal` you can't type `:calendar`.

Write them in **Settings → Snippets**, or from a terminal:

```sh
flame snippet set :linkedin 'https://www.linkedin.com/in/your-handle/'
flame snippet set-stdin :signature < signature.txt
flame snippet list
flame snippet remove :linkedin
```

They are plain text in `~/Library/Application Support/Flame/snippets.json`, so keep secrets out of them. The [agent skill](../skills/flame/SKILL.md) tells an AI app on your Mac how to use these commands.

## Emoji

Type `:` and two letters for a menu of snippets and emoji beside the caret. You don't need the exact name: `:laugh`, `:thanks` and `:ship` all find something. ↑ ↓ choose, Return or Tab inserts and Esc closes. The ones you use most come first. A full name such as `:tada:` becomes 🎉 without the menu.

There is no menu in terminals, where `:wq` means something else, or in Slack, Discord, Notion and Linear, which have their own. Browsers and apps like Cursor only say where their text box is, so there it opens beside the box.

Emoji names are from [gemoji](https://github.com/github/gemoji), under [its license](../resources/licenses/Emoji.txt).

## What Flame sees when you type

To notice a trigger, Flame sees every key you press. It remembers the last 64 bytes, in memory only, and never reads the text in your apps. macOS hides the keys you press in password fields.

To insert a snippet, it borrows the clipboard, pastes, and puts back what was there. Keys you press meanwhile follow in order. If you switch to another app first, nothing is pasted there.

`flame doctor` says what works and what is missing. It never prints what you typed or copied.
