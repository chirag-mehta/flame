# The film

[flame.mp4](../docs/flame.mp4) and the pictures in the README are made with [Bloodshot](https://github.com/anomalyco/bloodshot), which renders films written in Blood. Everything in them is Flame itself, drawn from made-up data. The fire is simulated.

```sh
git clone https://github.com/anomalyco/bloodshot ~/bloodshot && ~/bloodshot/scripts/bloodshot setup
film/make.sh ~/bloodshot pictures   # the README's pictures
film/make.sh ~/bloodshot film       # the film, and the moving picture at the top of the README
```

Both need `brew install ffmpeg webp`. The fire is rendered once, the first time, and that keeps the graphics chip fully busy for a few minutes.

GitHub only plays videos that were uploaded through its website. So after making a new film, drag `docs/flame.mp4` into the README while editing it on GitHub, and put the address you get under "The film".

| | |
| --- | --- |
| `keys.txt` | The keys that are pressed for the film. `flame play` takes a picture after each |
| `flame_fire` | The fire, which the film and the pictures stand side by side |
| `flame_launch/story.blood` | What happens when, and the words above it |
| `flame_launch/film.blood` | Draws one frame of the film |
| `flame_launch/sound.blood` | The music and the keys |
| `flame_launch/pictures.blood` | The README's pictures |
| `flame_launch/comparison.blood` | Flame next to Alfred. Check its facts before you change it |
| `flame_launch/drawing.blood` | What all of these draw with |
