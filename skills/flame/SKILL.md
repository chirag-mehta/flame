---
name: flame
description: Manage the user's local Flame macOS text expansion shortcuts when asked to add, update, list, or remove a snippet.
---

Use the installed CLI. Shell-quote keys and values as literal arguments. Use the exact text provided by the user. Never guess personal URLs or store passwords, keys, or tokens. A set replaces the same key. Automatic expansion requires Accessibility and an editable text control.

- List keys with `flame snippet list`.
- Set a shortcut with `flame snippet set :hello 'Hello there!'`.
- Import an exact text file with `flame snippet set-stdin :hello < greeting.txt`. This preserves trailing newlines and avoids including the text in command arguments.
- Remove a requested key with `flame snippet remove :hello`.

Keys start with a colon and contain 1 to 47 ASCII letters, digits, underscores or hyphens. One key cannot be the prefix of another. Verify the command exit status and list keys. Changes reload within two seconds. If the CLI is missing from PATH, use `~/Applications/Flame.app/Contents/MacOS/Flame`.
