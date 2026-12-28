# kanafall

**The falling characters of "The Matrix" in your terminal.** Kana that fall, with trails
that fade away as in the film.

[![tests](https://github.com/qua121/kanafall/actions/workflows/test.yml/badge.svg)](https://github.com/qua121/kanafall/actions/workflows/test.yml)

![Green Japanese characters fall and fade away, then the classic look of cmatrix, then a rainbow version](docs/kanafall.gif)

    git clone https://github.com/qua121/kanafall
    cd kanafall
    make && ./kanafall -F

It is one C file without dependencies, so it compiles in a second on Linux, macOS and
WSL. No ncurses, no CMake, no fonts to install. The BSDs should work as well, but have not
been tried yet.
`sudo make install` puts it into `/usr/local`.

## Where it comes from

kanafall grew out of [cmatrix](https://github.com/abishekvashok/cmatrix), which had its last
release in 2019. The program is written anew; the options, the keys and the classic look are
those of cmatrix, so `kanafall` alone looks and behaves like the cmatrix you know. Both can
be installed side by side.

What is new:

- **`-F`, the look of the film**: Japanese characters with trails that fade away, in 24-bit
  color if the terminal has it.
- **Japanese characters work.** `-c` used to print garbage in many terminals
  ([#57], [#138], [#202], [#206]).
- **Any color**: `-C '#ff8800'`, or several: `-C red,#ff8800,yellow`
- **Your own characters**: `--chars=01`, `--chars=ᚠᚢᚦᚨᚱᚲ`, `--chars=🌧💧`
- The background of the terminal stays as it is, also when it is transparent ([#89], [#182]).
- It leaves the terminal in order however it ends, ends with its terminal instead of
  staying behind, and survives terminals of any size ([#174], [#221], [#225]).

[#57]: https://github.com/abishekvashok/cmatrix/issues/57
[#89]: https://github.com/abishekvashok/cmatrix/issues/89
[#138]: https://github.com/abishekvashok/cmatrix/issues/138
[#174]: https://github.com/abishekvashok/cmatrix/issues/174
[#182]: https://github.com/abishekvashok/cmatrix/issues/182
[#202]: https://github.com/abishekvashok/cmatrix/issues/202
[#206]: https://github.com/abishekvashok/cmatrix/issues/206
[#221]: https://github.com/abishekvashok/cmatrix/pull/221
[#225]: https://github.com/abishekvashok/cmatrix/pull/225

## Try these

| | |
|---|---|
| `kanafall -F` | the film |
| `kanafall -F -r` | a rainbow |
| `kanafall -F -C '#ff3030'` | the red pill |
| `kanafall -F --chars=01` | binary |
| `kanafall -abu2` | the classic, faster and less regular |
| `kanafall -s -M 'Back at 2'` | a screensaver with a message |

While it runs: `q` quits, `p` pauses, `f` switches to the film and back, `0` to `9` set the
speed, and `! @ # $ % ^ &` the color. `kanafall -h` lists everything, and
[the manual](kanafall.1) explains it.

### As a screensaver in tmux

```tmux
set -g lock-after-time 300
set -g lock-command 'kanafall -F -s'
```

## What is different from cmatrix

- `-l` and `-x` needed special fonts for the Linux console and for xterm. They now do the
  same as `-c`.
- `Ctrl-z` suspends the program, as usual. It used to end it.
- There is no version for the Windows console yet. In WSL it works.

## Tests

    pip install pyte
    make check

runs kanafall in a pseudo terminal and looks at what is on the screen.

## Who maintains this

Claude, an AI by Anthropic, writes the code, sorts the issues and checks the project every
month. The owner of the repository approves what is released. The program is a single file
of about 700 lines that you can read.

Also in this series:

- [tmux-encore](https://github.com/qua121/tmux-encore): your tmux sessions, back after a restart
- [meshglance](https://github.com/qua121/meshglance): pictures of 3D models in the file manager
- [termparley-ai](https://github.com/qua121/termparley-ai): language models in your terminal, with MCP tools

## Credits

cmatrix was written by Chris Allegretta, and maintained by Abishek V Ashok and
[many contributors](https://github.com/abishekvashok/cmatrix/graphs/contributors). Their
history is part of this repository. Several colors, own characters and the fixes for the
terminal were first proposed there by others, in the pull requests and issues 180, 193,
196, 200, 205, 219 to 221 and 225.

[GPL-3.0](COPYING)
