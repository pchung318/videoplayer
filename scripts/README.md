# Playback Scripts

Run these from anywhere; each script resolves the local build under this repo.

## Y4M

Y4M carries width, height, and fps in its header:

```bash
scripts/play-y4m.sh ~/Downloads/CSGO.y4m
```

Extra `Videoplayer` options can be appended:

```bash
scripts/play-y4m.sh ~/Downloads/CSGO.y4m --osdstate=0
```

## Raw YUV

Raw YUV has no header, so width and height are required. Defaults are
`--fps 60` and `--filetype i420`.

```bash
scripts/play-yuv.sh ~/Downloads/CSGO_1920x1080.yuv 1920 1080
```

Override fps or file type:

```bash
scripts/play-yuv.sh sample.yuv 3840 2160 --fps 30 --filetype yv12
```

Extra `Videoplayer` options can be appended:

```bash
scripts/play-yuv.sh sample.yuv 1920 1080 --fps 60 --caption "test clip"
```
