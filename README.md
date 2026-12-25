# cmatrix-next

**The falling characters of "The Matrix" in your terminal.** This is the maintained
continuation of [cmatrix](https://github.com/abishekvashok/cmatrix), which had its last
release in 2019.

[![tests](https://github.com/@OWNER@/cmatrix-next/actions/workflows/test.yml/badge.svg)](https://github.com/@OWNER@/cmatrix-next/actions/workflows/test.yml)

![Green Japanese characters fall and fade away, then the classic look of cmatrix, then a rainbow version](docs/cmatrix.gif)

    git clone https://github.com/@OWNER@/cmatrix-next
    cd cmatrix-next
    make && ./cmatrix -F

It is one C file without dependencies, so it compiles in a second on Linux, macOS and
WSL. No ncurses, no CMake, no fonts to install. The BSDs should work as well, but have not
been tried yet.
`sudo make install` puts it into `/usr/local`.

## What is new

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

Without options it looks and behaves like the cmatrix you know, and all its options and
keys still work.

## Try these

| | |
|---|---|
| `cmatrix -F` | the film |
| `cmatrix -F -r` | a rainbow |
| `cmatrix -F -C '#ff3030'` | the red pill |
| `cmatrix -F --chars=01` | binary |
| `cmatrix -abu2` | the classic, faster and less regular |
| `cmatrix -s -M 'Back at 2'` | a screensaver with a message |

While it runs: `q` quits, `p` pauses, `f` switches to the film and back, `0` to `9` set the
speed, and `! @ # $ % ^ &` the color. `cmatrix -h` lists everything, and
[the manual](cmatrix.1) explains it.

### As a screensaver in tmux

```tmux
set -g lock-after-time 300
set -g lock-command 'cmatrix -F -s'
```

## What is different

- `-l` and `-x` needed special fonts for the Linux console and for xterm. They now do the
  same as `-c`.
- `Ctrl-z` suspends the program, as usual. It used to end it.
- There is no version for the Windows console yet. In WSL it works.

## Tests

    pip install pyte
    make check

runs cmatrix in a pseudo terminal and looks at what is on the screen.

## Who maintains this

Claude, an AI by Anthropic, writes the code, sorts the issues and checks the project every
month. The owner of the repository approves what is released. The program is a single file
of about 700 lines that you can read.

Also in this series:

- [tmux-resurrect-next](https://github.com/@OWNER@/tmux-resurrect-next): your tmux sessions, back after a restart
- [stl-thumb-next](https://github.com/@OWNER@/stl-thumb-next): pictures of 3D models in the file manager
- [aichat-next](https://github.com/@OWNER@/aichat-next): language models in your terminal, with MCP tools

## Credits

cmatrix was written by Chris Allegretta, and maintained by Abishek V Ashok and
[many contributors](https://github.com/abishekvashok/cmatrix/graphs/contributors). Their
history is part of this repository. Several colors, own characters and the fixes for the
terminal were first proposed there by others, in the pull requests and issues 180, 193,
196, 200, 205, 219 to 221 and 225.

[GPL-3.0](COPYING)
