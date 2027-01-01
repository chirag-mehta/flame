# How fast Flame is

Measured on 1 January 2027 on one MacBook Pro: M3 Pro, 36 GB, macOS 26.6, on battery, with 39,000 things to search. Flame 0.12 against Alfred 5.8.2. Alfred 6 is out, and was not measured.

## Next to Alfred

| Milliseconds, shorter is better | Flame | Alfred |
| --- | ---: | ---: |
| Opening, from the shortcut until the window is there | **22** (16 to 30) | 39 (22 to 44) |
| Each letter, until the app has finished its work | **32** (28 to 141) | 67 (13 to 122) |
| Processor time for one search, from opening to closed | **184** (161 to 197) | 199 (161 to 222) |

The first number is the middle one of 20 rounds, and 8 out of 10 fall between the other two. The letters are 120 presses each.

| At rest | Flame | Alfred |
| --- | ---: | ---: |
| Memory after use | 64 MB | 64 MB |
| Processor time in a second | 2 to 12 ms | **1 ms** |
| Size of the app | **2.9 MB** | 18 MB |

Alfred does less while you don't use it: Flame notices new files as they appear. Alfred's quickest letters are also quicker than Flame's.

## How

`flame race` runs both apps with the same keys and the same clock, from outside:

- It presses the shortcut, waits until macOS lists a wide window of that app, types `safari` one letter at a time, and closes it with Escape. The apps take turns at going first. One round each is for warming up.
- A letter counts from the key press until the app has done nothing for 45 ms. It says nothing about when the first result showed.
- It starts when nobody has touched the Mac for 20 seconds, and throws away a round when somebody does.
- Opening ends when the window exists, not when your screen has shown it. That takes up to 8 ms longer for both.

Try it on your Mac. Put in Alfred's name and its shortcut:

```sh
flame race Alfred alt+space 20
flame rest Flame Alfred
```

The app you run this from needs Accessibility, because it presses keys.

## Inside Flame

`flame bench ui` measures Flame alone: from a letter to a finished drawing takes **5 ms** in the middle and 8 ms at the slow end, with 39,182 things in the list. Spotlight's results come later and are added when they arrive.
