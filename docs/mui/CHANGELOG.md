<!--
Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Changelog of Amigram for MorphOS (MUI)

## [beta 0.95] - 2026-12-26

### Added
- The viewer shows the sizes a photo comes in as frames at the top on the
  left. A click on one downloads and shows the photo at that size, up to
  the 2560 pixels of an HD photo, and the next ones open at it too.
- In the third column a click on a file downloads it, with its progress in
  the row, and opens it when it is here; a click on a voice message or a
  song plays it. The right button has "Download" too, and still shows the
  message in the chat.
- The lists of the third column (photos, files, links, voice messages...)
  have their icon beside the title.
- The list holds 512 chats, it was 128. The older ones come by themselves
  after the first start.
- With folders the Archive has its own button under them, in the column at
  the left, with its unread chats. A chat dropped on it is archived.

### Changed
- About is a window as Telegram's own are: the program's icon and version at
  the top, the author's logo, a sign beside each part, and a button that
  opens the sources and the new releases on GitHub. The text fills it, where
  it was broken at half of its width. (In the archives since the afternoon of
  2026-12-26.)

### Fixed
- "Check now" and the daily look for a newer version could miss a release
  for a while after it came out: Telegram answered with what it had found
  before. It is asked anew each time. (In the archives since the afternoon of
  2026-12-26.)
- A click on a folder, or on "All chats", with the Archive open left the
  archived chats on show under it. The same with a community's chats.
- Long messages, such as where a file was saved or why something was
  refused, are shown whole, over more lines: they were cut after 47
  characters. The questions wrap long names too.
- A folder shows all the chats put in it from another device, also those
  the list did not have.
- The scroll bars can be seen in night mode, and in the other dark theme:
  they were black on a ground that is almost black.

## [beta 0.94] - 2026-12-26

### Added
- "Check now", in the settings under "Check for updates", looks for a
  newer version at once and says what it found. The switch above it only
  says whether the program looks by itself, once a day.

### Fixed
- Editing a message with a link put the preview of the page into the
  composer too, and saving sent it as if it had been written. The same for
  a scheduled message.
- After an edit the preview of the link stays, or is the one of the new
  link, and the message says at once that it was edited. The preview was
  gone until the chat was opened again.

## [beta 0.93] - 2026-12-26

From here on a version has one point only: 0.93 comes after 0.9.2.

### Fixed
- The program runs on computers without AltiVec (a G3, a Sam460, an X5000,
  an Efika) too: a WebP picture with transparency, as most stickers that
  stand still are, stopped it there, and so could an HEVC film. Films may
  be slow on them.
- The stickers in the panel, the custom emoji and the small pictures of the
  sets are seen without a WebP datatype in the system too: there they
  stayed plain emoji.

## [beta 0.9.2] - 2026-12-25

The first public beta.

### Added
- The window of Telegram Desktop in MUI: a column of folders, the chat
  list, the chat, and a third column with the profile, the shared media
  and the members. Themes, wallpapers, night mode and colour emoji.
- Voice messages, songs (MP3, Ogg Vorbis, FLAC) and films (MP4 and WebM in
  H.264, HEVC and VP9) play in the window, with the decoders inside the
  program. Voice messages are recorded with AHI.
- Animated stickers, GIFs, stories, Instant View, polls, checklists,
  places, scheduled messages, message effects, reactions, translation.
- Groups, channels, forum topics, folders and communities made and run
  from the program, with statistics and the log of the admins.
- Several accounts, proxies, a passcode, the privacy settings, the devices
  and the use of the disk.
- Shortcuts of your choice, an ARexx port and twelve languages, with a
  manual in each as AmigaGuide, plain text and a page with pictures.
- New versions are found in the public channel @amigram1, checked against
  their author's signature and installed from the program.
