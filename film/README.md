# The film

[flame.mp4](../docs/flame.mp4) and the pictures in the README are made with [Bloodshot](https://github.com/anomalyco/bloodshot), which renders films written in Blood. The film follows [its script](script.md). The fire is simulated, the keyboard is ray traced, and the music is written note by note in code. Everything Flame answers in it is what Flame answers, and the launcher is the real one with made-up data.

```sh
git clone https://github.com/anomalyco/bloodshot ~/bloodshot && ~/bloodshot/scripts/bloodshot setup
film/make.sh ~/bloodshot pictures   # the README's pictures
film/make.sh ~/bloodshot film       # the film, and the moving picture at the top of the README
```

Both need `brew install ffmpeg webp`. The fire and the keyboard are rendered once, the first time, and that keeps the graphics chip fully busy for about twenty minutes.

GitHub only plays videos that were uploaded through its website. So after making a new film, drag `docs/flame.mp4` into the README while editing it on GitHub, and put the address you get under "The film".

| | |
| --- | --- |
| `script.md` | What happens, and why. Change this first |
| `flame_fire` | The fire |
| `flame_keys` | The keyboard, with Command and Space going down |
| `flame_launch/clock.blood` | When everything happens, in beats of the music |
| `flame_launch/bar.blood` | The red bar: where it is at any time |
| `flame_launch/opening.blood` and on, through `searching`, `answers`, `remembering` and `doing` | The scenes, in order |
| `flame_launch/film.blood` | The camera, and what is in front of what |
| `flame_launch/sound.blood` | The music and the keys |
| `flame_launch/pictures.blood` | The README's pictures |
| `flame_launch/comparison.blood` | Flame next to Alfred. Check its facts before you change it |
| `flame_launch/drawing.blood` and `words.blood` | What all of these draw with |
