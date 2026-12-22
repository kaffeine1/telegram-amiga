<!--
Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Contributing

Contributions are welcome when they are small, build, and come with a
test.

## Principles

- Portable code goes in `core/`, system differences in
  `platforms/<target>/`.
- C89, and no dependencies that are hard to get on an Amiga.
- Small steps that build, not large rewrites.
- Say what you tested: platform, real or emulated, toolchain, command.

## LLM agents

Patches prepared with LLM tools are accepted when a person has reviewed
them and they come with real or reproducible tests. Say whether the change
ran on real hardware, in an emulator, or was only compiled.

## Targets

| Makefile | Target |
|---|---|
| `Makefile.amigaos3-clib2` | AmigaOS 3.x, m68k (the 68000 build: `scripts/build-68000-lowmem.sh`) |
| `Makefile.amigaos4` | AmigaOS 4, PPC (Docker cross build: `scripts/build-os4.sh`) |
| `Makefile.morphos-cross` | MorphOS, PPC (see [docs/MORPHOS_CROSS_BUILD.md](docs/MORPHOS_CROSS_BUILD.md)) |
| `Makefile.aros-i386-abiv0` | AROS i386, ABIv0 |
| `Makefile.aros-x86_64` | AROS x86_64, ABIv11 |
| `Makefile.aros-aarch64` | AROS aarch64, ABIv1 (Raspberry Pi) |
| `Makefile.host` | Linux or macOS, for the self-tests |

You do not need every system, but a change must not break the others on
purpose.

## Another front end

A client on ReAction, MUI or another toolkit can use the same Telegram
code: see [docs/FRONTENDS.md](docs/FRONTENDS.md), and open an issue before
you start.

## Fork and pull request from the command line

If GitHub is new to you: a fork is your own copy of the repository on
GitHub, and a pull request asks us to take a branch of it. You need a free
GitHub account, `git` and GitHub's own command, `gh`
(<https://cli.github.com>).

Once only:

```sh
git config --global user.name "Your Name"
git config --global user.email "you@example.com"
gh auth login
gh repo fork kaffeine1/telegram-amiga --clone
cd telegram-amiga
```

The name and the address are public in every commit. GitHub gives you an
address that hides yours, under Settings, Emails.

In the new directory `origin` is your fork, where you push, and `upstream`
is this repository. To open an issue:

```sh
gh issue create --repo kaffeine1/telegram-amiga
```

For every change, a branch of its own that starts from our latest `main`:

```sh
git fetch upstream
git switch --no-track -c my-change upstream/main
```

Edit, build and test. Then look at what changed, commit it, push it to
your fork and open the pull request:

```sh
git status
git diff
git add path/to/file.c
git commit
git push -u origin my-change
gh pr create --repo kaffeine1/telegram-amiga --base main
```

Add files by name rather than with `git add .`, so that nothing private
goes in by mistake.

If we ask for a correction, commit it on the same branch and run
`git push`: the pull request updates by itself. If `main` has moved in the
meantime and the two clash:

```sh
git fetch upstream
git merge upstream/main
git push
```

`gh pr status` shows how your pull requests are doing.

## Before a pull request

- Build the target you changed, and the host build with warnings as
  errors:

  ```sh
  make -f Makefile.host clean all CFLAGS="-Wall -Wextra -Werror -O2"
  ```

- Run the self-tests CI runs: `--mtproto-self-test`, `--gui-self-test`,
  `--chat-engine-self-test`, `--chat-render-self-test`,
  `--chat-list-self-test` and `--gui-driver-self-test`.
- Keep the author and licence headers.
- Note user-visible changes in `CHANGELOG.md` under `[Unreleased]`.

## License

Contributions are distributed under the repository's license, the GNU
General Public License version 3 or later (see `LICENSE`). Code
contributed up to the 0.1 beta came under the MIT License and keeps
its notice in `docs/LICENSE-MIT-up-to-0.1.txt`.
