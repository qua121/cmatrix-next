# Changelog

Numbers are issues and pull requests of
[abishekvashok/cmatrix](https://github.com/abishekvashok/cmatrix/issues).

### 3.0.0, 2026-12-26

The first release of kanafall. It grew out of cmatrix 2.0, and has its options, keys and
default look. The command is `kanafall`.

- The program is a single C file that needs no library. Building it with the wrong
  variant of ncurses, or with two of them, was behind many errors. (81, 116, 161, 163,
  175, 183, 184, 201, 204, 208, 210, 215, 216, 217, 218, 223)
- New option `-F`: trails that fade away, as in the film. Key `f` switches to it.
- `-c` shows the right characters, with digits and signs in between, as in the film.
  (57, 138, 198, 202, 206, 213, 222)
- `-C` accepts `#rrggbb`, and several colors. (180, 200)
- New option `--chars` for characters of your own, also wide ones. (193, 196, 205)
- New options `--seed`, `--frames` and `--colors`.
- The message can have several lines, and characters of any width. It is centered again.
- The background of the terminal stays visible. (89, 182)
- `Ctrl-z` suspends the program and gives the terminal back.
- It ends cleanly when it gets a signal, and when its terminal is closed. (225)
- No more crash without `$TERM` or in very small terminals, and no more files left open
  after each change of the size. (174, 219, 220, 221)
- Only characters that change are sent, one frame at a time. (199, 226)
- `-u 0` does not keep a processor busy any more. (225)

Removed: the fonts for `-l` and `-x`, which now do the same as `-c`, and the unfinished
version for Windows.
