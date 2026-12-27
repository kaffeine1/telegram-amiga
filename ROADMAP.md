<!--
Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Roadmap

Telegram Amiga is a non-commercial community project. The roadmap is deliberately
pragmatic: each phase should produce something that can be compiled and verified
on at least one real Amiga-like platform.

## Phase 1: Portable Base

- Cross-platform project structure
- Separate builds for MorphOS, AmigaOS 3.x, AmigaOS 4.x and AROS
- Common logging and configuration
- Portable TCP API
- Command-line network tests

## Phase 2: HTTP and TLS

- Minimal HTTP over TCP
- Optional TLS/HTTPS backend
- Certificate validation
- OpenSSL/AmiSSL stabilization on MorphOS
- Selection of the most suitable TLS library for AmigaOS 3.x

## Phase 3: Telegram API

- HTTPS calls to the Bot API or another Telegram API suitable for the target
- Minimal JSON parsing
- Account/token configuration handling
- First message receive tests
- Inbox-format receive-only polling with persistent offsets

## Current Status

**1.0, the first release without "beta", RELEASED 2026-12-22** in nine
packages: AmigaOS 3 (68020+ and the plain 68000), AmigaOS 4, MorphOS,
AROS i386, AROS x86_64 (ABIv11 and ABIv1) and AROS aarch64 (for systems
built before and from 2026-11-24). Direct chats, groups, channels, the
topics of forum groups and communities work on the six systems; what
each release brought is in CHANGELOG.md. From 1.0 the number stands
alone, with no "beta" before it.

Everything in "Planned for 1.0" below is in it, except the AmiUpdate
entry on AmigaOS 4, on hold until the site answers. Before the release:
the adversarial review of the whole of 1.0, the sanitizer round, real
machines (MorphOS on a G5, AmigaOS 3 on a Vampire) and every lane in a
VM or an emulator, the plain 68000 included.
Not yet seen with a real account: creating one (no spare number), and
the parts of 0.9 listed under "Planned for 1.0".

A Bot-API text path stays available as a fallback for tokens and bots.
TLS certificate validation passed a live CA-bundle smoke test on all four
systems of its time (see `docs/TLS_CERTIFICATES.md`).

## Phase 4: User Interface

- Initial text interface for debugging
- Common UI abstraction
- Platform-specific UI backends
- Native experience for MorphOS and AmigaOS where possible

## Phase 5: Usable Client

- Supported chat or conversation list
- Reading and sending messages
- Minimal local persistence
- Packaging for the supported platforms

## The road to the 0.1 beta

0.1 shipped on 2026-11-07; the section stays as it was written.

0.0.9 shipped, and 0.1 is the first beta. In between come the 0.0.9x
releases, whose job is to put every new feature in front of real
machines before the promise changes. The numbering counts up to the
beta on purpose, so anyone watching can see it coming.

Few large steps rather than many small ones, and for a reason that is
easy to miss: the beta gate asks for a full cycle with no field
regressions, and every release restarts that clock. Each one also costs
six fresh builds, five publishing channels and a validation pass over
six platforms, so the cost lives in the ritual, not in the code.
Features are therefore grouped by the work they share.

- **0.0.91, the visible polish.** Already half done on `main`: the
  self-tests compiled out of every lane, so the binaries are lighter,
  and the caret, reply strip and unread counts lined up with their
  text. To come: the repository link in About, grouping consecutive
  messages from one sender, rounded bubble corners, the avatar in the
  chat header, and captions on outgoing photos. All low risk, all
  immediately visible.
- **0.0.92, media coming in.** RELEASED 2026-09-04. Link previews with
  their picture, videos with details and a frame, stickers as their
  emoji (their picture is WEBP, see the sticker section), the transcript
  saying what an attachment is, plus the two field reports on long
  messages and the executable bit, the latter fixed a second time in the
  same cycle for the four ELF lanes. Validated on real AmigaOS 3 and
  MorphOS and in the OS4, AROS i386 and AROS x86_64 VMs.
- **0.0.93, sending.** RELEASED 2026-09-12. The emoji picker with its
  glyph sheet and emoji drawn in the composer, the paperclip next to the
  composer, PNG sent as a photo with the gate reading the file's own
  bytes, and a late link preview completing its bubble by itself. It also
  carries the fix for new logins, which Telegram had silently stopped
  sending codes to. Validated on real AmigaOS 3 and MorphOS and in the
  OS4, AROS i386 and AROS x86_64 VMs.
- **0.0.94, the sixth platform and the storage fixes.** RELEASED
  2026-09-25. AROS on ARM64 (Raspberry Pi 4, 400 and 5) becomes the
  sixth package, built from the same commit as the other five and
  validated on a Raspberry Pi 400. The field report that brought it in
  also found the AROS FAT handler emptying any file rewritten in place,
  so every file the client saves is now replaced instead (chat list,
  random seed, window geometry), and the GUI model moved off the stack
  on 64-bit builds. A link Telegram already knew gets its preview on the
  message just sent, and the icons are ours, optimised by Carlo Spadoni. The first
  measured speed lever came in early, after a Vampire showed the window
  flashing during a download: a transfer repaints the status bar alone.
  The rest of the speed work moved to 0.0.95: the Raspberry Pi cycle
  took the room, and a measured speed release is worth more than a
  rushed one. Validated on real AmigaOS 3 and MorphOS, on a Raspberry Pi
  400 and in the OS4, AROS i386 and AROS x86_64 VMs.
- **0.0.95, speed and open defects.** RELEASED 2026-10-07. The levers
  the measurements of 2026-09-23 found, each measured again on the machine
  it was meant for. Several requests in flight in both directions:
  downloads went from 97 to 199 KB/s on a Vampire and reach 1.35 to 1.6
  MB/s on a real MorphOS machine, uploads from 112 to 213 KB/s on the
  Vampire and 530 to 590 KB/s on MorphOS. AES works a column at a time (a
  32 KB part decrypts in 34 ms on a Vampire instead of 128) and SHA-256 on
  words; larger socket buffers changed nothing on either machine, so the
  stacks keep their sizes. A cold start shows its window before the key
  exchange with the datacenter of the pictures (14 s instead of 89 on a
  14 MHz 68030), pq is split in Montgomery form, and two-step verification
  now completes on a stock A1200. The JPEG decoder, the image scaling and
  inflate run at -O2 on the 68k. Of the open defects, the two MorphOS
  popup glitches are gone on real hardware; photo speed under AfA_OS was
  measured, and its causes, the viewer's cache write and the cost of a
  full repaint, are in the section on it below. The full-size photo
  setting and the text client's long messages and multi-line paste came
  along. Validated on a Vampire, on real MorphOS and, for the text client
  and two-step verification, on a stock A1200, and in the OS4, AROS i386,
  AROS ARM and MorphOS VMs.
- **0.0.96, the stock A1200 and the Workbench.** RELEASED 2026-10-11. A
  round of field reports from a stock A1200 (68EC020, AGA, 8 MB fast)
  made the window practical there: typing redraws the text field alone
  instead of the whole window, which took about three seconds a letter;
  a repaint in a busy chat went from 6 s to 0.9 s on a cycle-exact A1200;
  the window opens at once on the saved chat list and connects from
  there; avatars are kept processed on disk, or switched off; menus
  follow the pointer and emoji keep their colours on a 32-colour
  Workbench. The window also makes way for a Workbench reset (Intuition
  tells it on OS4 and AROS, screennotify.library on MorphOS and AmigaOS
  3), quits with Amiga+Q or its close gadget only, shows message times on
  a machine whose clock nobody set, and gets its bubbles back on a 16-bit
  AmigaOS 4 Workbench. Validated on a stock A1200, a Vampire and a
  PiStorm under AfA OS, in the OS4, MorphOS, AROS i386, x86_64 and ARM
  VMs, and for the 68k lanes on WinUAE. A seventh package brings the
  text client to the plain 68000, the end of a long hunt on one A600.
- **0.0.97, notifications and the field fixes.** RELEASED 2026-10-19.
  New messages tell you when you are elsewhere: the window title counts
  them, our own pop-up, drawn like a chat bubble, shows the chat and the
  start of the text on machines that draw it at ease, an optional chime
  plays through AHI or the Amiga's own sound chip, and the AppIcon counts
  them while the window is iconified and the network is still read (see
  the section below). Also: service messages in the chat; inline photos on
  screens of 256 colours or fewer copied with the blitter (a repaint with a
  photo on an emulated stock A1200 went from about 3 s to 0.45); the login
  saying what went wrong in plain words; chats holding a draft no longer
  hidden from the list; about 200 KB less memory for the plain-68000 text
  client; the key exchange and two-step check about 17% faster; AROS
  connections that give up and can be interrupted; photos that no longer
  flash on MorphOS; Ctrl-C quitting cleanly with the window open; a simpler
  text client, as the plain-68000 user asked (three lines of help at start,
  a prompt naming the chat, "You" for your own lines, news from chats
  outside the list counted in the top line, and the chats on F1..F10 as
  tabs under the top line, the bar that user sketched, with /move to
  choose them); Cyrillic and Greek spelled in Latin letters in both
  clients. Validated on a Vampire, a G5 under MorphOS, a PiStorm under AfA
  OS and a Raspberry Pi 400, in the OS4, MorphOS, AROS i386, x86_64 and ARM
  VMs, and the text client on that user's A600 and on WinUAE.
- **0.0.98, sounds per chat, reactions and a tester's three requests.** RELEASED
  2026-10-28. Who rings is decided per chat, with Telegram's own mute
  respected, a sound file of one's choice for all chats or one chat
  (done), and a group's pop-up names who wrote (done). From the requests of a tester:
  messages from earlier days get their date, a typed underscore,
  asterisk, backquote or tilde stays a character instead of switching the
  style, and typed emoticons become their emoji (the three sections
  below), and reactions under a message, seen and added (their section
  below). Also in: the temporary files in T: no longer crossed, an emoji
  never cut in half at the end of a line, the ARM64 package listed under
  AROS on Aminet, and the hunt for the rare AROS x86_64 crash, now
  explained: AROS's e1000 network driver frees memory from its interrupt
  (its section below). Validated on a stock A1200, a Vampire, a PiStorm
  under AfA OS, a G5 under MorphOS and a Raspberry Pi 400, and in the OS4,
  AROS i386 and x86_64 VMs.
- **0.0.99, the last fixes.** RELEASED 2026-11-02. Kept free on purpose for whatever the field
  reports of 0.0.98 bring, so that the 0.1 beta, the first release under
  the name Amigram, starts its quiet cycle from a clean slate. The first
  such request is in: hiding a group message one does not care about
  (its section below). Also /ring in the text client, so that it can let
  a group or a channel ring again, more reactions than the ten of the
  grid, and more contrast in the dark colours (their sections below).
  Validated on a stock A1200, a Vampire, a G5 under MorphOS and a
  Raspberry Pi 400, and in the OS4, AROS i386 and x86_64 VMs.
- **Room to spare.** The numbering leaves several slots between 0.0.95
  and the beta on purpose. Field reports arrive faster than plans, and
  an intermediate release is a normal thing to need, not a sign that
  something went wrong.
- **0.1, the beta.** No new features: a quiet cycle, an adversarial
  review pass, and the texts brought up to date. The number loses a dot
  on purpose. An AmigaOS version cookie is two integers, `version.revision`,
  so every release so far has read as plain "0.0" to the system and to any
  update tool that compares versions. From the beta the public number and
  the cookie are the same two integers: 0.1, then 0.2, and one day 1.0. The
  alphas keep their three-part numbers; mapping 0.0.93 onto 0.93 would make
  the beta look like a downgrade to the system. What the beta carries:
  - the rename to Amigram, in the steps of its section below (the last
    TelegramAmiga release says so, the new archives replace the old ones
    through their Replaces fields, a "coming from TelegramAmiga" section
    in the readme and the manuals);
  - AmiUpdate on AmigaOS 4, whose entry starts as Amigram at 0.1 (its
    section below): what the system needs is checked in the OS4 VM, the
    account is opened by the maintainer, and the entry's fields are
    written out once it exists;
  - the api credentials inside the binary, with `data/telegram-api.txt`
    left as the override (their section below);
  - the adversarial review of the whole client, and a sanitizer round on
    the code that ships.
  Decided on 2026-11-06: 0.1 goes out as planned, with nothing added,
  and new features start with 0.2 (their section below). The release
  before the rename was meant to announce it; 0.0.99 did not, so the
  0.1 notes, the readmes and the "coming from TelegramAmiga" section
  carry the news instead. The MorphOS-Storage maintainer had said a
  transition release was welcome but not needed. RELEASED 2026-11-07,
  without the AmiUpdate entry, which waits for its account. Validated on
  a stock A1200, a Vampire, a PiStorm under AfA OS, a G5 under MorphOS
  and a Raspberry Pi 400, as a plain 68000 in WinUAE, and in the OS4,
  MorphOS, AROS i386, x86_64 and aarch64 VMs.
- **0.5, what a desktop user expects.** The first feature release after
  the beta, planned as 0.2 and numbered 0.5 once forum topics were in
  (its section below, "The 0.5 list", says what shipped and what is
  left over). RELEASED
  2026-11-14. Tried during the cycle on a stock A1200, a Vampire, a
  PiStorm under AfA OS, a G5 under MorphOS and a Raspberry Pi 400. The
  builds that shipped were tried in emulation: an A1200 with a 68EC020
  and a plain 68000 under Kickstart 3.1 in WinUAE, and the AmigaOS 4,
  MorphOS and AROS i386 VMs, after a sanitizer round on the code that
  ships. That last round found three small defects in the chat list
  (the unread count of a pinned chat, the badge of the chat opened at
  the start, a pin left on a search result), fixed before the cut.
