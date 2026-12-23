These are synthetic audio fixtures. Regenerate the four tracker modules with
`python3 tests/make_modules.py tests/fixtures` from the project root.

For the other files use FFmpeg 7.1 with the following command and settings.

```sh
ffmpeg -f lavfi -i "sine=frequency=440:sample_rate=$rate:duration=1.2" -ac "$channels" \
  -c:a "$codec" -metadata title="Test tone" -metadata artist="gushchizm" "$file"
```

| file | rate | channels | codec |
| --- | ---: | ---: | --- |
| tone.ogg | 44100 | 1 | libvorbis |
| tone.opus | 48000 | 2 | libopus |
| tone.aiff | 16000 | 1 | pcm_s16be |
| tone.aac | 44100 | 2 | aac |
| tone.m4a | 44100 | 1 | aac |
| lossless.m4a | 44100 | 2 | alac |