- **0.6, the login with a QR code.** RELEASED 2026-11-23. Telegram had
  stopped delivering login codes to this client for some accounts (the
  test account, on every system, and at least one user's on OS4), so the
  login starts on a QR code, in the window and in the text client, with
  the phone number second; Log out came with it, in both and offline,
  and the rest of what had gathered since 0.5 (long texts in parts,
  Play, albums of files, topics made and closed, many chat-list fixes).
  Tried during the cycle on a stock A1200 (the QR code in the window and
  in the text client, square on a 640x256 PAL screen, Log out in both
  and offline), a Vampire, a PiStorm under AfA OS and a G5 under
  MorphOS, in the AmigaOS 4 and AROS i386 VMs and on the Kickstart 3.1
  bench in WinUAE.
- **0.7, Italian and the update from inside.** RELEASED 2026-11-29. The
  client speaks the language of the Locale preferences through
  locale.library, the window and the text client alike (Italian first,
  English built in; a translation is one text file in locale/), and the
  update notice can download the new program and its catalogs from the
  update channel, checked against a list signed with the project's key,
  and install them, by itself if the user wants. With them the address
  book, one's own profile, Devices, scheduled messages, partial quotes,
  comments, bot buttons, Translate, Who read and many fixes found on
  real machines. Tried during the cycle on a Vampire and a stock A1200
  under AmigaOS 3.2 (where locale.library does not look in the
  program's drawer, so the catalog is read by hand), a G5 under MorphOS,
  in the AmigaOS 4, MorphOS and AROS i386 VMs, and the update from
  inside in the AmigaOS 4 VM.
- **0.8, folders, stickers and more letters.** RELEASED 2026-12-08.
  The chat folders made on Telegram, over the list and in the text
  client; stickers, saved GIFs and a place sent from the paperclip;
  text kept in the character set of the screen's font, so Polish,
  Czech, Turkish, Greek and Cyrillic letters show and type where the
  font has them, with a Polish translation; translations fetched from
  the update channel with "Language..."; a chat that writes for the
  first time joins the list. Tried during the cycle with a real
  account on a G5 under MorphOS, a Vampire and a stock A1200 with 8 MB
  under AmigaOS 3.2 (the window and the text client), and a Raspberry
  Pi 400 under AROS.
- **0.9, groups run from the Amiga, privacy, profile and skins.**
  RELEASED 2026-12-12. Everything a group's or a channel's owner does
  on Telegram, done from the window (see "Planned for 0.9" below):
  members and admins, rights and restrictions, name, description and
  picture, public link, permissions, slow mode, invite links with a
  QR code, join requests, recent actions, and new groups and
  channels; the privacy settings with their exceptions, the blocked
  list, connected websites, a local passcode, two-step verification
  set up from here; the rest of one's own profile; and skins, the
  window's colours and fonts in a file of their own. The 68k window
  fits an A1200 with 8 MB of fast RAM again. All eleven languages
  carry the new texts. Tried with a real account on a G5 under
  MorphOS, a Vampire and a stock A1200 with 8 MB under AmigaOS 3.2,
  and a Sam460 under AmigaOS 4.1, and in the AmigaOS 4 VM and the
  AROS i386, x86_64 and aarch64 VMs. The small pictures of who
  reacted, beside the reactions, are left for after.
- **After the beta: skins.** Colours, fonts and more still to be
  defined. They touch every colour on screen, so they wait until the
  quiet cycle is over; see the section below. Translations came with
  0.7; more languages are a text file each.
- **1.0, the first release without "beta".** RELEASED 2026-12-22. The
  current protocol layer (236), the sticker panel, voice messages in the
  window on AmigaOS 3, music on MorphOS, video played while it
  downloads, a new account, communities, a group's look and the whole
  Archive (see "Planned for 1.0" below).

Two things run outside this list. The plain-68000 lane has its own
rhythm, since it depends on field logs from one machine: the client runs
on that A600 now and ships as a package of its own from 0.0.96. And emoji
drawn inside the transcript, the part that has to split text runs in
the renderer, stays late or waits for after the beta: that is the code
that has hurt us under AfA_OS, and it is the last thing to introduce
while trying to prove a quiet cycle.

## Planned for 0.9

The owner's choice on 2026-12-10: a release that leaves nothing a
group's admin needs to do on the phone, the privacy and security
settings, the whole profile, and skins. Done the way the rest of the
client is: the window's own requesters, lists in the left column and
the Settings panel, no new library, the text client where a command
makes sense, the plain 68000 package only with what its text client
needs, every constructor checked on layer 214. In the order of work:

1. Members: the members of a group or channel in the left column
   (recent, admins, removed, a name searched), groups in common with a
   person.
2. A member's rights: remove, ban for a time, restrict what they may
   send, make admin with chosen rights or take them back.
3. The group's name, description and picture changed from here.
4. Its type and public link, the default permissions of its members,
   slow mode, which reactions are allowed, auto-delete, a channel's
   discussion group and signatures.
5. Invite links: list, make (with an expiry, a limit, by request),
   revoke, show as a QR code; join requests accepted or declined.
6. Recent actions, the admin log, with its filters and a search.
7. New groups and channels, with their first members.
8. Privacy: who sees the number, last seen, the photo, forwards,
   calls, invitations and more, each with its exceptions; the blocked
   list; connected websites; when an unused account is deleted.
9. Security: two-step verification set, changed or taken off from
   here; a passcode asked by Amigram at start.
10. Profile: username, birthday, personal channel, picture (chosen,
    cropped, sent), colour of the name.
11. Skins: the colours of every part of the window in a text file in
    a Skins drawer, chosen in Settings, with a light, a dark and two
    Workbench-coloured ones built in and one that takes the screen's
    pens; a font for the list and one for the messages, picked with
    the system's font requester; a chat background.
12. Smaller ones: media of a chat by kind, the list of pinned
    messages, a calendar for "go to date", keys of one's own and
    Ctrl+Tab between chats, a draft put aside, the list of calls,
    dice and contacts sent, photos turned by their EXIF orientation,
    a picture pasted from the clipboard, Saved Messages by origin, a
    share button on posts, a bot's menu button, a channel caught up
    after a gap with getChannelDifference, and Amigram starting
    again by itself after an update ("Restart|Later", also when
    updates install by themselves, never on its own: the new
    program is started first and waits for a port the old one holds
    until its files are written, before it opens the session), and
    who reacted to a message (see "Who reacted" below).

## Who reacted (moved into 0.9 on 2026-12-12)

Asked by the owner on 2026-12-12: under a message, see who left each
reaction, as the desktop client does with a small avatar beside the
reaction. Telegram tells it only where reactions are not anonymous
(private chats and groups; a channel's post gives counts alone), in
two ways. messageReactions carries recent_reactions, the last few
reacting peers, with the message itself: a 16-pixel avatar from the
ones already fetched, beside the reaction, costs no request. The whole
list is messages.getMessageReactionsList, asked when a reaction is
clicked: names and reactions in a requester or the left column. If the
small avatars cost too much on the 68k (pens, room in the bubble), the
names on a click alone are the cheaper way, and stay in any case for
the reactions beyond the few the message carries.

The owner moved it into 0.9 the same day. Done first: Who reacted... in
the message's menu, the whole list in a requester (c3ff1d2). The small
avatars beside the reaction are the part left.

## Planned for the next release: the sticker panel

The owner's choice on 2026-12-13, after the 0.9 update was tried on
the PiStorm: the release after 0.9 brings the panel with the sticker
sets that 0.8 left open. 0.8 sends the favourite and recent stickers
and the saved GIFs from the paperclip; the panel adds the user's sets,
opened one at a time, with each machine shown what it can draw: the
emoji grid on a stock 68020 or 68030, pictures decoded lazily on a
68040, 68060, Vampire, PiStorm, PowerPC and AROS, nothing in the
plain-68000 text client. The wire side, the per-processor rules and
the memory limits are in "Planned: sending stickers" below; searching
and adding sets come after the panel.

Done on 2026-12-18: the sets, the panel over the composer and the
pictures where the machine has them (see the CHANGELOG), tried in the
AmigaOS 4 emulation with and without the WEBP datatype; the real
machines are still to try it.

## Planned for 1.0: the release candidate

The owner's choice on 2026-12-18: everything still open goes into
1.0, then a release candidate with no new features. Done the way the
rest of the client is (the window's own requesters, the left column,
the Settings panel, the text client where a command makes sense, the
plain 68000 package only with what its text client needs), every
constructor checked on the layer it is sent on. In the order of work:

1. The protocol layer: from 214 to the current one (236 at the time
   of writing), first, since it touches every constructor the client
   reads; each one checked on the new schema, then a full round on
   all the lanes before anything else is built on top.
2. The sticker panel (see "Planned for the next release" above). Done
   in code 2026-12-18: the paperclip opens a panel of the account's sets,
   a band to change set, each sticker's picture, sent with a click or the
   keys (not on the 68000); tried in the OS4 VM.
3. Voice messages heard in the window: opusfile.library and AHI where
   they are installed, with a fallback to the player of today (see
   "Planned: voice messages heard in the window"). Done in code
   2026-12-18 on AmigaOS 3: Play and Stop in the message's menu, heard
   whole on a Vampire; the other systems keep the player.
4. Creating an account from the client, with auth.signUp (see
   "Planned: create an account from the client"). Done in code
   2026-12-18; Telegram's test numbers refuse every code since early
   2026, so the live sign-up waits for a number with no account.
5. Communities: the groups gathered under one, read and opened from
   the list, and managed by their admins like the rest of a group. Reading
   and opening done in code 2026-12-19 (one row for a community kept
   gathered, its own list, joining or reading a chat of it, gather and
   apart), tried live on a test community and in the window on MorphOS.
   The admins' side done in code the same day: a chat of the community
   shown to every member, hidden or taken out, a group or channel the
   account runs added, the chats asking to join let in or turned down,
   a member kept out of every chat of it; adding, hiding, showing and
   taking out a chat, the join requests and the refusal to hide the
   community's first chat seen live. Creating a community from a group
   the account runs done the same day and tried live (made, read back,
   deleted): step 5 is complete in code; the window's new items still
   want a look on the machines.
6. A group's appearance, what a group or channel's admins may set
   beside its name and picture. Done in code 2026-12-19, all of it:
   name colour (channels) and profile colour with their emoji pattern,
   emoji status, wallpaper (a colour or a picture), emoji pack and a
   supergroup's sticker pack, under Look... in Edit group. Tried on the
   G5 with a test channel boosted to level 8: name and profile colours
   with their patterns and the status go through, the wallpaper wants a
   higher level.
7. Who reacted: the small avatars beside the reaction, from the
   recent reactions the message already carries (the list on a click
   is done). Done in code 2026-12-19: up to three faces in place of
   the counts, where Telegram names every reaction of the message.
8. The Archive past its latest 32 chats. The rest was listed like the
   results of a search since 0.6; done in code 2026-12-19: the rest
   goes on in the Archive's own view, rows with the last message, its
   time and the unread count, as many as the view takes.
9. Videos: the resolution in the details, and playing while the
   video still downloads. The resolution was in the video's line beside
   its frame already. Done in code 2026-12-19: Play on a streamable
   video feeds the player through PIPE: as it downloads, and an MP4
   sent from the client goes as a video; tried on MorphOS.
10. AmiUpdate on AmigaOS 4 (see "Planned: AmiUpdate on AmigaOS 4");
    from 1.0 the version cookie reads 1.0 as well. On hold 2026-12-20:
    the account was asked for on the AmiUpdate site and no answer came,
    so the entry waits and 1.0 does not depend on it.
11. A second font for Cyrillic beside a Latin one. Done in code
    2026-12-19: Settings > Cyrillic font and Type in Cyrillic; tried on
    MorphOS.
12. The text client: a line longer than one message. Done in code
    2026-12-19: four messages a line (two on the 68000), cut as the
    window cuts them; tried on MorphOS.
13. The window moved to any public screen, beside the Workbench and
    its own screen. Done in code 2026-12-19: Settings > Public screen;
    tried on MorphOS.
14. Installed by the AROS package manager (the program in
    SYS:Packages), the update notice points to PkgManager instead of
    replacing the files itself. Done in code 2026-12-19; the check of
    the drawer tried in the AROS i386 VM.
15. Music on MorphOS: MP3, FLAC and Ogg Vorbis files played through
    Reggae. Done in code 2026-12-19, tried on MorphOS 3.20; music sent
    from Amigram now goes as music, with its length.
16. An AmigaGuide manual beside the text ones, in English and
    Italian. Done 2026-12-20: made from the text manuals when packaging
    (scripts/txt2guide.py), opened by Help in the window; tried in
    MultiView on MorphOS.

Known faults to fix before the candidate:

- on AROS x86_64 and aarch64 the first text typed after F5 is lost.
  Left 2026-12-20: it could not be made to happen again, and nobody
  remembers how it was seen;
- after a "Search Telegram" result outside the chosen folder the
  chat's header shows the wrong chat. Fixed 2026-12-20: All chats come
  back and the chat opens, tried on MorphOS.

Parts of 0.9 to see working live before the candidate: the name's
colour, the personal channel, the profile picture, unblocking, the
connected websites, and creating a group (the test account may not).

The candidate itself, as the 0.1 beta was: no new features, the
adversarial review and the sanitizer round, a full round on real
machines and in the VMs on all the lanes (the plain 68000 and the
stock A1200 included), the README, the manuals and "Current Status"
above brought up to date.

## Amigram for MorphOS: the MUI program

A second front end on the same Telegram code (`frontends/mui`), laid out
as Telegram Desktop is, for MorphOS where MUI is standard. In public beta
since 0.9.2 (2026-12-25), with versions, catalogs and packages of its own;
the Intuition program goes on beside it on every system.

Before its 1.0: what the public beta finds, on more machines than the G5
it was made on; then what the manual lists under "What is missing", as far
as MorphOS allows.

### Planned for the next beta: more themes

Asked for by a user on 2026-12-27: themes like Workbench 3.1 and 3.2, and
a MorphOS one. The program has four today, chosen in the settings: day,
night, the grey of Workbench 3.1 and the blue of 1.3.

The plan: a theme with the look of Workbench 3.2 and one with the look of
MorphOS, their colours taken from a real screen of each system and not
from memory. The 3.1 one is there already, so first find out from the
user what it lacks, or whether it is only hard to find. A new theme must
keep the texts, the scroll bars and both kinds of bubble easy to read:
the contrast check that runs on the two Workbench ones covers it too.

## Planned for 1.1: an Opus decoder of our own on MorphOS

The MUI program has one since its first beta: `third_party/opus` and
`core/tg_opus.c`. What is left is to use them in the Intuition program.

The owner's choice on 2026-12-21, after trying 1.0 on the G5: voice
messages heard in the window on MorphOS too, with a decoder inside the
program. Reggae on MorphOS 3.21 reads Ogg Vorbis (ogg.demuxer and
vorbis.decoder are there) but has no Opus decoder, and a Telegram voice
message is always Ogg Opus. Since 1.0 the window hands such a file to
the Workbench and says "No Opus decoder" on the status line, but on a
stock MorphOS nothing plays it: the Workbench's player goes through
Reggae as well.

The plan: libopus and opusfile (BSD-3, which sits fine beside our GPL,
their notice in every package) built for PowerPC into the MorphOS
binary, decoding the downloaded file in slices at the window's quiet
moments, as the AmigaOS 3 player does, and the sound going out through
AHI, or through Reggae's audio.output as plain 16-bit samples. A PowerPC
decodes speech far faster than it plays, so no long wait first. Some
hundreds of KB more in the binary; to measure on the G5. The same code
could later serve AmigaOS 4 and AROS, which today hand voice messages
to a media player.

## Planned for 1.1: views and comments on posts with a link preview

A channel's post shows how many times it was seen and how many comments
it has, but not when it carries a link preview. In the message those two
counts stand after the preview, and Amigram stops reading a preview at
its picture (`tg_mtproto_read_web_page`): what follows, such as the
address and size of a video player, is skipped by looking for the next
message. The text, its styles and the reactions are not affected: the
styles are looked for further on and the reactions are asked for apart.
Found on 2026-12-22 in the log of the MorphOS round and then in the
code; still to be seen on a real channel.

The plan: read the preview to its last byte (`webPage#e89c45b2`: the
player's fields, the duration, the author, the document, the
attributes), so that the views and the comments behind it are read as
after a photo. A preview with an Instant View page (`cached_page`) is
the hard part, since that page is a whole document of its own: there the
counts may stay unknown, and the reader goes on to the next message as
it does today.

## Planned for 1.1: back and forward between chats

Asked for by a user on 2026-12-22: go back to the chat you were reading
before, and forward again, as in a web browser or with the phone's back
button.

The plan: the window remembers the last chats opened, in memory only and
never on disk. Two entries in the Chats menu with their shortcuts, and
two small arrows only where the window has room for them. A chat that
has left the list meanwhile is skipped. Nothing here depends on the
toolkit, so the list of visited chats goes in the shared code, where
another front end can use it too.

## Planned for 1.1: the sender's ID for ARexx scripts

From the same user: command the Amiga by writing to it from another
account of one's own. Most of it is there: "Script for new messages..."
runs a script, `NEWS` gives it the chat's name and the text, `SEND`
answers. What is missing is a safe way to know who wrote, because a name
is all the script gets and anyone can take the same name.

The plan: let the script read the numeric ID of the chat and of the
sender of the last news, without changing what `NEWS` answers today, and
put in the manual an example that obeys one ID, in its private chat
only, and only a fixed list of commands. Amigram itself will not run
commands it receives: whoever got hold of that account would have the
whole machine.

## The 0.5 list: what shipped and what is left over

What a desktop user expects. Planned as 0.2 and shipped as 0.5 on
2026-11-14, together with the topics of forum groups, which earned the
bigger number. What an item still misses is said in its line: those
leftovers are for the releases after 0.5.

In November 2026 a second native client appeared on Aminet, built on MUI
and AmiSSL. Its manual and the API methods its binary calls make a
useful list of what users of the official apps miss here. Its code is
closed; what goes into this program stays our own, under our own
rules: no dependencies, the 68000 lane, six systems.

State checked against the code on 2026-11-08. Already there, so off
this list: captions when sending a photo (the send-photo dialog), and
reading drafts, which no longer stop the chat list (the `draftMessage`
fix of 0.0.98). Done since the beta, on `main`: messages deleted
elsewhere leave the open chat (issue #19), Shift+Enter shows its line
at once (issue #18), and a reply always names the message it answers,
a photo included.

Cheap, protocol only, on the existing window. Half done means part of
it works today:

- search inside a chat and across all chats (`messages.search`,
  `messages.searchGlobal`). Done on `main`: Find in chat (Amiga+S: hits
  in the sidebar, a click shows the chat around the message), Find in
  all chats (Amiga+G: the same list, each hit with its chat's name, a
  click opens that chat on the message), and /find in the text client
  for the open chat. Both page on: a last row, More
  results..., asks for the hits older than the last one listed
  (`offset_id` in a chat; across chats the `next_rate` of the page
  before with the chat and id of its last message, `offset_rate`,
  `offset_peer`, `offset_id`). The search box also
  finds chat names and, on the server, people and public channels
  (`contacts.search`);
- pinned chats at the top of the list and the Archive (`folder_id` 1).
  Pins done on `main`: read with `messages.getPinnedDialogs` at start
  and on Reload chat list, listed first with a pin mark, Pin and Unpin
  in the chat's menu (`messages.toggleDialogPin`), and pins changed on
  another device are read again while running (`updateDialogPinned`,
  `updatePinnedDialogs`). Done after 0.5: Saved Messages pinned (Pin
  and Unpin in its menu, `inputPeerSelf`; the account's own user among
  the pins moves its row up), and the order of the pins changed by
  dragging a pinned row among the others
  (`messages.reorderPinnedDialogs`, every pin in the new order; the
  old order comes back if Telegram refuses). Archive done on `main`:
  Archived chats (Amiga+A) reads folder 1 with `messages.getDialogs`
  and lists it in place of the chat list, Archive and Unarchive in the
  chat's menu (`folders.editPeerFolders`), moves made elsewhere follow
  (`updateFolderPeers`). Done after 0.5: the unread count of the
  Archive on the main list, a thin "Archived chats" line above the pins
  that opens it (Telegram's own count from the `dialogFolder` that comes
  with `messages.getPinnedDialogs`, read again after news in an
  archived chat, a move in or out, or leaving the Archive). Done after
  0.5: more than the most recent 32 chats (16 on 68k), the view's last
  row "More archived chats..." listing the rest like the results of an
  online search, a part at a time (whole pages up to the list's size:
  about 90 chats, 30 on 68k), the same row going on from where a part
  stopped, so none is skipped).
  Fixed on the way: Reload chat list asked its later pages without the
  date of the last dialog, so the server answered with the first page
  again and the list stopped at 30 chats plus the pinned ones (10 on
  MorphOS); the reload, the first login and the Archive now page with
  that date;
- mark as read or unread (`messages.markDialogUnread`), leave a group or
  a channel, delete a chat. Done on `main`, in the chat's menu: Mark as
  unread and Mark as read (`messages.readHistory`,
  `channels.readHistory`), the marks read with
  `messages.getDialogUnreadMarks`; Leave... (`channels.leaveChannel`,
  `messages.deleteChatUser`) and Delete chat...
  (`messages.deleteHistory`, for this account only), both after a
  confirmation. A chat on screen is marked as read on Telegram
  (`readHistory` from the window's idle path). Delete chat... asks
  whether a private chat goes for both sides (`revoke`). The text
  client has /markread and /markunread; leaving and deleting a chat
  stay with the window. A mark
  changed on another device while running is followed
  (`updateDialogUnreadMark`);
- drafts shown and kept in step with the other devices: done in the
  window (`messages.getAllDrafts` at start and on Reload,
  `updateDraftMessage` live, `messages.saveDraft` on leaving a chat and
  on closing, `clear_draft` on the message sent). A draft keeps its
  formatting both ways: what is typed with markers is saved with its
  entities, and a draft with styles comes back as the markers that give
  them again. Done after 0.5: a draft keeps the message it answers
  (`reply_to` both ways: back into the composer's reply, named after the
  message when it is loaded), and Saved Messages has its draft like any
  chat (Telegram names it by the account's own user, asked once a
  session with `users.getSelf`). The text client keeps them too (after
  0.5): text left unsent when F1 to F10 change chat is saved as the
  chat's draft, and a chat with a draft shows it as a "Draft:" line when
  it opens (`messages.getAllDrafts` when the first chat opens, then the
  updates); a message sent there deletes it (`clear_draft`). Drafts in
  forum topics too (after 0.5): saved with `top_msg_id`, read from
  `updateDraftMessage` with its topic, kept per topic in the window and
  in the text client;
- the pinned message under the chat header: done (`messages.search`
  with the pinned filter, asked after the chat opens and on
  `updatePinnedMessages`; a click jumps to it and walks through the
  latest pins; Pin and Unpin in the message's menu,
  `messages.updatePinnedMessage`, Pin asking for both sides or one in
  a chat with one person, `pm_oneside`, and with or without telling
  the members in a group or a channel, `silent`), and a jump to the
  next unread
  mention, the "@" button (`messages.getUnreadMentions`, the count from
  the chat's dialog, `readMessageContents`). Done after 0.5: a mention
  that comes in while the chat is open is read with the chat (its
  `mentioned` and `media_unread` flags kept on the message, and
  `readMessageContents` for the ones newer than the newest message when
  the chat opened, sent with the chat's read); the older ones still
  wait for the button;
- Mute in the chat's menu sent to Telegram: done
  (`account.updateNotifySettings`, the mute alone, for good;
  `updateNotifySettings` followed live; `account.getNotifySettings` the
  first time a chat's mute is needed), and muted chats are marked in
  the list: a grey unread badge, or a small crossed loudspeaker when
  nothing is unread; the mutes are learnt in the background after the
  start, one `account.getNotifySettings` a chat, and follow every
  change after it. Mute... asks for how long: an hour, eight hours or
  for good (`mute_until` on Telegram's clock); the text client has
  /mute, with a time or without, and /unmute;
- an ARexx port: done, AMIGRAM with SHOW, HIDE, OPEN <name>, QUIT, the
  answers UNREAD, CHAT and VERSION, and SEND <chat> <text> behind a
  switch that is off by default, in the settings panel; the window
  open or parked;
- the time zone from `ENV:TZONE` or `ENV:TZ` before the Locale
  preferences: done, for the POSIX form with its summer time, used when
  the machine's clock is not set.

Middle, more interface:

- albums when sending, several photos in one message: done (several
  files picked in the requester with Shift, ten at most; photos leave
  as one album through `messages.uploadMedia` and one
  `messages.sendMultiMedia`, the caption on the first; other files go
  one message each; all to the chat open when they were picked). An
  album, received or one's own, shows as one block: its parts close
  together under one name and over one time (`grouped_id` read behind
  a photo or a file; a column, not a mosaic). Done after 0.5: thirty at
  most, in albums of ten (the caption on the first); albums of files,
  for files picked together or photos sent as files (`messages.uploadMedia`
  with `inputMediaUploadedDocument`, named as `inputMediaDocument` in
  the `sendMultiMedia`; a video goes as a file among them); and several
  icons dropped on the window at once, taken as files picked together;
- select several messages: done (Select in the message's menu, click
  and Shift+click, a bar in the composer's place with Forward, Delete
  and Cancel; one `messages.forwardMessages` and one
  `messages.deleteMessages` or `channels.deleteMessages` for the lot).
  In a chat with one person the question is whether they go for both
  sides or for this account only (`revoke`), and the same question is
  on Delete in the menu of any single message there. Done after 0.5:
  a click in the gutter left of a bubble starts it too (the bubble's
  left edge kept by the paint, `msg_left`);
- open a downloaded file or show it in its drawer: done (Open and Show
  in drawer in the menu of a message whose file was saved,
  `OpenWorkbenchObjectA`, the record in `data/telegram-saved.txt`, a
  confirmation before a program is run). Done after 0.5: the file's
  icon selected in the drawer (`ChangeWorkbenchSelectionA`, AmigaOS
  3.5+ and 4 only: on MorphOS 3.20, Ambient's workbench.library 51.2,
  and on AROS it answers FALSE even for an open drawer, the AROS
  source is a stub, so it is not called there; the drawer opened with
  all its files shown when the file has no icon, `WBOPENA_Show`), and
  on 3.0/3.1 Open hands to MultiView a file a datatype knows (not a
  program or plain binary);
- polls shown and voted: done (`messageMediaPoll` written out as the
  message's text, `messages.sendVote` from the message's menu, the
  answers in the menu's place, `updateMessagePoll` followed while the
  chat is open), and made (Create poll... in the first menu:
  `messages.sendMedia` with `inputMediaPoll`: one answer or several,
  anonymous or public votes, or a quiz with its right answer and its
  explanation), and stopped (Stop poll in the menu of one's own poll:
  `messages.editMessage` with the poll's media alone and its closed
  flag), and voted in the text client (/vote on the last poll shown).
  A quiz's explanation shows once it is answered (`pollResults`
  solution), a poll with public votes says so, and Who voted... (or
  /voters) lists who chose what (`messages.getPollVotes`, the latest
  votes; no further pages yet);
- formatting typed in the composer: done (`**bold**`, `__italic__`,
  `~~strike~~`, `||spoiler||`, one backtick for code and three for a
  block become the message's entities when it is sent, counted in
  UTF-16 units; conservative rules, a switch in the settings), and
  kept by an edit (the message comes back into the composer with its
  styles as markers; `messages.editMessage` with the entities). A spoiler shows as one: a bar until its message is
  clicked, and an edit keeps it. A block names its language
  (`messageEntityPre` with its language, shown as the block's first
  line) and words can be a link (`[words](https://address)`,
  `messageEntityTextUrl`; received, the words are underlined and
  numbered and the address stands under the text), both kept by an
  edit. Done after 0.5: an underline is held (its own mark in the
  transcript, drawn underlined in the text's pen, `++words++` in the
  composer, `messageEntityUnderline`), and an edit keeps the mentions by
  name (the message read once more when the edit begins, the names it
  gives handed to the composer's named mentions, and the edit's
  entities carry them, `inputMessageEntityMentionName`);
- the update notice (its section): step 1 is done. The client looks
  public channels and groups up by name, searches their posts for
  "Amigram" and a version (`contacts.resolveUsername`,
  `messages.search`), takes the highest of the day's round, compares it
  with its own and says it once in the status line and in About, with a
  switch in the settings. It reads a list of up to eight names, one
  channel at each quiet moment; the list is `TG_UPDATE_CHANNELS`, and
  holds @amigram1, the channel that also carries the WEBP datatype;
- stickers through a WEBP datatype where the user has one: done (see
  "let datatypes read what we cannot"). A fallback, never a
  requirement: without a datatype the emoji stays. AROS has a WEBP
  datatype in the system, the other systems need one installed, and
  there the "Sticker pictures" line of the settings offers to fetch
  and install the project's own (webp.datatype 45.3, a separate
  project, fetched from the channel @amigram1 and kept only if its
  hash is the one in `include/tg_version.h`). It is not in the
  archives.

Large, later if at all: chat folders of one's own, scheduled messages, a
calendar, editing the profile, administering groups. Voice messages,
which need an Opus decoder, were out of reach by our rules; they now
play through a media player, and on 68k they may play inside the
window (see "Planned: voice messages heard in the window").

## After the 0.1 beta: skins and translations

Two wishes wait for the beta on purpose. Each touches every colour or
every word the client shows, which is the opposite of the quiet cycle the
beta asks for.

Skins. The window has one look today: the colours of its sixteen pen
roles sit in a table in the code, the context menus follow the screen's
own menu colours, and every text uses the font the screen hands the
window. A skin gathers those choices in a small text file, in `data/` or
in a `Skins` drawer next to the program, which the client reads at start
and Settings can switch. It names the colour of each part of the window
(background, chat list, incoming and outgoing bubbles, text, links,
badges, the selection), so a light theme can sit beside the dark one,
and one skin can simply take the screen's own pens, the way the menus
already do. Fonts come in the same step: one for the chat list and one
for the messages, each with its size, picked with the system's font
requester instead of the screen font for everything. What else belongs
in a skin is still to be defined with the users: bubble corners and
spacing, the shape of the avatars, how dense the list is. One limit stays
whatever the skin says: on a screen with few colours every pen it takes
is one less for avatars and photos, so a skin asks for colours and gets
the nearest the screen can give, as the window does now.

Translations. Every word the client shows is English today and is
written in the code. The Amiga way to translate is locale.library, which
all four systems have: the texts move into a catalog description,
English stays built into the program as the fallback, and a catalog per
language in a `Catalogs` drawer next to the program translates them. The
system's Locale preferences pick the language, and nothing new has to
be installed. Italian comes first, since a good part of the users write
in it, then any language a user offers to translate: a translation is
one text file, turned into a catalog without touching the program. The
text client shares the catalog, and dates and times follow the locale as
well. Languages written outside Latin-1, such as Polish, Czech, Greek or
Russian, waited for the second codepage in "Letters outside Latin-1"
below, on `main` for 0.8 with Polish as the first of them.

Started after 0.6, translations first and skins after them. The texts
are in locale/amigram.cd, the Italian catalog in locale/italiano.ct, and
scripts/catalog.py, ours, writes include/tg_strings.h (each text's id
and its English form) and Catalogs/<language>/amigram.catalog, checking
that a translation keeps every printf conversion of the English text
in the same order, its number of requester buttons, the spaces and line
breaks at its ends and the 47 letters of the status line. Translated:
the window (menus, context menus, Settings, status lines, requesters,
dialogs, the login and QR screens, dates), what the session says in the
window and in the text client (media labels, polls, service lines as
whole sentences with a form for the reader's own, Saved Messages, the
reasons of a failed login, photo or update) and the text client itself
(the login, the chat list, /help, every command's answers), some 1250
texts, Italian complete. The catalog is Latin-1; a text joined to
Telegram's own goes in as UTF-8, and the text client turns its texts
into UTF-8 under --charset utf8. The 68000 package opens locale.library
too and carries a smaller catalog, with only what the text client says.
The self-tests run with a catalog as well
(TG_CATALOG=Catalogs/italiano/amigram.catalog on the host): the window's
layout checks, and for the session a check that every service line fits
and ends on a whole letter. Not yet seen on a real Amiga in Italian.
The update from inside Amigram brings the catalogs with the program:
the signed manifest names them ("cat-" lines for the window packages,
"catt-" for the 68000 text client), and each goes into
Catalogs/<language>/ after the same size and SHA-256 check, the drawer
being the language the catalog itself names. Tried live with the test
account, Saved Messages standing in for the channel: the program and
the Italian catalog installed, a catalog naming a path left out.

After 0.7: nine more languages (Danish, German, Spanish, French, Dutch,
Norwegian, Portuguese, Finnish, Swedish), every text, made with an LLM
and checked by the self-tests with each catalog (layout, status line,
service lines); a reading by speakers of each language is still to
come. The drawers under Catalogs/ are named without accents
("francais"), as the .ct files are: an archive made on the Mac would
carry the accent in the wrong letters, so Amigram looks for the name
with accents and then for that one. "Language..." in the Settings and
/language fetch the catalog of the running version for the Locale's
language from the update channel; an update fetches only the catalogs
of the Locale's languages. The 0.7 clients read a manifest of 32 lines
at most, so it holds twelve languages: past them the catalogs need a
manifest of their own. Polish, the eleventh, came with its letters for
0.8 (see "Letters outside Latin-1"), in ISO-8859-2 as the systems' own
Polish catalogs; catalog.py writes a catalog in the set its codeset
names.

## Done for 0.0.95: two-step verification on slow 68k

Signing in with Two-Step Verification derives the key with PBKDF2 (100000
iterations of SHA-512). On a stock 14 MHz 68020 that is roughly forty
minutes, and Telegram expires the SRP challenge long before it ends, so the
password can never be checked (a field report from a 68020 saw exactly that:
no error, just an expired session at the end of the wait).

The wait itself cannot shrink much -- the HMAC midstates are already
precomputed, so each iteration is down to two block transforms. What can
change is the ORDER. The slow derivation depends only on the password and
the account salts, both stable; only srp_id and srp_B expire. So:

1. fetch `account.getPassword`, keep the salts;
2. run the PBKDF2 derivation;
3. fetch `account.getPassword` again for a fresh srp_id and srp_B;
4. compute the SRP proof (short exponents, comparatively quick) and send
   `auth.checkPassword` straight away.

That turns a guaranteed failure into a long but completable login. It needs
`tg_mtproto_srp_make_proof` split into a derivation step and a proof step.

Now on main, a little further than planned: A = g^a and v = g^x do not
depend on the challenge either, so they are computed with the derivation,
and after the fresh `account.getPassword` only one exponentiation is left
(about a second on a Vampire, half a minute on a 14 MHz 68020). The
connection is closed during the wait, with the session saved, and opened
again for the fresh challenge; if the salts changed in between, the
password was changed elsewhere and the client says so. Confirmed on
2026-10-01: a login with Two-Step Verification went through on a stock
A1200, from the text client, in 35 minutes.

## Done in 0.0.92: link previews

First field feedback on 0.0.9: link previews pasted into chats show up
for some links and not for others. The ones that appear are not link
previews at all; they are real attached photos with a caption (the usual
news-channel format), which the inline-photo pipeline renders. A bare
pasted link arrives as `messageMediaWebPage`, which the client currently
skips entirely, by design; the bubble shows only the clickable URL.

Plan, in order:

1. DONE. `messageMediaWebPage` is parsed and the bubble carries the site
   and title on one bracketed line with the first description line under
   it. Constructors verified at the source first: messageMediaWebPage
   `ddf10c3b`, webPage `e89c45b2`, and the three that carry nothing to
   show, `211a1788` / `b0d13e47` / `7311ca11`. The walk stops right after
   the photo and never enters `cached_page`, the Instant View article,
   which is a recursive tree of page blocks and would cost more than the
   whole feature. Both clients show both lines: the plan had said the TUI
   would show the title only, but the TUI word-wraps since 0.0.9, so
   giving it less would have been extra code for less information.
2. DONE, and it cost nothing. A webPage photo is a plain Photo, so
   reading it hands the existing bounded pipeline exactly what it already
   knows, under the same Inline photos setting.
3. DONE for 0.0.93: `updateWebPage` and `updateChannelWebPage` complete a
   pending preview in the open chat, matched by its 64-bit webpage id.
   Both received messages and our own send echoes gain the title,
   description and optional photo; the TUI updates its cached transcript.
   Real-system validation remains part of the 0.0.93 release gate.

Even complete, previews will stay per-link: the server builds them from
the target page's metadata, so pages without usable metadata show none
(`webPageEmpty`, same as official clients), pending ones arrive later
(`webPagePending`), and a sender can disable the preview per message.
This moves link previews out of the Tier 4 "degrade to a link line"
non-goal on the strength of the field reports.

## Done: GitHub link in About

About names the repository since the 0.1 beta. The plan as it was
written:

The About requester credits the author, the contributors and the
testers, but never says where the project lives. Add the repository URL
(https://github.com/kaffeine1/telegram-amiga) so a user who wants to
report something or fetch a newer build reads the address right there;
it is the same place the manuals and the Aminet readme already point to.

## Done in 0.0.91: captions when sending photos

A photo carries a caption since 0.0.91: the send-photo dialog in the
window, `/photo <path> [caption]` in the text client. The plan as it was
written:

Requested alongside the 0.0.9 feedback: let the user attach a caption to
a photo they send. The wire side is already there; both media writers
(photo and document) call `messages.sendMedia` with an empty caption
string today, so the protocol work is filling one field the client
already sends, plus the composer's existing UTF-8 conversion. Received
captions already render under the inline photo. The real work is the
input surface:

- GUI: whatever sits in the composer when the photo send is confirmed
  becomes the caption, after a one-line confirm requester when the
  composer is not empty (so an unrelated draft is never swallowed).
  Applies to Send photo..., the context-menu entry and the Workbench
  drop alike; the status line says when a caption went along.
- TUI: `/photo <path> [caption words...]`, everything after the path is
  the caption.
- The over-10-MiB fallback that sends a photo as a document carries the
  same caption.

## Mostly done: video messages, details and hand off to a player

Since 0.0.92 a video shows a frame, with its length and size beside it,
and since 0.5 a downloaded file opens from its message through the
Workbench. On `main` for the next release, at a user's request: Play at
the top of a video's menu downloads the video when it is not here and
then hands it to the player chosen in "Settings > Media player..."
(MPlayer, say), or to the Workbench when none is chosen; the player runs
as a process of its own, with the file's path as its argument. Voice
messages and audio files have the same Play. The details line carries the
resolution beside the frame, and since 1.0 a video Telegram marks
streamable plays while it downloads: the window feeds the player through
PIPE: as the pieces land and starts it once the rest will be here before
the player gets there; a player slower than the line is fed from the file
after the end.

A video arrives today as a plain `[File]` with its name and size, which
tells the user nothing about what a slow line is about to spend minutes
on. Three things make it a real message, and most of the machinery is
already in the tree:

- The still frame, inline. `tg_mtproto_read_document` already walks the
  document's `thumbs` vector and skips each entry; picking the best one
  instead hands a normal photo to the 0.0.9 pipeline, stripped preview
  included, under the existing Inline photos preference.
- A details line: duration and resolution from `documentAttributeVideo`
  (only the filename attribute is parsed today) next to the size and the
  format, which is free because the parser already reads the mime type
  and nobody uses it.
- Download and play: fetch with the same bounded, cancellable engine as
  any other file, then hand the result to a player command the user sets
  once, through the same SystemTags path that opens links since 0.0.8.

The split is not 68k against PPC, it is what the player on that machine
can decode. AmigaOS 4, MorphOS and AROS play what Telegram sends, so
there the feature is complete. Fast 68k systems (an accelerated 040 or
060, Vampire, PiStorm) play the formats they were always good at, which
is what RiVA exists for; H.264 is out of their reach, so they get the
frame, the details and the download, and play whatever their own player
handles. One implementation, each machine takes what it can.

No codec and no transcoding goes into the client: that is a different
program, several times this one's size, against the zero-dependency
rule. A hosted transcoder was considered and dropped on purpose. It
would cost real money in proportion to how popular it got, it would make
the project an intermediary for whatever users pushed through it, it
would end the claim that nothing of ours ever sees your media, and it
would make the headline feature die the day the bill went unpaid. The
conversion recipe belongs with the user instead: the download drawer is
configurable onto a network share, and Saved Messages already works as a
two-way drawer between the Amiga and a machine that has the CPU.

## Done in 0.5: the update notice; done after 0.6: self-update

Step 1 shipped in 0.5 and reads the channel @amigram1, where the release
posts go; steps 2 and 3, the update fetched, checked and installed, are
on `main` for the next release ("Done after 0.6: the update from inside
Amigram" above). What follows is the plan as it was written.

A user asked for automatic update download and install, the way another
actively developed Amiga program does it. Worth doing, but staged, and
not through HTTPS: the TLS path is compiled out on every lane
(`ENABLE_TLS ?= 0`), and switching it on would mean a CA bundle and a
new attack surface on the slowest machines.

The natural channel is the one the client already speaks. Releases get
announced on Telegram, on one channel or on several (the notice reads a
list, so the same announcement can live where each community already
is); resolving a public channel by username and reading its history is
existing code, and fetching the attachment is the same bounded,
cancellable, multi-DC download used for any file. A group can be in the
list as well, with one difference to keep in mind: in a channel only its
administrators post, in a group any member can write the words that
raise the notice. The notice only says that a version exists, so the
worst a false one does is send somebody to look.

1. Notice only: read the latest published version, compare it with
   `TG_VERSION`, and say that a newer one exists and where to get it.
   Nothing is downloaded and nothing is executed, so this carries no new
   risk and already covers most of the convenience.
2. Fetch to a drawer: download the new executable next to the current
   one and let the user put it in place. Still no automatic swap.
3. Verified self-install, opt-in and off by default.

Step 3 is a remote code path and needs a real trust anchor, not just
"the right channel": an RSA signature over the binary, verified against
a public key built into the client. The primitives are already in tree
(SHA-256 in `tg_mtproto_crypto.c`, the public-exponent modular
exponentiation in `tg_mtproto_rsa.c`). The cost is operational rather
than technical: a signing key that has to stay safe for as long as the
project ships updates.

Amiga specifics for steps 2 and 3: an executable can be replaced while
it runs, since LoadSeg reads it into memory, but AmigaDOS `Rename` does
not overwrite, so the sequence is download, verify, keep a backup of the
current binary, then swap. Updates carry the executable alone, not the
`.lha`, because the client has no archive extractor and shipping one
costs size and licensing. On a slow link half a megabyte is minutes, so
the transfer stays cancellable and off the event loop, like every other
transfer since 0.0.8.

Step 1 as built for 0.2: the announcement is a channel post that says
"Amigram" and the version ("Amigram 0.3 is out"); the client searches
the channel for the name, so posts in between do not hide it, and takes
the highest version among the newest five hits. The channel is looked
up by name once and its id kept in `data/telegram-update.txt`, with the
day of the last look, the version found and the one already told. A
look happens a minute after the start at the earliest, never while
typing or during a transfer, and once a day at most.

Timing: step 1 fits a 0.0.9x cycle. Steps 2 and 3 belong after the
0.1 beta, whose gate asks for no known freeze and a quiet cycle, which
is the worst moment to add a path that installs code.

## Planned: send IFF pictures as photos (PNG done in 0.0.93)

On `main` for the next release: a picture is known by its content,
whatever its name, and goes up under a name that ends the way its
content says, since Telegram refuses a photo it has never seen when the
name it is uploaded under has no ending it knows (none, .iff or .txt
among them).

JPEG and PNG can be sent as photos in the 0.0.93 candidate. Other image
formats still go out as documents; IFF conversion remains planned below.

The upload itself is format agnostic, it is bytes plus
`inputMediaUploadedPhoto`, so the work splits in two very different
halves.

PNG is the cheap half and is DONE in 0.0.93. Telegram accepts it as a
photo and re-encodes it server side, so the client only recognises it
(the eight-byte signature, then IHDR for the dimensions, then the chunk
walk to IEND so a truncated file is refused before the upload) and lets
the existing upload run. The gate reads bytes rather than names, applies
Telegram's own limits from the header (width plus height at most 10000,
at most 20 to 1, verified at core.telegram.org), and turns the server's
refusals (`PHOTO_INVALID_DIMENSIONS`, `PHOTO_EXT_INVALID`,
`IMAGE_PROCESS_FAILED`) into sentences.

The photo size limit stays at 10 MiB; larger originals go as documents.
"Save photo as..." follows the received JPEG/PNG signature and copies the
bytes unchanged. A photo re-encoded by Telegram cannot supply the original
PNG; sending it as File and using Download preserves that original instead.

IFF ILBM is the interesting half, and the one that matters on this
platform: it is what an Amiga actually produces, and Telegram will
never accept it. That needs an encoder of our own, which sounds worse
than it is. A PNG can be written with stored, uncompressed deflate
blocks, so the whole writer is a CRC32 table, an Adler-32 sum and three
chunks, with no compressor at all. A palette ILBM maps onto an indexed
PNG with a PLTE chunk, which keeps a 320x256 screen near 80 KB; the
truecolour path costs roughly 245 KB for the same size. Both are fine
to upload, and it would let people send their own screens and artwork
as pictures rather than as attachments.

Anything we cannot turn into a picture keeps going as a document,
unchanged.

## Read PNG, and WEBP: stickers through a datatype since 0.5

WEBP was settled another way: since 0.5 a sticker's still is read
through a WEBP datatype where the system has one (the next section). A
PNG reader of our own is still not written.

Reading and writing are not the same problem, and until 0.0.92 only the
writing half was on this list. The section above covers sending a PNG,
which needs no decoder at all: Telegram re-encodes it server side, so
the client only recognises the signature and lets the upload run.

Reading one is new here, and the reason it is worth writing down is
that we own the expensive half already. `third_party/puff` is Mark
Adler's reference inflate, 840 lines, in the tree since the MTProto
gzip work. A PNG decoder on top of it is unfiltering (five filter types
per row), the palette, greyscale and truecolour pixel layouts, and
Adam7 if we want interlaced files: a few hundred lines, not a few
thousand, and it inherits puff's virtue of being small rather than
fast, which is the right trade on these machines.

What would it buy? Nothing for photos, which always arrive as JPEG
because the server re-encodes them. The case is document thumbnails,
and 0.0.92 taught us not to assume: a sticker's thumbnail turned out to
be WEBP, that is the format of the source file rather than JPEG. If
thumbnails inherit the source format generally, a `.png` sent as a file
has a PNG thumbnail and lands in exactly the same hole. The `doc:` log
line added in 0.0.92 prints what a thumbnail actually is, so the next
field run answers this with evidence instead of reasoning.

WEBP is a different question and the answer is different too.

The licence is not the obstacle. libwebp is BSD-3, which sits fine
beside our GPL. The obstacle is what a WEBP decoder is. Lossy WEBP is a VP8
keyframe: a boolean arithmetic decoder, inverse DCT and Walsh-Hadamard
transforms, the full set of intra prediction modes and a loop filter,
several thousand lines. Lossless WEBP is an unrelated format in the
same container, with its own LZ77, Huffman coding, colour transforms
and colour cache, and worth another couple of thousand. The sticker
thumbnail we caught was VP8X, the extended container, which means the
alpha chunk on top of one of those two. So it is not one decoder, it is
two and a half.

Size is only half of it. The boolean decoder is bit-serial with a
multiply in the inner loop, which is precisely the shape a 68030 is
worst at. On PPC and on the AROS lanes it would be fine; on the machine
that most wants cheap pictures it would be seconds per sticker. A
feature that only works on the fast lanes is not one this project
should carry, so WEBP stays where the roadmap already put it: not
planned.

One consolation looked worth measuring rather than dismissing: a
`photoStrippedSize`, the inline blurred preview, is a JPEG whatever the
sticker is and costs no request, and forty pixels of strong flat colour
might have read as the right shape under the emoji. Measured on
2026-09-03 and it does not exist: every sticker in the first field log
came with `stripped=0`. The server sends no blurred preview for a
sticker at all, so there is nothing to show. The parser still keeps
those bytes when a sticker carries them, and a self-test pins that, so
the zero is the server's and not ours; but the question is closed.

The same log settled GIFs, which share the video path: three of eight
carried a `photoSize` the pipeline could fetch and got their frame, five
carried nothing downloadable, most likely `videoSize` entries only,
which we do not decode, and keep the `[GIF ...]` label. That is the
rule working as written, not a gap to fill.

## Worth deciding: let datatypes read what we cannot

DECIDED, and done for stickers in the 0.2 cycle, in the shape described
below. `core/tg_image_dt.c` asks `datatypes.library` for the pixels of a
file (`PDTA_DestMode` V43, one `PDTM_READPIXELARRAY` for the whole
picture as ARGB, alpha blended over the chat's background), a sticker's WEBP still is offered
to the photo pipeline only after a tiny WEBP has been opened that way
once (`tg_image_dt_reads_webp`), and what the datatype gives is written
as the photo's canonical cache, so each sticker is read once. It sits
behind "Show inline photos" and its own "Sticker pictures" switch, off
by default on a 68k below the 68040 (the processor decides, not the
screen). One thing below turned out differently: AROS ships a
WEBP datatype of its own, so the AROS lanes show stickers with nothing
installed. And a second one: the datatype recommended below is not the
one the client offers. Ours (github.com/kaffeine1/webp-datatype, libwebp
behind a datatype for AmigaOS 3, AmigaOS 4 and MorphOS) came out of
this cycle, and the settings offer to fetch it from a Telegram channel
and to install it (`tg_gui_session_install_channel_files`: two files,
pinned by SHA-256, all or none, never over a file already there).
What follows is the reasoning as it was written.

Asked whether anything on Amiga reads WEBP outside this client, and the
answer turned out to be yes, twice, and the second one is usable.

Wayfarer reads WEBP, since version 1.4 in October 2020, but it does it
inside WebKit, so nothing outside the browser can call it. The one that
matters is **WarpWebP.datatype**, version 45.5 of January 2024, which
covers 68k, PPC/OS4, PPC/WarpOS and PPC/MorphOS and wants a 68020 or
better. There is an older WebP datatype and a webpconv tool from 2010
as well. A datatype is exactly the Amiga answer to this problem: any
program can open any format the user has installed, through an OS
library, without knowing anything about the format.

So the option is not "write a VP8 decoder", which the section above
rightly refuses. The option is to ask `datatypes.library` to decode
what our own decoders cannot, and to keep everything else as it is.

The shape it should take:

- Our JPEG path does not move. tjpgd is zero dependency, works on a
  stock machine with nothing installed, and decodes at 1/8 and 1/4
  scale so memory stays bounded. That is the primary path and the only
  one photos ever need, since photos always arrive as JPEG.
- A datatype attempt becomes the fallback for a format we cannot read:
  a sticker's WEBP thumbnail today, a PNG thumbnail if those turn out
  to exist. `picture.datatype` in V43 mode hands back RGB, which is
  what the pipeline already consumes after a decode.
- No datatype installed means the attempt fails cleanly and the bubble
  keeps its text label, which is exactly what happens now. Nothing
  regresses for a user who installs nothing.

What has to be weighed before doing it, because none of it is free:

- It would be the first soft dependency in a client whose whole point
  is needing nothing. It stays honest only if it degrades in silence,
  never nags, and never becomes the path anything requires.
- `picture.datatype` differs across AmigaOS 3, AmigaOS 4, MorphOS and
  AROS in tags and in how the pixels come back. Four lanes, one code
  path, and the usual crop of small incompatibilities.
- A datatype decodes at full size, with no scaled mode to ask for. A
  320x320 sticker is around 300 KB in truecolour. Bounded, affordable
  one at a time, but it wants a hard size cap before it is let near the
  8 MB lane.
- Speed on 68k. WarpWebP needs an 020 at minimum, and a 320x320 sticker
  on an 020 will not be quick. It belongs behind the Inline photos
  setting, and on 68k probably behind an explicit opt-in.
- AROS is not covered by the Warp datatypes, and no WEBP datatype for
  it has been checked. The AROS lanes would simply keep the label.

Worth noting what else the same door opens: a PNG datatype is common
enough that this may cover PNG thumbnails without us writing the
decoder in the section above. The two are not rivals, they answer
different questions. Ours would work with nothing installed; this one
works with whatever the user already has, including formats we will
never support.

Not for 0.0.92, which is at full scope. Placing it is a decision, not a
detail: it is the first crack in a rule the project has kept from the
start.

## Planned: find out what caps transfer speed

A field measurement on MorphOS: a speed test running on that same
Amiga, over that same stack and that same line, reports about 90 Mbit/s
with a 6.71 ms round trip, while our transfers sit around 320 KB/s,
which is 2.6 Mbit/s, under 3 per cent of it. Another Amiga program
reaching 90 Mbit/s on the machine settles the question of whether
bsdsocket, the interface or the line can go faster: they can. The same
ceiling shows on every architecture, which points the same way. What
holds us back is ours.

What the code does today. A part is 64 KB (32 KB on m68k). Uploads are
strictly serial: build the part, send `saveFilePart`, wait for the
`boolTrue`, then the next one. Downloads are one step better, since
0.0.8 keeps exactly one chunk prefetched while the current one lands.
Telegram itself allows parts up to 512 KB and several requests in
flight.

The arithmetic is the interesting part. 320 KB/s in 64 KB parts is five
parts a second, so 200 ms per part, against a round trip of under 7 ms.
The network wait explains about three per cent of that time. So the
first move is NOT to make the parts bigger or to pipeline harder: it is
to find out where those 200 ms actually go, the same way the photo
pacing work did it, by timing each cost centre of one part separately.
Building the query, our own AES-IGE and SHA-256 over the payload, the
socket write, the wait for the reply, the read back.

There is already one suspect worth timing first, because it fits every
piece of the evidence. `tg_mtproto_recv_exact` loops until it has the
whole chunk, and each turn of that loop calls the platform receive,
which on every lane does a `WaitSelect` and then a `recv`. The stack
hands over what has arrived, typically around an MTU, so a 64 KB chunk
costs roughly forty-five `WaitSelect` calls, each one a trip through
the scheduler and back. A few milliseconds apiece is all it takes to
account for the whole 200 ms, it would scale with bytes rather than
round trips exactly as observed, and being in shared code it would cap
every architecture at the same place, which is precisely what the field
reports say. If that is confirmed, the fix is small: try the receive
first and only wait when the socket is actually dry, and give the
socket a bigger receive buffer so each wake brings more.

Whatever the measurement says, the fixes follow the answer. If the wait
dominates, bigger parts and more requests in flight are the lever, and
the upload side has no pipelining at all to lose. If our crypto
dominates, that is a completely different job, and on PPC or a Vampire
it eventually means using what those chips actually have. Either way
the transfer has to stay inside the non-blocking pump, because the
window must keep breathing while a file moves.

No promise about the number that comes out: a retro machine will not
saturate a 90 Mbit line, and it does not need to. But under three per
cent of it is not a hardware limit, it is something we are doing.

**First measurement (2026-09-23).** A measurement build now logs, for
every part, the wait for the reply, the rest of the reply, the socket
reads, the send, the crypto, the file write and the time between two
parts. Run on a desktop machine over an ordinary line, a 64 KB download
part takes about 150 ms: 125 of them are spent waiting for Telegram to
start answering, 17 receiving the 64 KB in 29 socket reads, 3 or 4
decrypting, and almost nothing else. Uploads show the same shape, about
50 ms per part of which 47 wait for the acknowledgement. The prefetch
from 0.0.8 does not change it, because the next request leaves only
after the current reply has landed, so there is never more than one in
flight. That caps downloads near 410 KB/s even on a fast machine, and
the Amigas reach 320: the answer points at the wait, not at the socket
reads the section suspected. The same build on real AmigaOS 3 and
MorphOS hardware will say how much of the remaining gap is ours; the
lever this points at is keeping several requests in flight, which costs
almost no memory, since the replies still arrive one after another on
the same connection.

**On real hardware, the same day, downloading one 4 MB file from the
GUI.** A PiStorm running AmiKit reaches 119 KB/s, and 72 per cent of
each part goes to repainting the whole window for the new percentage. A
Vampire reaches 62 KB/s in the GUI and 82 in the text client: the
repaint costs it 259 ms per 32 KB part, and our own crypto another 155
to decrypt it, six times what the PiStorm needs. A MorphOS machine
reaches 356 KB/s, with the wait for Telegram at about half of each part
and the repaint at a quarter. The socket reads the section suspected
take a few milliseconds everywhere. The levers are listed under 0.0.95.

## Design direction: closer to the desktop client

The GUI should read as Telegram to someone who already uses Telegram,
so the desktop client is the reference for layout, hierarchy and where
things live. As a reference, not as a source: the note at the end of
the emoji section applies to pixels as much as to code.

Aiming for the same visual vocabulary is not the same as aiming for the
same pixels, and on this hardware the difference matters. A paletted
screen has a pen budget, there is no alpha blending to lean on, the
font is fixed width, and an AmigaOS 3 window can be 640 by 256. So the
rule is that the layout and the hierarchy travel, while the chrome gets
translated: what the desktop does with a gradient and a shadow, we do
with a pen role and a border, and the low end drops the decoration
without ever losing the arrangement.

Much of it already lines up: the dark theme, the sidebar of avatars
with names and unread pills, our own messages right aligned in the
accent colour against incoming ones on the surface colour, day
separators, delivery ticks, the typing line, the reply strip over the
composer and the scroll-to-bottom button carrying its unread count.

The gaps worth closing, cheapest and most visible first:

- Consecutive messages from the same sender still repeat the name.
  Grouping them the way the desktop does is a small change to the
  bubble geometry, it is the single most recognisable difference in a
  busy group, and it buys back vertical space, which on a 640 by 256
  screen is worth having on its own.
- The chat header carries no avatar yet. That has its own entry above.
- Bubbles are plain rectangles. Clipping the four corners costs a
  handful of pixels and no new pens, and it is most of what makes a
  bubble read as a bubble.
- The composer has no attach or emoji buttons, so the actions that the
  desktop puts in reach live only in menus and the right-click popup.
- The pen roles were chosen by us. Mapping them onto the desktop's dark
  palette would cost nothing at runtime and would settle a lot of small
  inconsistencies at once.

Optional and only where there is room: the desktop puts the sender's
avatar beside incoming bubbles in groups. That eats horizontal space a
small screen does not have, so it belongs behind a width check if it
lands at all.

## Planned: stickers inline, and emoji that look like emoji

Two field requests that share a renderer.

A sticker arrives as a document, so today it shows as a plain file
label with a filename, which tells the reader nothing about what was
sent. Three steps, in order of what they cost:

1. DONE in 0.0.92, and it grew past the sticker. The parser was already
   walking the whole attribute vector to reach the filename, so it now
   keeps what it walked past: the sticker emoji, the clip duration and
   geometry, the voice flag. The bubble says what the thing is rather
   than naming a `.webp`. One display fix rode along, since an emoji
   with no Latin-1 shape used to leave the space that introduced it
   behind, in any text and not only here.
2. NOT POSSIBLE for a sticker, and the field said so plainly. The
   machinery shipped in 0.0.92 and it gives a video its frame: the thumbs
   vector is selected exactly the way a Photo's sizes are, the thumb
   wears the Document's identity, and the only thing that changes on the
   wire is the location constructor, `inputDocumentFileLocation` instead
   of `inputPhotoFileLocation`, same four fields.

   The caution about formats was right and the guess about why was
   wrong. `photoPathSize` was indeed already undownloadable, but a
   sticker also carries an ordinary `photoSize` that looks perfectly
   fetchable and is not: on 2026-09-01 a test run left a 320x320 VP8X
   WEBP with an alpha channel sitting in the photo cache, fetched as a
   JPEG and refused by the decoder. So a sticker's thumbnail is never
   offered to the pipeline now. It would cost a download per session, on
   the lanes least able to afford one, to arrive at the emoji label
   anyway. That covers all three sticker kinds, since WEBP, Lottie and
   WEBM are one kind here.

   The picture is exactly one WEBP decoder away, and point 3 below still
   says we are not writing one. Two things came out of the hunt and both
   stayed: the client now says in its log what a document's thumbnail
   actually is, and a bubble stops reserving space for an image every
   size of which has been refused.
3. Not planned: WEBP, the gzipped Lottie of animated stickers and WEBM
   video stickers. We have no decoder for any of them, and animation is
   not what this client is for.

Emoji already do more than they appear to: 112 codepoints are mapped by
hand to text emoticons, so a grinning face reads as `:D` and a heart as
`<3`, and symbols with no sensible shape become a neutral placeholder
instead of a question mark, which would read as lost text. Two separate
jobs remain, and the less obvious one matters more.

Sending them is DONE in 0.0.93. The composer stays a Latin-1 buffer;
an emoji in it is a two byte escape (a C1 prefix no keymap emits plus
an index byte, with '@' left out so the mention popup never wakes),
which the backends measure and draw as one square cell of the font
height, the wrap never splits, the caret steps over whole, and the send
path expands to the codepoint's UTF-8. The picker is the panel the plan
described minus the category edge, which 109 glyphs do not need: the
recent row first, then the sheet, arrows and ENTER, ESC, a click, and
recents saved in data/telegram-emoji-recent.txt. The glyphs are Noto
Emoji reduced to 16 pixels, on one shared palette, OFL 1.1, generated
by scripts/gen-emoji-sheet.py from the emoticon table so the two stay
in step; the three table entries with no Noto image (two arrows and a
check mark) remain text only.

## Planned: voice messages heard in the window

A voice message is Ogg Opus, and on `main`, for the next release, Play
hands it to the media player of the settings. On MorphOS, AmigaOS 4 and
AROS that is MPlayer or its kin, which decode Opus, and there it is
enough. On a classic Amiga there is hardly a player that does, so the
second step is to hear it inside the window: a play and stop control on
the voice bubble, the sound through AHI the way the notification sound
already goes.

The decoder is not ours to write first. opusfile.library 1.0 is on
Aminet since 2026-11-02 (util/libs/opusfile.lha, by the author of the
other native client): libopus in fixed point, no FPU, one build per CPU
from the 68000 to the 68060, 48 kHz 16-bit output, and it takes a memory
block as its input, which is how a downloaded voice message would reach
it. It exists for 68k only. The client opens it when it is there and
says where to find it when it is not, the datatypes' rule: a help,
never a requirement. Nothing of it goes into our packages before its
licence is read.

What each processor can do decides how it plays, chosen at run time:

- the 68000's text client: no sound. Play hands the file to a player,
  as in the window.
- a 68020 or 68030 at Amiga speeds: decode the whole message first, into
  a buffer in memory, with a progress in the status line, and play it
  when it is decoded. The library's own figures are from a Vampire,
  where speech decodes at 5.6 times real time; a stock A1200 is many
  times slower, so a short message may take tens of seconds there. That
  is a guess to measure before promising anything, and the buffer
  (about 96 KB a second at 48 kHz mono, 16-bit) needs a ceiling on the
  8 MB machine: a long message plays in parts or is refused with a word.
- a 68040, a 68060, a Vampire, a PiStorm: decode while it plays, a
  little ahead of the sound, at the window's quiet moments.
- PowerPC and AROS: the media player, unless a library for them turns
  up; an Opus decoder of our own (libopus is BSD) would cover every lane
  without dependencies, but it is a lot of code and of arithmetic, and
  the players already do it there.

The rest is ordinary: one message plays at a time, opening another chat
stops it, and the play control shows only where AHI and the library are
there.

Done on 2026-12-18, as above, with Play and Stop in the message's menu
(the control on the bubble itself is left for later) and the sound
halved to 24 kHz mono, which keeps a 68020's buffer at 48 KB a second.
Tried with the self-tests and built on every lane; not yet heard: the
library is a program from outside, so the first run is the owner's, on
a real machine or in the AmigaOS 4 emulation, with
`Amigram --voice-play` and then a voice message in a chat.

## Planned: sending stickers

On `main` for 0.8, the short way: the paperclip's Sticker... reads
`messages.getFavedStickers` and `messages.getRecentStickers` (in that
order, doubles left out, twelve at most, the menu's limit) and GIF...
`messages.getSavedGifs`, each time the menu opens, so a file reference
is always fresh; the one picked goes with `messages.sendMedia` and
`inputMediaDocument`. Send this sticker / GIF on a received one is
`messages.forwardMessages` with `drop_author`. Location... sends
`inputMediaGeoPoint`, the degrees turned into IEEE doubles with integer
arithmetic (no FPU on these lanes), and a received `messageMediaGeo`
reads as "[Location lat, long]". A file named .gif goes up as
`image/gif` with `documentAttributeAnimated` and no `force_file`, as
the phones send a GIF. The text client has /sticker [n], /gif [n] (the
list read again once on FILE_REFERENCE_EXPIRED) and /location. What
follows, the panel with the sets, is planned for the release after
0.9 (see "Planned for the next release: the sticker panel").

Asked for on 2026-11-15, after it turned out that the other native
client sends them since its 0.3.5 (a sticker panel beside the emoji,
with recent ones, favourites and a search of the sets). Here a sticker
is shown since 0.5, through a WEBP datatype, and is never sent. The
wire side is small; the work, and the care, is in the panel, because
the same panel has to make sense on a 7 MHz 68000 and on a G5.

What travels:

- the list of the user's sets, `messages.getAllStickers`, with its hash
  so an unchanged list costs one short answer; kept in `data/` between
  runs;
- the stickers of one set, `messages.getStickerSet`, asked when the set
  is opened in the panel and not before. A set can hold a hundred and
  twenty stickers or more, each a whole `document` in the answer, so the
  answer is the size to plan for: the reply buffers of the 68k and
  LOWMEM profiles, and the small replies MorphOS keeps since the
  bsdsocket hunt, decide whether a big set is read whole or refused with
  a word;
- recent and favourite stickers, `messages.getRecentStickers` and
  `messages.getFavedStickers`: short lists, the first tab, and on a slow
  machine the only one most people need;
- the send, `messages.sendMedia` with `inputMediaDocument` (the
  sticker's id, access hash and file reference), in reply or not, into
  a topic like any message. A file reference expires: on
  FILE_REFERENCE_EXPIRED the set is read again once and the send tried
  again, then the status line says so.

What each machine shows, chosen at run time from the processor and the
screen, never from the build alone, the way "Sticker pictures" is
already off by default below the 68040:

- the 68000 and its text client: no panel. A later `/sticker` could
  send one of the recent stickers by its emoji, which is all a console
  can show. Not before the window has it.
- a 68020 or 68030 at Amiga speeds (a stock A1200): the panel shows each
  sticker as its emoji, a grid that costs nothing to draw, and the
  picture of the one under the cursor only when asked. A WEBP still
  takes seconds there, a page of thirty would take minutes.
- a 68040, a 68060, a Vampire, a PiStorm: pictures, decoded one at a
  time at quiet moments (the avatar build's discipline: never while
  typing, never while a menu is open), the page on screen first, each
  kept in the photo cache on disk so a set opens fast the second time.
  The emoji stands in until its picture is ready.
- PowerPC and the AROS lanes: the same, with a larger page and a
  shorter pause between pictures; still lazy, since a set's thumbnails
  are a hundred small downloads before they are a hundred decodes.

Limits that hold everywhere: pictures only where a WEBP datatype reads
(the settings offer this project's own where there is none, AROS has
its own); an animated or video sticker shows its still and is sent like
any other; the thumbnails are the small ones Telegram serves for the
panel, not the stickers themselves; memory for the panel is a fixed
page, not a set, and on the 8 MB A1200 the panel must not cost more
than a chat with photos does. Searching and adding sets
(`messages.searchStickerSets`, `messages.installStickerSet`) come after
the panel, and GIFs, which are videos, after Play.

## Chat folders

Asked for 0.8 (the owner's choice: a band over the list,
like the Archive's). On `main`: `messages.getDialogFilters` when the
session opens, on Reload chat list and after `updateDialogFilter`,
`updateDialogFilterOrder` or `updateDialogFilters`; the band "Folder:
<name>" over the list, a menu of the folders under it (twelve at most,
the menu's limit), Next and Previous folder (Amiga+. and Amiga+,) for
all of them; the text client's /folders and /folder n. The rule is
Telegram's own: excluded first, then included or pinned, then the kind
(contacts, non-contacts, groups, broadcasts, bots; a user or channel
whose kind the peers file does not know yet counts as either), then
exclude_muted, exclude_read and exclude_archived. The peers file
learns each chat's kind (`kind contact|person|channel|group`) as users
and channels come by. Inside a folder its pinned chats go first and the
Archive's band steps aside (the folder decides on archived chats); the
Archive itself is not filtered. Shared folders (`dialogFilterChatlist`)
show like the others. Open: fetching the chats a folder names that the
list does not hold (`messages.getPeerDialogs`), and making or editing a
folder here.

## Letters outside Latin-1

Reported from the field on 2026-09-12, from the aarch64 port running on a
Raspberry Pi: Polish text loses its own letters. The client keeps text one
byte per character in Latin-1, because that is what an Amiga font draws, and
a codepoint with no Latin-1 shape renders as nothing rather than as a wrong
glyph. Western European accents survive; the Central European ones, the
Baltic ones, Turkish and anything in another script do not. The same is true
of the composer, which is a Latin-1 buffer with the emoji escape.

Two steps, in this order.

- **A fold for Latin Extended-A.** A table that maps those letters to their
  base letter, so a name reads with the wrong diacritic rather than with a
  hole in it. It is the same table shape the emoticon map already uses, costs
  nothing at runtime, works on every lane including the 68k, and it is a
  strict improvement on a missing character. It does not pretend to be
  correct: it is a fallback, and the roadmap should say so.
- **A second codepage, properly.** Keep the text in Latin-2 (or the codepage
  the locale asks for) and let the font draw the real letters, on the systems
  whose font has them. This is a real piece of work: the conversion, the
  measuring, the composer, the search, and a decision per platform about which
  font is actually there. It is worth doing where the glyphs exist, and the
  fold stays underneath as the fallback for everything else.

Neither step touches the wire: what goes out has always been UTF-8.

The second step is on `main` for 0.8, one set at a time. The text stays
one byte a letter, but the bytes from 0xA0 up are letters of the set the
screen's font is in, not always Latin-1; 0x80 to 0x9F stay free for the
emoji escape, so measuring, wrapping, the composer and the search are
untouched (the case-insensitive search lowers letters in the set).
core/tg_charset.c holds the tables of the sets: ISO-8859-1, -2, -15,
-9, -7 and -5, Amiga-1251, windows-1251, KOI8-R (their letters from 0xA0)
and AmigaPL, the Polish set of the OS 3.1 and 3.9 years. The two
conversions every text goes through use them: UTF-8 to the window's
bytes (a codepoint the set lacks falls back to its Latin-1 letter
without accent, then to the old folds), and the composer's bytes back to
UTF-8, which also cures the Polish keyboard sending Latin-1 letters. The
set is chosen at start: data/telegram-charset.txt (Settings > Character
set writes it), else the system's (loc_CodeSet of the Locale, on AROS
ENV:CHARSET), else the catalog's codeset, else Latin-1; a catalog in
another set is converted as it is read. Still to see on real systems:
OS4 and MorphOS with a Polish and a Russian Locale, AROS with
ENV:CHARSET, OS 3.2 with the Polish locale disk and its ISO-8859-2
fonts.

The fold has grown a second table in 0.0.97: Cyrillic and Greek spelled in
Latin letters, one letter per sound ("Privet", "Ellada"), after a screen
from the plain-68000 user full of question marks. The other scripts stay
out of reach: the text client shows one "?" per word and "(another
alphabet)" for a text with nothing readable, while the window still leaves
those letters out, which is the next thing to give the same treatment.
Real Cyrillic, drawn and typed, has its own section below.

The hard half followed at once, because the machinery made it cheap:
received emoji are pairs too, emitted by the display conversion for any
codepoint the sheet knows, and the backends draw them inside the text
runs. With emoji enabled the cell is now at least sixteen pixels, even on
OS3 with Topaz 8: the font stays unchanged, and the line metrics reserve room
for the glyph and centre the smaller letters beside it. Resolution does not
decide whether an emoji becomes a picture. Avatars keep their native-font
dimensions when this spacing changes, in both the chat list and the header.
"Settings > Enable emoji"
turns off the picker, its composer button and graphical text rendering,
leaving text emoticons and any already-entered emoji intact. Its saved choice
is independent of photos. Both features default off on native AGA/ECS/OCS
screens (including classic OS4) or 68k CPUs below 68040, with explicit choices taking
precedence. The screen's bitmap determines RTG, not an installed library.
A monochrome paperclip at the composer's left opened an unfiltered attachment
requester, where JPEG/PNG names led to the Photo/File/Cancel dialog and other
files used the normal upload path. In the 0.2 cycle it opens a small menu
instead: Photo..., File... and, where Telegram takes polls, Poll... The
paperclip stays usable with graphics off.
Still owed: a hardware pass on every lane, the AfA_OS one in particular, before
anyone calls the transcript rendering done.

On borrowing: the desktop client is worth studying for how a feature
should behave, and that is how it will be used here, as a reference for
behaviour and layout. Up to the 0.1 beta this project was MIT and
Telegram Desktop's GPLv3 code was out of reach. Since the move to the
GPL version 3 or later the licences match, so a piece of it can come in
when it is worth it, credited in the commit and in the file; our own
structures and the screen budget of these machines still decide the
shape. Where facts are needed rather than ideas,
the safer wells are the published TL schema and TDLib, which carries a
permissive licence, and for the emoji list and its categories the
Unicode data files, which is where everyone else gets them anyway.

## Planned: Cyrillic, drawn and typed

Asked for by several users. Since 0.0.97 Cyrillic reads as Latin letters
("Privet"), which is a fallback, not support: a Russian or Ukrainian user
wants to read and write in their own alphabet.

For 0.8 the single-set step above covers the user whose screen font is
Cyrillic: with an Amiga-1251, windows-1251, ISO-8859-5 or KOI8-R font
and the system or Settings saying so, Cyrillic is drawn and typed, in
the window and in the text client alike. What follows is the harder
case, Cyrillic beside Latin accents in one window, and stays planned.

The text model stays as it is. Cyrillic letters travel inside the
Latin-1 text as pairs with a prefix of their own, the way received emoji
already do with 0x80/0x81, so measuring, wrapping, the composer and the
search keep working on one byte stream, and Latin accents and Cyrillic
can sit in the same message. What goes out is UTF-8, as always.

- **Drawing.** The window draws Cyrillic runs with a second font, one in
  Amiga-1251, the codepage the Amiga systems use for Cyrillic; it is
  chosen in Settings next to the main font, and without one the
  transliteration stays. Still to settle: which Cyrillic fonts each
  system actually ships, and whether the package should carry one, which
  depends on finding a font whose licence allows it.
- **Typing.** A Russian or Ukrainian keymap gives Amiga-1251 bytes; with
  Cyrillic input on, the composer maps them to pairs. While it is on,
  those bytes stop meaning the Latin-1 accented letters, so it has to be
  a switch, ideally one that follows the keymap in use.
- **The text client.** The console has one font, so with a Cyrillic
  console font it writes Amiga-1251 instead of the transliteration, and
  reads the keyboard the same way, under a switch of its own. It is a
  table and costs next to nothing, so the 68000 build gets it too.

The letters covered are those of the codepage: Russian, Ukrainian,
Belarusian, Bulgarian, Serbian and Macedonian. Greek could follow the
same path later with its own codepage. Each step needs a pass on real
systems with a Cyrillic font and keymap installed, and a Russian-speaking
tester to say whether it reads right.

## Done for 0.0.95: full-size photos in the viewer and on save

A field question on 0.0.92: clicking a picture opens what looks like a
reduced copy of a much larger image, and it is. Photos come in tiers
picked by the parser: the inline copy targets 256 pixels on 68k and 800
elsewhere, and the viewer, which "Save photo as..." also uses, takes the
largest size under a byte cap, 768 KB on 68k and 2 MB on the other lanes,
which usually lands at 640 and about 1024 pixels. Telegram normally keeps
a 1280 pixel copy as well, and 2560 for some uploads, so the original is
often bigger than anything the client fetches today.

The request is fair and cheap to honour: a "Full size" preference for the
viewer and for saving that takes the largest size the message offers,
with no byte cap. The decoder already scales, so showing a 2560 pixel
JPEG on a 68k is a download and a wait rather than a memory problem,
which is exactly why it should be a choice and not the default. Saving
would then write the original bytes Telegram holds, which is what a user
who asks for the full image wants.

Done on main as a "Full-size photos" setting, off by default. Building it
showed that the source size was only half the story: the viewer also stops
drawing at 512 pixels on the 68k and 768 elsewhere, so the setting raises
that to the screen's size, at most 1024 and 2048, and decodes the largest
baseline copy at up to twice that edge. Save photo as... fetches the true
original, progressive or not, and shares the viewer's download when they
are the same copy. Each kind of copy has its own cache file.

## Mentions in basic groups, and on MorphOS: done

The '@' popup listed the members of the open group, and the member list
comes from `channels.getParticipants`, which exists only for supergroups;
on MorphOS the fetch was skipped outright, a guard from the bsdsocket
freeze hunt. So the popup never opened in a basic group, on any lane, nor
anywhere on MorphOS (reported in the 0.0.93 field round as "no popup
after @", and again in the 0.2 cycle). Now the popup offers the people
the client has heard of in the open group: who wrote the messages loaded
(any kind of group, no request), the recent members where Telegram lists
them (64 of them, 24 on 68k; MorphOS included: the freezes of that hunt
turned out to be repaints racing the layers and `getDialogs`, not the
size of a reply), and, when nobody known matches three letters or more,
the members Telegram finds (`channelParticipantsSearch`). Someone without
a username is mentioned by first name with an
`inputMessageEntityMentionName` entity, the first entity
`messages.sendMessage` carries here. Still missing: the full member list
of a basic group (`messages.getFullChat`), so in one of those only who
wrote lately is offered.

## Done after 0.6: what a client is expected to show

Asked by Michele on 2026-11-27, after a look at what other Telegram
clients show and Amigram did not: everything feasible, done Amigram's
way (no dependency, nothing heavy on a 68k, the text client where it
makes sense, every constructor checked on the layer 214 schema, a
self-test for each thing). The small ones first, one commit each:

- A chat read on another device loses its unread count here
  (updateReadHistoryInbox, updateReadChannelInbox).
- The chat list shows each chat's last message: a table with one entry
  a chat, kept in data/telegram-last.txt, fed by the pushes, by the
  pages of the list and by the open chat. What Telegram states as a
  chat's newest message stands against a newer one still held here,
  which was deleted elsewhere without the update coming. A setting
  turns the lines off.
- "Forwarded from ...", "edited", and the views of a channel's post.
- "online" and "last seen" under the name of a person
  (updateUserStatus). The reader of a user's status knew only the
  constructors from before layer 169, and did not step over
  bot_info_version: both fixed on the way.
- "is typing..." told to the others (messages.setTyping; a setting,
  off on 68k until turned on), and a message sent without a sound
  (Alt+ENTER, /silent in the text client).
- Who read a message of one's own in a group
  (messages.getMessageReadParticipants).
- Block and unblock a person (contacts.block, contacts.unblock;
  users.getFullUser is asked only when Block is chosen, and
  updatePeerBlocked tells of a block made elsewhere). /block and
  /unblock in the text client.
- The ICONIFY tooltype (and --iconify from a Shell): the window opens,
  connects and gives way to the AppIcon.

Then the middle-sized ones:

- A bot's buttons. The message reader reads reply_markup where it stands
  right behind the text, or behind a media read to its last byte
  (replyInlineMarkup and replyKeyboardMarkup, every KeyboardButton of
  the layer stepped over; keyboardButtonRequestPeer, whose peer type is
  a tree of its own, leaves the message without buttons). The labels go
  under the text, a row a line, and one keyboard at a time is kept: the
  one of the message asked for. "Buttons..." in a message's menu reads
  the message again (a bot changes its buttons at will) and puts them
  in the menu's place, the way a poll's answers are. A callback goes to
  the bot (messages.getBotCallbackAnswer; BOT_RESPONSE_TIMEOUT, a bot
  that does its work and says nothing, counts as pressed), a link asks
  first, a text to copy goes to the clipboard, a button of the bot's
  own keyboard sends its whole text. /press in the text client. A chat
  with a bot that holds no message yet offers to start it: ENTER sends
  /start. Reading the keyboard also gives the views and the album of a
  message that has one, which used to be lost behind it. Not yet tried
  against a real bot: no chat of the test account holds a keyboard.
- Go to a date. A date typed in Find in chat (12/11/2026, 12.11.26,
  2026-11-12) is a day to go to, not words: messages.getHistory with
  offset_date at the day's first second and add_offset -1 gives the
  first message at or after it, and the page a search hit opens is
  shown around that message. The day is the one of the clock the times
  are shown in. Tried live on a public channel: a day with no post
  leads to the next post, a day still to come says that nothing was
  written from then on. The text client does not have it yet.
  Seen in a window on a G5 and on a Vampire, where it showed two old
  faults of every jump to one message, both mended: a page asked again
  shorter, after an unpack overflow, kept the first page's offset and
  could miss the message (the offset now follows the page), and the
  view drifted off the message as pictures loaded under it (the painter
  keeps it in the middle until the chat is scrolled).
- Comments on a channel's post. The reader keeps what messageReplies
  says of a post (its comments flag, how many), the time row says the
  number, and "Comments..." in the post's menu asks Telegram for the
  post's copy in the discussion group (messages.getDiscussionMessage):
  the group goes into the peer cache, hidden from the list unless it
  was there already, and opens as the one thread that answers the post.
  That is a forum's topic without the list of topics: the same
  getReplies, the same sends with the thread's first message, the same
  drafts and read marks. A comment that answers the post itself shows
  no reply line. ESC goes back to the channel, at the post. Tried live
  on a public channel for reading (a post of 20 comments shows 20
  messages, the group stays out of the list, the way back marks the
  post). A comment was written later, with the owner's leave, in the
  reply thread of a group message of the test account's own: it went
  as an answer to the thread's first message, as it should.

- Devices: account.getAuthorizations read into a short list (the
  address Telegram gives is stepped over, not kept), shown from the
  Amigram menu and by /devices; auth.resetAuthorizations ends every
  other session after a second question. Reading was tried live;
  ending the others was not, since it would end the test account's
  sessions on the real machines.

- t.me links: a click on a link to a public chat (t.me/name,
  t.me/name/123, telegram.me, t.me/s/name) asks Telegram for that exact
  name (contacts.resolveUsername) and opens the chat through what a
  search result opens with, then shows the message the link names.
  Invitations, sticker sets, private chats' /c/ links and bots' web
  apps are left to the browser. Tried live on two public channels. The
  form Telegram's own apps use, tg://resolve?domain=name&post=123, is
  read the same way (a bot's link button gives it), and any other tg:
  link says that only Telegram's apps open it instead of going to a
  browser that would not know it.

- Translate: messages.translateText with the chat and one message id,
  into the language named by a two-letter code that each catalog
  carries (MSG_S_LANGUAGE_CODE: "en" built in, "it" in the Italian
  one); the answer's first text goes into a requester, wrapped at 60
  letters, and /translate prints it in the text client.

- Scheduled messages: "Send later..." under the paperclip sends the
  composer's text with schedule_date (21:30, 28/11 21:30 or
  28/11/2026 21:30, up to a year ahead), and "Scheduled..." lists the
  chat's waiting messages (messages.getScheduledHistory), one picked
  being sent at once (messages.sendScheduledMessages) or deleted
  (messages.deleteScheduledMessages). /later in the text client. The
  times are read and shown on the user's clock, rounded to the minute
  (a plain 68000 showed a minute less, its clock drifting by seconds
  between two readings). Tried live in the test account's Saved
  Messages, through the session, the host's text client and the text
  client on an emulated A600.
- The address book: Chats > Contacts... (contacts.getContacts) puts the
  contacts in the sidebar where a search's results stand, by name. A
  cache holds 128 of them (64 on a 68k machine): the first ones by name
  are kept and the status line says how many there are. /contacts in
  the text client. Tried live on an account of 380 contacts.
- A forgotten cloud password at login: TAB on the password screen,
  /recover at the text client's prompt, has Telegram mail a code to the
  recovery email (auth.requestPasswordRecovery); with the code
  (auth.recoverPassword) the login is done and the password removed.
  Tried live with the text client, a real recovery email and the
  owner typing the codes; the window's way waits for the account to
  have a password again.
- Two more ARexx commands: CHATS (the chat list, a line a chat with
  its unread count) and LAST (the open chat's newest message, its
  sender and text). Tried in the OS4 VM.
- One's own profile: "My profile..." in the Amigram menu reads the name
  and the bio (`users.getFullUser` with `inputUserSelf`) and changes
  either (`account.updateProfile`, only the fields given); /profile in
  the text client. Tried live, the old values put back.
- A chat's person in the contacts: "Contact..." in a person's row menu
  asks Telegram (`users.getFullUser`, the user's contact flag) and puts
  them in (`contacts.addContact`, after a question about the phone
  number), renames them there or takes them out
  (`contacts.deleteContacts`); /addcontact and /delcontact. Tried on a
  bot, which Telegram accepts but never lists among the contacts; a
  person already in them is not tried live.
- A reply that quotes part of a message: Reply with a selection dragged
  in that message sends it as `quote_text` of `inputReplyToMessage`;
  when Telegram does not find it (QUOTE_TEXT_INVALID) the reply goes
  again without it and the status line says so. Window only. Tried in
  Saved Messages.
- An ARexx script for new messages: "Script for new messages..." under
  ARexx in the settings; the news a pop-up would tell hands it to ARexx
  at its REXX port as a function (RXFUNC), the chat's name as its
  argument and the AMIGRAM port as its host; NEWS answers with that
  news. Its message comes back to the AMIGRAM port and is freed there;
  at the end the program waits a few seconds and then leaves its port
  behind, deaf, rather than let a late answer land in freed memory.
  Tried in the OS4 VM: a bot's answer and a group's message ran it, two
  at once, and quitting while one ran (10 and 30 seconds).

Tried live with the test account, two sessions of it for what one
device tells another, seen in a window on the OS4 VM in Italian, and on
real machines: a G5 with MorphOS and a Vampire with AmigaOS 3.2 (the
comments, the translation, the t.me links, a date, the devices, the
Block item, the iconified start). Not tried yet: a bot's callback
buttons and its Start (the test account may not make a bot, and no
chat of it holds such a keyboard; a link button was tried), the names
under "Who read...", ending the other sessions. The plain 68000 keeps
every new command of the text client (the owner's choice, once they
were seen working on an emulated A600 and written in its manual): its
program is 703 KB now, 35 KB more than before the round.

The large ones (chat folders, group administration, sending stickers,
GIFs and a location, voice in the window, creating an account) are left
for the version after the next one (the owner's choice, 2026-11-28).

## Done after 0.6: the update from inside Amigram

Asked by Michele on 2026-11-23, right after 0.6: the notice said a new
version was out and nothing more. Now the window offers to install it.
The update channel (@amigram1, TG_UPDATE_FILES_CHANNEL) carries, for each
release, one program per platform that has a window (os3, os4, morphos,
aros-i386, aros-x86_64, aros-aarch64; the 68000 text client is left out)
and `Amigram-update-<version>.txt`, a manifest with each program's name,
size and SHA-256, signed RSA-2048 PKCS#1 v1.5 SHA-256 (`openssl dgst
-sha256 -sign`) with a key whose private half stays with the author
(`~/.config/amigram-release/update-key.pem`) and whose public half is in
include/tg_update_key.h. core/tg_update.c reads it strictly and checks
the signature with the bigint code of the MTProto key exchange; the
session fetches the manifest and the program over MTProto like the WEBP
datatype, checks the version against the notice's and its own, and
replaces the program by copies (Amigram.old kept, the old one copied
back on a failure), since rename is unreliable on the AROS FAT handler.
`sh scripts/update-manifest.sh <version>` makes the files to post (it
refuses a key that is not the one built in). Tried live on the Mac with
the test account, Saved Messages standing for the channel: a manifest
changed after signing was refused, a program that did not match the
manifest was refused, a good one was installed with the old one kept.
The same day the text client got it too, the 68000 package included:
the channel fetch, the version lookup and the install were taken out of
the window's session (they run on any context: the window gives its
session and its file channel, the text client its own context twice)
and out of the TG_NO_GUI guard, and /update and /update yes call them
(the 68000 program grew by 11.7 KB). Tried live on a context of its
own: the lookup read 0.6 from @amigram1, the install from Saved
Messages replaced the program and kept the old one.

Step 3 of the plan, the install without the question, followed on
2026-11-28 (the owner's choice, the way it was planned: opt-in, off by
default). "Install updates by themselves" in the settings, greyed while
"Check for updates" is off: when the day's look finds a newer version,
the window runs the same signed install (manifest signature, then the
program's size and SHA-256, the old one kept as Amigram.old) without
"Update now?", and then asks "Quit|Later" as before. Kept in
data/telegram-update.txt as "auto 1". About's Update and the text
client's /update yes still ask. The first update that can run this way
is from the release that carries it to the one after.

## Done after 0.5: login with a QR code

On 2026-11-22 the login code stopped coming for the test account, on
the Mac and on the G5 alike, while Telegram Desktop signed in with its
QR code. The window now starts on a QR code (core/tg_qr.c, our own
encoder: byte mode, level M, versions 1-10, written from ISO/IEC 18004
and read back by macOS CoreImage on every version, mask and length from
1 to 213 bytes, a few codes pinned in the GUI self-test). The flow:
`auth.exportLoginToken` on a fresh key, the link `tg://login?token=` in
base64url without padding, the same call every five seconds (Telegram
gives the same token back until it expires after thirty seconds, then a
new one), `auth.loginTokenMigrateTo` followed with `auth.importLoginToken`
on the named datacenter, SESSION_PASSWORD_NEEDED into the existing cloud
password step. P turns to the phone number. The text client got the QR
code the same evening (Michele, after a user on OS4 reported the same
silence): core/tg_qr_view.c draws it in a small window of its own on
the Workbench screen, which never activates, so the console keeps P;
the host build prints it in the terminal. The key of any login waits in
data/telegram-login.bin and becomes telegram-auth.bin only once signed
in. Non-square pixels, done the same day: a PAL 640x256 Workbench has
pixels about twice as tall as wide, and a code square in pixels showed
1.9 to 2 times taller than wide, right at the edge of what CoreImage
read (2.0 yes, 2.2 no). The window now reads the screen's DisplayInfo
(DTAG_DISP Resolution, ticks per pixel: 22x44 for hires) into
pixel_ratio10 and the painter draws modules that much lower, as the
text client's QR window does; on the 3.1 bench (PAL hires) the log said
"pixel ratio 20/10", the code came out 2:1 in pixels and was read back
stretched to the monitor's shape, sharp or blurred. Also seen on the
AROS i386 VM: the window's code and the text client's QR window, both
read back. The same evening the OS4 VM showed the catch: its RTG screen
(mode 50041100, 1920x1080) said 14/10, the driver reckoning for a 4:3
monitor, and the code came out squashed. The ratio is now trusted only
for the chipset's own modes (monitor IDs up to DblPAL, 0x000A1000);
anything else is square: OS4 RTG 10/10, AROS (mode 00100000) 10/10,
both codes square and read back. On 2026-11-23 Michele signed in by QR on a stock
A1200 (68EC020, 8 MB fast, test5 build): slow at the first key exchange
but through, and on a 640x256 PAL screen the code showed square on the
monitor. With test6 the same A1200 also logged out from the text
client (/logout yes) and, with the PLIPbox cable pulled, removed the
files from the window's second requester (Remove here).

Next to it, the same day, the future auth tokens of
core.telegram.org/api/auth: every `auth.authorization` (signIn,
checkPassword, signUp, `auth.loginTokenSuccess`, `auth.sentCodeSuccess`)
may carry `future_auth_token` (flags.2); it is kept in
data/telegram-future-tokens.txt, hex lines newest first, twenty at most,
and `auth.sendCode` sends them in `codeSettings.logout_tokens` (flags.6,
at most 2 KB of them in one query). The answer can then be
`auth.sentCodeSuccess` (signed in, no code) or SESSION_PASSWORD_NEEDED
(the cloud password step on the same key), both handled in the window
and in the text client. On the Vampire a QR login brought no token: the
documentation names `auth.logOut` as where they come from ("may
return"), the login answer only as a maybe. So Amigram got a Log out
(Amigram menu): `auth.logOut#3e72ba19`, the token of `auth.loggedOut`
(flags.0) kept, then the account's files removed when the session has
closed, after its last write, and the window quits. Seen live on the
Vampire the same afternoon, with the flags and the length of the token
in the window's log (never the token): the QR login's
`auth.authorization` had flags 0, and the log out a few minutes later
answered `auth.loggedOut` with flags 0. Telegram issues no token to
this client, or not to a session that young; the code stays, harmless,
for the day it does. The log out itself works on 68k: the files went,
the next start showed the QR code. The same afternoon on the Vampire:
the QR code of the text client (its small window on the Workbench)
scanned and signed in, the window then opened that session, a file
downloaded with its drawer icon written and the system still alive
(the AfA fix holds on AmiKit too), Show in drawer fell back to the
status line as Directory Opus refuses the selection, and a third log
out answered flags 0 as well.

## Done after 0.5: a session closed by Telegram

Seen on 2026-11-22 with the test account: the same telegram-auth.bin in
use at once on a G5 at home and in a VM on a Mac whose traffic went out
through a VPN, two addresses for one key. Telegram answered
`406 AUTH_KEY_DUPLICATED` to every request from then on, on every copy,
and the window went on asking every two seconds, showed the chats it
had and answered an edit with "Not saved". Now an answer that closes a
session for good (`tg_mtproto_rpc_error_ends_session`: AUTH_KEY_DUPLICATED,
AUTH_KEY_UNREGISTERED, AUTH_KEY_INVALID, SESSION_REVOKED,
SESSION_EXPIRED) on the window's key stops every later request with that
key before a connection, and the window says it once with a requester:
Log in again puts the file aside as telegram-auth-closed.bin and quits,
so the next start runs the login. Keys of other datacenters are not
watched (each run imports the account again). The text client does not
watch yet: it still asks again and prints Telegram's word.

## Done after 0.5: a long text goes as several messages

A 6 KB pasted text could not go whole (issue #14). The ceiling is
Telegram's own, 4096 characters a message, and the composer held one
message (2048 bytes on 68k, where RAM is the budget). The desktop client
splits such a text into consecutive messages, and so does this one now,
on `main` for the next release. The composer holds four messages, 16 KB
(8 KB on 68k); ENTER sends the text in parts, each cut at the last line
break that fits in the second half of a message, else at the last space,
and only inside one endless word at the limit itself, never between an
emoji's two bytes (`tg_gui_message_part`). The reply goes with the first
part, a name picked from the "@" list with whichever part holds it. At
the first part that does not go, the parts sent stay in the chat and the
rest stays in the composer with the reason. Paste says how many messages
the text will make. A composer that long is wrapped from a line near its
end, since the box shows its last rows only.

What stays one message: an edit, which says so when it grows longer,
and a draft, which keeps the first part of a long text, here and on
Telegram. The text client does the same since 1.0: its line holds four
messages (two on the 68000 build) and says so when it is full.

## Done in 0.0.97: new-message notification without stealing focus

A user asked for the screen to come to the front when a message arrives,
optional, for the times the client sits in the background while they do
something else. The need is real; the mechanism they suggested is not
the one to build. On the Amiga, pulling a screen or a window to the
front while someone is typing elsewhere is a system-wide interruption,
and it is exactly what the desktop client avoids: it signals, it never
grabs. So the plan is a notification, and it has to work in both states
the client can be in.

Window open, other things in front. The desktop client changes its
title and taskbar badge; the Amiga equivalent is the window title. When
a message lands in a chat other than the open one, the title becomes
"Telegram Amiga (3 new)" through SetWindowTitles, which repaints only
the title bar and stays visible on the screen's depth-arranged windows,
and it reverts when the chat is opened. Optional, off by default: one
DisplayBeep on the first unread of a run, which on Amiga is the polite
"look at me" (a screen flash, and a sound where the user configured
one), never a raise. Both are two lines each on top of the notification
collector the sidebar flash already uses.

Parked on the AppIcon. Today the iconified wait sleeps in Wait() on the
AppIcon's port alone, so a parked client neither reads the network nor
could ever notice a message. That changes to a Wait() on the port plus
the session's own network signal with a timer tick, so the update poll
keeps running while parked, and unread arrivals redraw the AppIcon's
label with the count, "TelegramAmiga (3)", where AddAppIcon allows a
text change or through a remove and re-add otherwise. Double-clicking
the icon, as now, brings the window back on the chat with the news.

Our own pop-up, on every lane. Users have since asked for the
notification the desktop client shows. The systems that have a service
for it each have a different one (Ringhio on AmigaOS 4, MagicBeacon on
MorphOS, Herald as a commodity on AmigaOS 3.x) and AROS has none, so the
client draws its own, with nothing linked and nothing to install: a small
borderless window in a corner of the screen the client is on, or of the
Workbench while it is parked on the AppIcon, with the chat, the sender
and, when the user wants it, the start of the text (the desktop client's
"show message preview"), its emoji as the emoticons the text client
already uses. It opens inactive, so whoever is typing elsewhere keeps
typing, and closes by itself after a few seconds; a click on it opens
that chat and brings the window forward, which is the user's own
gesture. One pop-up at a time: news from another chat takes its place,
a burst from the same chat updates its count. None while the client's
window is the active one, none for the chat open in front of the user,
none for the user's own messages from another device. It opens the way
the Send photo window already does, inactive and with its first drawing
under the layer lock, because a window drawn while it becomes active is
what once froze MorphOS. A system service can come later as an option
where one exists, for users who want the system's do-not-disturb and
history. The same window can tell the end of a download or an upload
that ran while the user was elsewhere.

A sound for new messages, asked for since by a user, with two wishes of
their own: a sound per chat, and no ringing on and on. It plays through the
system's sound datatype, so a short sample shipped with the client works
out of the box and any sound the system reads (IFF 8SVX everywhere, WAV
where a datatype is installed) can take its place; the beep stays for
those who prefer it. Who rings is decided per chat: a chat muted in
Telegram on the phone stays silent here too, since the dialogs Telegram
sends carry each chat's notify settings; the chat's context menu adds
Mute and a sound of its own; and groups and channels start silent until
the user lets them ring. One sound per chat and burst, then a quiet spell
before that chat can ring again, and none for the chat open in front of
the user, for messages Telegram marks as silent, or for the user's own
messages sent from another device. The text client rings the same sample,
as its plain-68000 user asked. The official clients' own sound is
Telegram's and does not ship here; a user who wants it can convert it to
8SVX and choose that file.

Still kept out: raising the screen or the window ourselves. The pop-up
brings the window forward only when it is clicked.

Settings entries: "Notifications" (called "New messages" until 0.0.97)
with Off, Count in title, Count and pop-up, and Pop-up with the text,
"Beep" on its own beside them, then "Sound file..." with a requester for
the sound file and "Built-in chime" to go back to the client's own. Until
the user picks one, the mode follows the machine like the photos and
avatars do: the pop-up with the text where it is drawn at ease, the count
in the title on a classic Amiga below the 68040 or on a native screen.
The file says "mode=auto" for that, so a beep switched on does not freeze
the machine's choice.

In two steps. 0.0.97 brings the title with the count, the beep, the
AppIcon label with the update poll running while parked, and the pop-up,
with their settings. 0.0.98 brings the sounds per chat and the per-chat
mute, which reads the notify settings the dialogs already carry. Its first
half is on `main` since 2026-10-20: who rings is decided per chat (Telegram's
mute checked against the server's clock, groups and channels quiet until
allowed, half a minute between two rings of one chat, a muted chat without
the pop-up) and the chat row's own menu sets Mute and Enable ring. The second half
followed on 2026-10-25: the sound file through the sound datatype (up to
1 MB, at most three seconds, loaded and played by the client's own task
without a helper process), its requester, a sound per chat from the chat
row's menu, the built-in chime when no file is chosen or none opens, and
the same sounds in the text client while /bell is on.

How the first step came out, on `main` for 0.0.97. The pop-up sits in
the top right corner below the screen bar, a fifth of the screen wide at
least, and looks like an incoming bubble of the chat: flat, the bubble's
dark grey, its corner step, the chat's name in a light shade of its
avatar tint, the text below it white and the count light grey, one step
brighter than the chat since it is read at a glance, in a font sized to
the screen: a quarter above the screen's font, or about 1.9% of the
screen's height when that is more (20 points at 1080 lines), never past
twice the screen font; a size the font's designer drew where there is
one, a scaled one otherwise. It lasts ten seconds. The beep is a short
chime of our own, A5 then E6, made in memory and played through AHI, or
audio.device on a classic Amiga without AHI: DisplayBeep, which only
flashes a screen with a palette or plays a sound the system was given,
was neither seen nor heard on the 16- and 24-bit screens of a Vampire
and a G5, and stays only for systems with no sound device. The window
is square and these systems have no shaped windows, so the corners get
back the screen's pixels read just before the window opens. When the
client has its own screen the pop-up goes to the Workbench and the beep
to every screen, since the user is not where the window is. While the
window is behind or parked the open chat counts too, without a badge on
its row, and coming back to the window clears it. A click that only
activates the pop-up counts as a click, since MorphOS spends the first
click on an inactive window that way. Parked, the client reads pushes on
every two-second heartbeat and runs the full network tick every ten
seconds; with the setting Off it sleeps as before. The AppIcon gets its
new label by being added again: removed first everywhere, so it keeps
its place, but on AROS the new one goes in before the old one goes,
because Wanderer knows an AppIcon by its address and the one added back
at once got the same address and kept the old label. Not done in this
step: the end of a transfer in the pop-up. The sender's name inside a
group followed on `main` for 0.0.98: the short update gives only its id,
so the name comes from the users that travel with a full update, or from
the names the client already holds.

## Done in 0.0.99: hide a message in a group

A user asked to get rid of posts that do not interest them in group
chats. Today Delete is offered only on one's own messages, and it deletes
for everyone. For anyone else's message in a group the protocol has a
hard limit that the official clients share: in a basic group,
messages.deleteMessages without revoke deletes a message for oneself
only, but a supergroup (almost every group today) has no such thing,
and channels.deleteMessages deletes for everyone, which only the author
or an admin may do.

So the popup gets "Hide message", in every group. The message leaves the
transcript and stays hidden when the chat reloads: a short list of chat
and message ids in `data/telegram-hidden-msgs.txt`, capped, private like
`data/telegram-hidden.txt`. In a basic group the client also asks the
server to delete it for oneself, so it disappears on one's other devices
too. A "Show hidden messages" entry in the chat's menu brings them back.
The text client follows with a /hide command. Deleting other people's
messages as a supergroup admin is a separate step for later: it needs
the admin rights, which the client does not ask for today.

That is on main. The popup offers Hide message on someone else's message
in a group or a channel (one's own keep Edit and Delete), the list keeps
the newest 256, and the history leaves them out before the transcript
sees them, so the window and the text client agree. "Show hidden
messages" sits in the chat row's menu when that chat has any, and
reopens the chat if it is the one in front. The text client has /hide,
on the last message received from the others like /react, or on an id,
and /unhide. In a basic group "Show hidden messages" cannot bring back
what Telegram has deleted for this account; the manuals say so.

## Done in 0.0.99: /ring in the text client

Since 0.0.98 groups and channels stay quiet until one lets them ring, and
the switch is "Enable ring" in the chat row's right-button menu, which
only the window has. The text client follows the same rule but offers no
way to change it, so on the 68000 build, which has only the text client,
a group no longer flashes at all, as it did up to 0.0.97.

`/ring on` and `/ring off` act on the open chat and write the same
`data/telegram-chat-notify.txt` the window writes, so the choice holds in
both clients; `/ring` alone says what the open chat does now, including
when Telegram's own mute is what keeps it quiet. It goes in /help next to
/bell, which stays the general switch.

That is on main. For a group or a channel /ring on is the window's
"Enable ring" and /ring off its "Disable ring"; for a direct chat they
are Unmute and Mute, so on and off mean the same thing everywhere.
/ring alone also says when /bell is off, and that Saved Messages never
ring.

## Done in 0.0.99: more reactions than the ten of the grid

A user on OS4 asked how to pick a reaction other than the ten that
"React..." offers: the desktop client ends its strip with an arrow that
opens every reaction, and ours has no such way. The grid is the ten
defaults, or a group's own list cut to ten.

The limit that matters is drawing: the grid can show only what the emoji
sheet has a glyph for. Of Telegram's free reactions (the server's own
list comes from messages.getAvailableReactions), about thirty are on the
sheet already and about forty are not, among them the exploding head,
the clown, the whale, the trophy, the ghost and the unicorn.

Two steps. First, the last cell of the grid becomes an arrow that opens
every allowed reaction the sheet can draw, a few rows in the same style,
and a group's own list is shown whole instead of cut to ten; the text
client's /react takes the new names too. That step is on main: the arrow
replaces the tenth cell whenever there is more to choose, the whole list
is ten to a row, and the text client reads a short name for each of
the 69 standard reactions, which /reactions lists. Second, the missing
reactions join the sheet as Noto Emoji glyphs, under the same OFL 1.1 as
the ones there, which grows the sheet by about a third. That step is on
main too: 38 glyphs from the same Noto release the sheet was built from
(v2.051; the repository has since moved its PNGs to 2D/png), appended
after the 109 so the saved recent emoji keep their indexes, each with a
short emoticon for the text client, like (unicorn) or o7. The 68000
build has no window and is not touched.

## Done in 0.0.99: more contrast, same colours

A user asked for more contrast and for no dark blue on black. The colours
are the desktop client's dark mode and stay so; measured with the WCAG
ratio (4.5 for text, 3 for shapes), the main text is fine at 15 to 1,
and a few pairs fall short:

- the selected chat row, `1a2c44` on the `12141a` window, is 1.3 to 1:
  it is the dark blue on black the user means;
- the incoming bubbles and the side panel, `20242e`, are 1.2 to 1 from
  the window;
- sender names in groups take the avatar colours and reach only 3.0 to
  3.5 on the bubble, the purple worst;
- the read ticks, `4dc2ff` on the blue of one's own bubble, are 2.6;
- the unread badge, `185fa5` on the window, is 2.8.

The changes keep each hue, and they are on main. The selected row takes
`2b5278`, the blue the desktop uses for selection (2.3 from the window,
the text on it 6.7); the dim grey would fall to 2.9 there, so a tinted
row draws its time and preview in the full text colour, as the desktop
does. Sender names take a lighter tint of their avatar colour, as the
desktop does at night, all above 5.3 on the new bubble (blue `75a9d0`,
purple `9e97db`, teal `77b6a4`, coral `d69380`, pink `d58eab`, amber
`cba86d`); the avatars keep theirs. The read ticks go to `8fdcff` (3.5),
the incoming bubbles to `262b37`, a small step on purpose. The badge
takes `2d78c2` with a white number: the `2f7bc8` first planned would
have dropped the number to 3.8, and this one keeps it at 4.6 with the
badge at 4.0 from the window. All of it is the pen table in
`tg_gui_window.c` and a name table next to the avatar colours; to be
checked on real screens, since 16-bit RTG and AGA round the pens.

## Done for 0.5: topics in forum groups

A group can be turned into a forum: its messages live in topics, each
with its own title, icon and thread ("General", "News", "Games" and so
on), and the official clients open such a group on the list of its
topics, each row with its last message and time, much like the chat
list itself. This client knew topics only as service lines ("created
the topic ..."): a forum opened as one transcript with every topic's
messages mixed, each quoting the line that created its topic, and what
one sent landed in General. With topics in, the next release is 0.5
(decided 2026-11-13).

As the desktop client does in its chat column, a forum opens with its
topics in place of the chat list: "All chats" first, then each topic,
newest activity first, with the topic's colour standing in for its
emoji, its unread count, a pin, and the newest message with who wrote
it. The transcript opens on General, the main topic (asked for after
the first hands-on round: a forum that opened on an empty transcript
and a line saying to choose a topic felt like a step too many); when
General gives nothing the line is still there. A click, ENTER or an
F-key opens another topic: the header's second line names it, the
transcript is its thread alone, paging and the jump to the newest work
as in a chat, and the composer, the paperclip and the polls write into
it. ESC or "All chats" brings the chats back and leaves the topic
open. The text client has /topics and /topic <n>.

On the wire (layer 214, TDLib 9581c743097a, and core.telegram.org/api/
forum): the forum flag is channel flags.30; the list is
channels.getForumTopics#de560d1 (the topic methods are still in
channels.* at 214, they moved to messages.* later); a topic's thread,
General's (id 1) too, is messages.getReplies#22ddd30c on the topic's id,
as TDLib does; it is read with messages.readDiscussion#f731a9f4; a new
message names the topic as reply_to_msg_id, and a reply inside it names
the topic in top_msg_id; General takes messages with no reply header.
A message's own header says its topic (forum_topic, reply_to_top_id),
and one that only names its topic is no longer drawn as a reply.

News follow the topics: a message in a topic other than the open one
counts on its row at once (the list is read again a few seconds later,
for the row's newest message and Telegram's own count) and is told as
any chat's news; with the chat list on show it counts on the forum's
row. The other chats have no row while the topics are on show: the
session counts their news in the chat cache, which the chat list is
drawn from when it comes back, and names the chat for the pop-up.

A topic this account never opened comes back from
channels.getForumTopics with unread_count 0 and read_inbox_max_id 0
whatever it holds, while the official clients badge it with every
message in it (seen on a real forum the day the topics went in: a topic
of three messages, 3 on the phone, nothing here). For a topic opened
after this account joined the group (the channel's date, when it has
not left) the count is asked: messages.getReplies with limit 1 says how
many messages the thread holds, the one that opened it among them, and
that one comes off when the topic is this account's own. A count is
kept per topic with the newest message it was asked for, at most three
are asked per reading of the list, and a topic whose newest message is
one's own counts nothing. The forum's row in the chat cache takes the
sum of its topics' counts, the open one aside, so the chat list is
right when it comes back without waiting for the next reading of the
dialogs.

Done after 0.5: creating, renaming, closing and reopening topics
(Chats > New topic..., a topic row's right-button menu, /topic new,
rename, close and reopen in the text client; `channels.createForumTopic`
and `channels.editForumTopic`), and a draft per topic. Left for later:
pinning topics; the pinned message of a topic (the bar stays off in a
forum rather than show another topic's); the "@" count of a topic.

## Done for 0.2: select several messages, then delete or forward them

Today every action on a message starts from the right-click popup and
touches that one message: clearing out a run of test messages, or
forwarding a whole exchange, means doing it one by one. The desktop
client has a selection mode for this, and it is the model to follow.

The popup gets a "Select" entry, and a click in the gutter left of a
bubble does the same. Once the mode is on, a click toggles a message,
Shift+click extends the selection to a range, and the composer strip is
replaced by a bar in the desktop's style: "3 selected", then Forward,
Delete and Cancel. Esc or Cancel leaves the mode, and so does switching
chat. The text selection that feeds Copy stays what it is, inside a
single message; the two never mix.

Both actions already exist for one message, and the protocol takes a
list: messages.deleteMessages and channels.deleteMessages accept several
ids in one call, and messages.forwardMessages forwards several at once,
in order, with one random id each. So the work is in the GUI: a flag per
loaded message, the range logic, the bar, one confirmation for the whole
batch (with "also for the other person" where Telegram allows it), and
the existing destination chooser for forwarding. The selection spans
only the history that is loaded, which on a small machine is the honest
limit rather than a missing feature.

It touches the transcript, the popup and the composer strip, and
nothing in the transfer or login paths, so it fits the 0.0.9x line in
one of the slots after the 0.0.95 speed release. The text client gets
it later, if at all: its /forward stays one message at a time.

## Done for 0.2: open a downloaded file, or show it in its drawer

Once a file has come down, the desktop client's menu on that message
offers to open it and to show it in its folder. Here the only trace of a
finished download is the status line, and finding the file means opening
the download drawer by hand.

The right-click popup on a message whose file is already on disk gets two
entries. "Open" hands the file to the Workbench as a double-click would
(OpenWorkbenchObjectA, workbench.library 44: AmigaOS 3.5 and later,
AmigaOS 4, MorphOS and AROS). "Show in drawer" opens the drawer window
and, on AmigaOS 3.5 and later and AmigaOS 4, selects the file's icon
(ChangeWorkbenchSelectionA; Ambient and Wanderer only answer FALSE to
it, so it is not called there). On a Workbench too old for either, a
plain 3.0 or 3.1,
"Open" falls back to MultiView for what it can show, and otherwise the
entry says where the file is instead of failing in silence.

To know that a message's file is on disk, the client keeps a small record
under data/ of what it saved: chat, message id, the path it wrote (the
download drawer can change between two downloads) and the size. It is
checked again when the popup opens, so a file moved or deleted by hand
greys the two entries out instead of opening something else. Files
downloaded before the record existed are not known to it; downloading
one again fixes that.

Only the GUI gets it: the text client already prints the path it saved
to. It fits the 0.0.9x line in a slot after the 0.0.95 speed release,
next to the multiple selection, which works on the same popup.

## Done for 0.2: write to a group member in private

Done on `main` for the window: Message <name> in the menu of a group
message from a person, `users.getUsers` with `inputUserFromMessage` for
the full user every time (a supergroup's senders come as "min" ones),
the chat added to the list like one found by the search. A message
Telegram refuses now stays in the composer with the reason in words.
Still missing: the same from the row with the sender's name, and the
text client's command. What follows is the plan as it was written.

In a group, the desktop client takes you from someone's message to a
private chat with them in one step. Here that means leaving the group,
finding the person with /add or the search, and hoping the name is
unique.

The right-click popup on a group message from a user gets "Message
<name>", and so does a right-click on the row with the sender's name
above a run of their messages. If that chat is already in the list it
opens; otherwise it joins the list and opens empty, ready for the first
message. The entry is left out where there is nobody to write to: your
own messages, posts a channel signs as itself, an anonymous admin
writing as the group, and deleted accounts.

The menu entry is the small part. Opening a chat with a user needs
their access hash, and today the client keeps only the sender's id for
each message. The history already brings the senders' user objects
along, so the hash can be kept with them. In supergroups those objects
are often "min" ones, whose hash cannot be used on its own; for those
the client asks users.getUsers with inputUserFromMessage (the group,
the message id and the user id) and receives the full user. The new
chat is written to the chat list like any other, name included, so it
is still there after a restart. Telegram can still refuse the first
message, for instance when the person takes messages only from
contacts and Premium users; the client then says why in words instead
of showing a bare error code.

The text client gets the same through a command that takes a message
id, as /forward already does, since the engine part is shared. It fits
the 0.0.9x line in a slot after the 0.0.95 speed release, next to the
multiple selection and the downloaded-file entries, which work on the
same popup.

## Planned: the send-photo dialog's preview, done right

The dialog shipped with a pixel preview and lost it: three MorphOS
validation rounds judged it ugly, and the culprit turned out to be
found only after the decision to pull it. The preview decoded through
`tg_avatar_decode_jpeg`, which is built for avatars and passes through
a 64 by 64 intermediate before nearest-scaling up, so a 320-pixel
preview was a thumbnail blown up five times; no pen path could look
good downstream of that. The dialog now shows the file's name and size
where the picture was, which at least is never wrong.

Bringing the picture back is small and precise: decode with
`tg_image_decode_jpeg_scaled`, the message-photo path, with a source
edge cap sized to the preview box, then hand the pixels to the same
two renderers the dialog already had, direct RGB888 where the photo
pipeline's check passes and the inline photos' pen mapping elsewhere.
The 6 MiB whole-file read cap and the aspect-fit window sizing from
the pulled version are worth keeping. Fits any 0.0.9x cycle, and it is
the kind of change one MorphOS screenshot can judge in a minute.

## Done in 0.0.91: centre the initials inside the avatar circle

Field note from MorphOS: the two letters in a chat's coloured circle,
"SM" for Saved Messages among them, sit slightly off vertically. The
cause is visible in the code rather than in the pixels. Both places
that draw initials, the sidebar row and the chat header, still place
their baseline with a hand-tuned formula, half a text cell below the
square's middle minus a couple of pixels for "the typical Amiga font
descent". That approximation was calibrated on topaz 8 and drifts on
any taller font, which is exactly what MorphOS runs by default: the
same class of bug already fixed for the caret, the reply strip and the
unread counts in 0.0.91.

The fix is to reuse what those corrections introduced. The renderer
already has a helper that returns a vertically centred baseline for a
box from the font's real ascent, and the circles are boxes. Two call
sites change, no new metric and nothing platform-specific; the
horizontal centring, which measures the text, is already right.

## Partly done: avatars and emoji in full colour, with a smooth edge

Done on true-colour screens in 0.0.98: avatars and emoji keep their own
colours there, scaled bilinearly, the avatar with a soft edge on its
disc. On a 32- or 64-colour AGA Workbench the emoji keep their colours
since 0.0.96. Still open from the plan below: avatars on paletted
screens, the 256-colour dither and the 32-colour choice of pens.

Field note: the round pictures in the chat list and in the chat header
look poster-like and their edge is jagged, on MorphOS, AmigaOS 4 and
AROS as much as on a 68k, and on a 32-colour AGA Workbench the emoji
come out brown. Photos on the same screens are already drawn in full
24-bit colour; avatars and emoji never took that path.

Three things cost them their quality today. Every avatar goes through a
pool of shared palette pens: on a truecolor screen at most 160 colours
for all of them together, seeded with a 4x4x4 cube and a grey ramp, so
a face is rounded to the nearest of a few dozen shades, with no dither.
The disc is cut row by row, each pixel either inside or outside, with
nothing in between. And the picture is decoded from Telegram's
160-pixel JPEG at a quarter of its size, 40 pixels, before being scaled
to the 32-pixel circle, which throws away detail the source had.

On the next-generation systems (MorphOS, AmigaOS 4, AROS), and on any
68k running a truecolor RTG screen, an avatar goes the way photos go.
Its RGB is written to the window through cybergraphics; the edge pixels
are blended with the row's background by how much of each pixel the
circle covers (the background colour is known, so the system needs no
alpha channel); and the source is decoded at half size, 80 pixels, and
reduced to the circle by averaging rather than by picking. The finished
pixels are kept per avatar, so a repaint copies them and decodes
nothing.

On a 68k without RTG the result depends on the screen the client
opened, in steps chosen from that screen, never from the machine, so a
68k on RTG gets the full path and an AGA screen on a fast accelerator
gets the AGA one:

- 256 colours: a larger pen pool with ordered dithering, as photos
  already have, and the edge blended in pen space.
- 32 colours, the most common Workbench on AGA and the step to get
  right. The palette there is the Workbench's and few pens, if any, are
  free, so asking the system for each colour returns the nearest one it
  already has: that is where a yellow face turns brown, for the emoji
  and the avatars alike, since both go through the same pens. The
  client reads the colours the screen really has, claims the few free
  pens for the shades that matter most (skin, yellow, red, blue,
  green), and mixes two pens with an ordered dither where no single one
  is close, choosing by hue before brightness, so that yellow becomes a
  dithered yellow rather than a solid brown.
- 16 colours or fewer: today's lean grid, or the initials when the pens
  run out; emoji fall back to their text emoticons, as on a screen where
  they are turned off.

It touches the avatar cache, the two places that draw avatars (the
chat list and the header), the pens of the emoji sheet, and nothing in
the network path. It fits the 0.0.9x line in a slot after the 0.0.95
speed release, the next-generation systems first and the 68k steps
after them, the 32-colour one first among those.

## Done in 0.0.92: say where Telegram sent the login code

A first-time user could not find his code and wrote in. The answer was
not a bug: Telegram does not send an SMS when another device is already
signed in, it delivers the code inside Telegram itself, as a message
from the official service chat. Someone waiting for an SMS concludes the
Amiga client is broken, and every one of them has to be told by hand.

The client already knows. `auth.sentCode` carries a type, and
`tg_mtproto_parse_auth_sent_code` already reads it into
`tg_mtproto_sent_code.type_constructor`, distinguishing app, SMS, voice
call, flash call, missed call and Fragment. It also gets the expected
code length in `type_length` and, where present, a `timeout`. All of it
is parsed and then dropped: the code screen says nothing about any of
it.

Showing it is a couple of lines on a screen that already exists, in both
the GUI panel and the text client: "the code was sent inside the
Telegram app on your other device", or "sent by SMS", or "you will get a
call". Where the type gives a length, the field can say how many digits
to expect; where it gives a timeout, the screen can say when a new code
can be requested, which also explains the silence that follows too many
attempts. The manuals' first-start section gets the same sentence, so
the answer arrives before the question.

## Done in 0.6: sign in by QR code, so no code has to arrive at all

Shipped in 0.6 ("Done after 0.5: login with a QR code" above says how);
what follows is the plan as it was written.

Every login problem this project has had has the same shape: the client
asks Telegram for a code, Telegram says it sent one, and the user never
sees it. It has happened to two different people now, on two different
systems, and neither case was a bug in the request. One was a service
chat nobody thought to look in; the other was an account that Telegram
wanted to set up a login email for before it would send anything. The
client can say all of this now, and it does, but saying it is not the
same as not needing it.

Telegram has a login route that skips the code completely, and it is the
one its own desktop client offers first. `auth.exportLoginToken` returns
a token that lasts about thirty seconds; the client renders
`tg://login?token=<base64url>` as a QR code; the user points an
already-signed-in phone at the screen and confirms; `updateLoginToken`
arrives, the client calls export again and gets `auth.loginTokenSuccess`,
or `auth.loginTokenMigrateTo` and then `auth.importLoginToken` on the
datacenter it names. Two-step verification still asks for its password
afterwards, as it does today.

For a retro machine the drawing is the easy half: a QR code is a grid of
black and white squares, which is the cheapest thing this renderer can
put on a screen, and it works on a plain AGA display as well as on RTG.
The work is a QR encoder and the token exchange, and the reward is a
first login that cannot fail because a message did not arrive. The
existing code path stays: a phone that cannot scan, or a user who
prefers typing, still gets the number and the code.

## Done in 0.1: the new name, Amigram

Telegram's API terms let an app's title carry the word Telegram only
after "Unofficial" (2.3). The title already says "Unofficial Telegram
Amiga", which complies; the plan is a name that needs no qualifier at
all: Amigram. It is free on Aminet, OS4Depot and The AROS Archives, and
it follows the "-gram" names many third-party Telegram clients use. The
sentence the terms ask for (2.2), an unofficial client that uses the
Telegram API and is part of its ecosystem, stays where it is.

Unlike the title, the name is also how the channels and the installers
know the program. Easy2Install on MorphOS expects the archive, the
drawer and the executable to share one name and reads the installed
version from the executable, so a renamed program looks like a new
package to it and an existing install would never hear of the new one.
The move therefore comes in steps. One last release as TelegramAmiga
says that the program becomes Amigram. Then the new archives replace
the old ones through their Replaces fields everywhere: the maintainer of
MorphOS-Storage and Easy2Install confirmed that a new archive, drawer
and executable named Amigram, with a readme whose Replaces line names
the old archive the way Aminet's does, is all it needs there. OS4Depot
and The AROS Archives have the same field. AmiUpdate is not used yet, so
the program starts there as Amigram. The repository is renamed too;
GitHub keeps the old address working. The readme and the manuals of
that release carry a short "coming from TelegramAmiga" section: which
files to copy from the old drawer (telegram-auth.bin and the data
drawer, the downloads if wanted) so the new one starts with the same
session, chats and settings.

What changes: the executable (Amigram), its icons and the console
marker (Amigram-TUI, the self-launch reads "TUI" in the name as today),
the drawer, the archives, the version string, the manuals and every
text. What does not: the files the client keeps (telegram-auth.bin and
the data drawer), so a user who copies the new drawer over the old one
keeps the session. It lands in the 0.0.9x line, so the 0.1 beta ships
as Amigram.

For the first releases under the new name, everything published carries
a line after it: "Amigram - Unofficial Telegram Amiga Client", so that
whoever knew the old name still finds and recognises the program. The
terms allow the word Telegram in a title after "Unofficial". It goes in
the readmes, the manuals, the Aminet Short line, the OS4Depot and AROS
Archives descriptions, the GitHub release titles and the README; the
packaging keeps it in one variable, TAGLINE, so dropping it later is one
line.

After 0.5 the line went: the new name was known by then. From the
release after it every title is the name alone, and the descriptions
open with what the program is, the first native Telegram client for the
Amiga ("First native Telegram client for Amiga" where a channel takes a
40-character line). That is a description, not a title, so the word
Telegram needs no qualifier there. The sentence 2.2 asks for stays.

One part is not in the code: the name Telegram's login notice and the
active sessions list show ("TelegramAmiga 0.0.99 on MorphOS") is the
title of the app registered with the api_id on my.telegram.org. It is
changed there to Amigram in the same release. The system and the
version after it come from the client and follow each release on their
own.

## Planned: create an account from the client

When a phone number has no account yet, auth.signIn answers that a sign
up is required and attaches Telegram's terms of service. The client
already recognises that answer and can build auth.signUp, but only from
the command line, where it was written for Telegram's test numbers: the
GUI and the text client stop at "sign-up required". The plan is a "New
account" step in both login wizards: first name (required) and last
name, the terms of service as Telegram sends them, Accept
(help.acceptTermsOfService), then auth.signUp, after which everything
goes on exactly as after a login. An invalid name, an expired code and
a number already in use each get a message that says what to do.

Development was meant to need no new SIM: Telegram's test servers
accepted numbers of the form 99966XYYYY with a fixed code. Since early
2026 they refuse every code (seen here on 2026-12-18 on test DC 1 and 2,
and reported by other clients). The test server still reads auth.signUp
and answers PHONE_CODE_INVALID without a right code, which checks the
request; the window's screens were looked at on the G5 with a drill build
(TG_LOGIN_SIGNUP_DRILL: no network, canned terms, "Bad" as first name for
a refused name) on 2026-12-18; the live sign-up needs a real number
without an account.

Two limits are not ours to lift. The code for a number with no account
cannot arrive in the app, it has to come by SMS or by a call, and
Telegram does not promise that to unofficial clients: it may ask for an
email first, which the login already explains, or send nothing. And
Telegram puts accounts that sign in through unofficial clients under
observation; a brand-new account made from one looks like the usual
spam pattern. So the manual keeps recommending the official app to
create the account and this client to use it, and the feature is for
the people for whom that is not an option: a phone that receives SMS
and no smartphone. It fits the 0.0.9x line after the 0.0.95 speed
release.

## Planned: AmiUpdate on AmigaOS 4

On hold since 2026-12-20: the account was asked for on the AmiUpdate
site and nobody answered, so the entry waits until someone does; 1.0
goes out without it. The version keeps the two numbers the system
compares (0.5).

A user asked for the client among the updates AmiUpdate offers, the
update tool of AmigaOS 4 (the other systems have no equivalent). Its
server keeps only a version and an address per program; the archive
stays where it is, on OS4Depot, and AmiUpdate unpacks our lha as it is.

What the system needs was checked in the OS4 VM on 2026-09-12. The
`Version` command shows our three numbers, but a comparison reads two:
asked whether 0.0.92 is at least 0.1, the system says no. That is why
the beta drops a dot, and why the entry starts at 0.1: from there every
alpha is older, and the first update AmiUpdate offers is the beta. The
installed program is found without help, in `APPDIR:`, which AmigaOS 4
keeps of the programs it ran, so the entry needs no path and nothing has
to be written to `ENV:AppPaths`.

Because the entry starts with the beta, it starts under the new name,
Amigram. Steps: the maintainer opens the account on the AmiUpdate site;
the entry's fields are then written out (how the form takes a version
is still to be seen, its database lists three-part ones too); the
address is the stable OS4Depot link of the renamed archive. An
`AutoInstall` script, which would update the binary, icons, manuals and
licences and leave the session and the data drawer alone, comes later,
after a release or two with the plain entry, and is tried in the OS4 VM
on a drawer with a real session, RollBack included.

## Done in 0.1: the api credentials the packages carry

Every package ships the same api_id and api_hash in a plain text file, so
that the client works the moment it is unpacked. That convenience has two
costs. The credentials are published, which is the one thing Telegram's
terms tell developers not to do with them, and everybody shares one set
of limits. The default pair belongs in the binary instead, with
`data/telegram-api.txt` kept as the override for anyone who wants their
own; the file stops being part of what we distribute, and a new pair can
be rolled out with a release. The pair already belongs to an account of
the project's own, not to a personal one, so it stays; it goes into the
binary from a local file kept out of the repository, so that the public
source does not publish it either.

## Done for 0.0.98: the day of older messages

A message shows only its time, `HH:MM` in the bubble and `[HH:MM]` in
the text client, so one written on an earlier day does not say which day
that was. A tester pointed it out on 2026-10-20: for today the time is
enough, for earlier days the day is needed too. The plan follows
Telegram's own apps: where the day changes in the transcript, a small
centred line gives the date ("Yesterday", or the day and the month, with
the year when it is not the current one), and the bubbles keep their
HH:MM. The text client prints the same line between its transcript
lines. Which day is today has to come from the same clock the message
times use, Telegram's time in the Locale's zone when the Amiga's own
clock was never set, or a machine left on 1978 would call every message
old. The words stay English until the translations after the beta.

Done on `main` on 2026-10-25. The line belongs to the row below it, so the
heights, the scrolling and the clicks stay in step; the text client
already had its `--- 15 Nov ---` line between two days and now also opens
a page of older messages with one.

## Done for 0.0.98: an underscore stays an underscore

Bold, italic, code and strike reach the screen as markers inside the
message text: the engine wraps each such span in `*`, `_`, `` ` `` or `~`
(`tg_msg_entity_marker` in `tg_mtproto_login.c`), and the GUI's painter
takes each of those characters as a style switch and does not draw it
(`tg_gui_draw_markup` in `tg_gui.c`). A character the user really typed
is read the same way. A tester sent an underscore on 2026-10-20 and it
vanished, turning the text after it italic; `2*3` or `~/docs` would do
the same in bold and strike. Only links are exempt today. The fix gives
the markers bytes that text never carries, control codes below 32, the
way the emoji already travel as pairs of their own: the painter switches
style on those and draws every printable character, and the text client,
which shows the markers as they are, turns them back into the same
visible characters. Whatever takes message text out of the painter (the
clipboard, the pop-up, the window title) strips them, as it already
expands the emoji pairs, and the self-tests carry a message with a
literal `*`, `_`, `` ` `` and `~` in it.

Done on `main` on 2026-10-25 with the bytes 0x1C to 0x1F
(`include/tg_text_style.h`); a byte of that range arriving in a message
becomes a space before the markers go in, so text cannot fake a style.

## Done for 0.0.98: typed emoticons become emoji

A tester asked on 2026-10-20 for the usual text emoticons to turn into
their emoji as they are typed, `:)` into the smiling face, as many chat
programs do. The client already knows the pairs the other way round: it
writes an emoji it cannot draw as its emoticon
(`tg_mtproto_display_emoticon` in `tg_mtproto_probe.c`), and the
composer already holds the picker's emoji as two-byte pairs that it
draws and sends as the real emoji. The plan: a short fixed list (`:)`,
`:-)`, `:D`, `;)`, `:P`, `:(`, `:'(`, `:O`, `<3` and their close
variants), each mapped to an emoji the picker already draws; an emoticon
is replaced when it stands on its own, at the start of the text or after
a space, once a space, Return or Send follows it; Backspace straight
after a replacement brings the typed characters back; and a setting
turns the whole thing off. Nothing changes inside a link, and the text
client keeps sending what is typed.

Done on `main` on 2026-10-25, with the switch in the Settings menu next to
"Enable emoji" (and greyed out with emoji off), kept in
`data/telegram-emoticons.txt`.

## Done for 0.0.98: reactions

A user asked on 2026-10-21 whether posts can be marked with an emoji:
the reactions every Telegram app shows under a message. Two halves.
Seeing them: each message already carries its reactions, and the client
reads past them today, since it has to in order to reach the fields
after them. Reading the counts instead, and drawing a small row under
the bubble, each reaction as an emoji from our sheet with its number, or
as its emoticon where the picture does not fit, is the first step,
together with the update Telegram sends when the reactions on a message
change. Adding one: a right-button menu on a message, like the chat
list's, with a React entry offering the reactions we can draw, sent
with `messages.sendReaction`; choosing our own reaction again takes it
back, and when a group does not allow that reaction the client says so.
Custom emoji and paid reactions show as a plain mark, and the text
client prints the counts after the line.

Done on `main` on 2026-10-25: up to four reactions kept per message, in
34 bytes (about 1 KB more for the plain-68000 build), the update
Telegram sends when they change, `messages.sendReaction` to add or take
back one, and `/react <id> <name>` in the text client. The periodic
refresh followed the same day: every 20 seconds the GUI asks
`messages.getMessagesReactions` for up to 16 messages in view (8 on the
plain 68000 build) that are not the user's own and already carry
reactions, as Telegram's reactions page asks of apps (every 15 to 30
seconds); the answer goes through the same update path as a push.

## Explained: the rare crash on AROS x86_64 is the e1000 network driver

Seen once during the 0.0.92 field test, on 2026-09-02, in the AROS One
x86_64 VM: a Software Failure requester, error 0x80000008 (privilege
violation), PC inside the kernel's `tlsf_malloc`. Nobody was at the
keyboard. The client had been left open on a media-heavy group for a
few minutes and the requester was there on return, so the likely moment
is the background poll handling a message that arrived meanwhile. The
same build then ran for hours on the same VM without a repeat.

A crash inside the allocator means the allocator was the victim: some
earlier write corrupted its metadata. The trace behind "More..." would
have named the caller, and it was lost when the VM restarted. What has
been ruled out since, with evidence rather than reasoning: the 0.0.92
parser and label code under AddressSanitizer on the host (all six
self-tests clean), LP64 warnings in the touched files on the x86_64
build (none), the decode buffers (the decoder clips to the buffer it is
given), the `.pgc` canonical cache and the thumb store (both validated
before any allocation), and the executable-bit hook (download path
only, `AllocDosObject` for the FIB).

What we do not know is whether it is a 0.0.92 regression at all. The
x86_64 lane has a history of its own, and 0.0.92 fetches more images
than 0.0.91 did, so an old defect can surface more often without being
new. Not a release blocker on one occurrence, by decision, but it stays
here until it is either reproduced or explained.

A second time on 2026-10-18, in the same VM, with 0.0.97 code (8b40da6
and a test patch that makes up a message every 20 seconds): error
0x80000008 again, this time in the `input.device` task, PC inside
`tlsf_freevec`. The client's log stops after the first new-message
pop-up had opened, at 20 points; the beep was off, so the chime never
ran. With input.device dead, "More..." could not be pressed. Two more
runs of the same binary on the same VM, six pop-ups and then about
thirty in ten minutes, each opened, closed after ten seconds and the
client ended with Ctrl-C, did not fail, nor did the i386 VM, OS4,
MorphOS, the Vampire, the G5 and AfA_OS. Again the allocator as victim,
again not reproduced. AROS x86_64 runs Intuition's window closing on
the input.device task (CloseWindow waits for it), so a pop-up closing on
memory that something else already damaged would fail exactly there;
CloseWindow itself closes only the font Intuition opened, not the one
we set (read in AROS's closewindow.c).

On 2026-10-20 the pop-up was checked against the AROS sources, call by
call: its font, window, pens and corner bitmap are opened, used and
released in an order AROS supports, and the RastPort it measures with
allocates nothing. Since the first crash came before the pop-up existed,
the damage more likely comes from work both share, the receive, media and
redraw paths, with the pop-up's close as the place where it shows. An AROS
build with `-DTG_DIAG_POPUP` logs every step of the pop-up and of the title
and AppIcon updates.

Reproduced on 2026-10-20 in the same VM, booted with `mungwall
debug=serial` (guard walls around every allocation, the kernel's trace on
the serial line), with the test patch that makes up a message every 20
seconds: after 23 minutes, after two hours and after almost three. The
third run had the debug log on disk switched off, so writing it is not
the cause. With input.device dead "More..." cannot be pressed, but the
VM's memory can be saved through QEMU's monitor, and the crashed task
keeps the alert's registers; its stack, read against the symbols of the
client and of the kernel and crt.library files on AROS One's install
ISO, gives the whole path. The background poll closes the temporary
stream that keeps a history request's progress lines out of sight
(`tg_mtproto_close_quiet_stream`); `fclose` goes into AROS One's
crt.library, whose `close()` frees the file's control block, and that
block had already been freed: its guard header was already overwritten,
and taking it off mungwall's list of allocations failed on the pattern
mungwall leaves in freed memory. The client crashed first, and
input.device died right after on the same instruction, because that list
was left broken. Without mungwall the same double free damages the
allocator's own lists, which is the `tlsf_malloc` and `tlsf_freevec`
crashes above; a double close of a file on disk frees one of the SFS
filesystem's locks twice, which is what the second run reported.

That reading was wrong, and so was the next one. Two fixes went in on
the way, each sound on its own: the temporary streams no longer take
their name from the nesting depth (ed74206), and AROS no longer tries to
open /dev/urandom on every encrypted message (36095fd). Neither cured
the crash: on 2026-10-25 the client still crashed after 15 minutes, and
after 2 with the pop-up switched off, always with a DOS allocation as
the victim.

The answer came from small test programs with none of the client's code,
built with the client's recipe and run in the same VM with mungwall:
creating, writing and deleting files in T: (2 million rounds) and the
client's own remove-then-create (3 million) ran clean; a program that
fetches 64 KB over a new TCP connection per request and writes a file in
T: after each crashed after about 1160 requests, and one that keeps a
single connection open and only reads crashed after about 180,000
rounds, inside the kernel's software interrupt dispatch. The second run
of the first program gave the whole path: in interrupt 43, the e1000
network card's, `e1000func_IntHandler` calls `e1000func_clean_tx_irq`,
which hands a sent packet's 1518-byte buffer back with `FreeMem`, while
the interrupted task was itself inside the allocator closing a file.
Memory may not be freed from an interrupt on AmigaOS or AROS; when the
two meet, the allocator's lists are broken and whoever comes next
crashes. The client meets it sooner than the test programs because it
allocates and frees all the time (every DOS call does) while the network
is busy.

So nothing to fix on our side. The same fault had already turned up in
September while porting BebboSSH to AROS x86_64; it was reported to
AROS's developers then and fixed on their side, most likely in the
nightly builds first and not yet in AROS One. Until a user's AROS
carries that fix, another network card model avoids it (QEMU and
VirtualBox both offer e1000 by default).

## Planned: two MorphOS popup glitches

Both reported from the field on 0.0.9 and both about the right-click popup
living next to inline photos.

1. DONE in 0.0.93, to be confirmed on the machine: the popup was drawn
   BEHIND the picture because the photo replay writes straight to the
   window RastPort after the blit. The popups (context menu, mention list,
   emoji panel) are now painted once more right after the replay, onto the
   window, through the same core painters.
2. On an own screen, right-clicking in the conversation to pick an entry
   makes the chat flicker. The popup path repaints more than it needs to
   there; the transcript should keep its pixels while only the popup area
   is composed.

Neither affects the other lanes, where the replay goes through the friend
bitmap before the blit rather than to the window.

## Planned: photo speed under AfA_OS

Rows were handed to cybergraphics in blocks of 8 on the 68k line, which took
the per-slice cost from 220-820 ms down to 0-20 ms on a Vampire. AmiKit still
showed a tail of slow slices (180-620 ms), so the per-call overhead there is
higher than elsewhere. First move, cheap and mechanical, is on main:
TG_GUI_PHOTO_REPLAY_ROWS is 16 on m68k as well (12 KB more of staging
buffer).

Measured on the PiStorm under AmiKit (October 2026): the tail survives, so
the cost is not the call count. The log says where it is instead:

- The slow slices (280, 320 and 600 ms in one run) all fall on the photo
  viewer's last quality pass, the turn that also writes the photo's cache
  file to disk. The pacer books that write as replay and halves the replay
  budget for a while. Moving the write to a turn of its own, as the cache
  read already has, would keep the two apart.
- A full repaint of the window costs about 300 ms there (15 ticks at
  50 Hz), with photos on screen or without them: 17 repaints with photo
  rows and 7 without, the same median. The photo rows are a small part of
  it; the text, drawn through the AfA bitmap-text compatibility path, is
  the rest. And every quality pass of an inline photo repaints the whole
  window today. Repainting only the photo's rectangle on a pass, and
  making the text path cheaper under AfA, are the two moves that would
  actually be felt.


Same PiStorm board, two operating systems, two very different speeds: photo
loading under AmiKit (which runs AfA_OS) is noticeably slower than on a
Vampire, while CaffeineOS on that same PiStorm is quick. The hardware is
therefore innocent; something in the AfA_OS graphics path is costing us.

First step is cheap and decisive: run both with `--gui-live-debug` and
compare which replay path each one reports. If AmiKit logs the pen path
where CaffeineOS logs the CyberGraphX one, the RGB888 self-check is failing
under AfA_OS and the fix belongs there (why it fails, and whether the window
RastPort is usable when the off-screen buffer is not). If both report the
same path, the cost is elsewhere -- most likely in the AfA bitmap-text
compatibility work, which already replaces Text() with BltTemplate glyph
runs and is the one thing this configuration does differently.

## Initial Non-Goals

- End-to-end encryption for secret chats
- Full support for heavy media
- Complete compatibility with every feature of modern Telegram clients
