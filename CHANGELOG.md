# Changelog

Amigram (TelegramAmiga up to 0.0.99), a from-scratch native MTProto
Telegram client for AmigaOS 3.x, AmigaOS 4.x, MorphOS and AROS (i386,
x86_64 and, from 0.0.94, aarch64). Dates use YYYY-MM-DD. Each release
ships on every platform lane of its time unless noted: six from 0.0.94,
seven from 0.0.96, which adds the text client for the plain 68000.

The MUI program for MorphOS counts its versions apart: see
[docs/mui/CHANGELOG.md](docs/mui/CHANGELOG.md).

## [Unreleased]

### Added
- Five ARexx commands: SENDFILE sends a file to a chat, a picture as a
  photo unless DOCUMENT follows, with a CAPTION if given; MARKREAD marks a
  chat as read without opening it, MESSAGES answers with the newest
  messages of the open chat, STATUS says whether the program is online,
  and HELP lists the commands.
- The caption of a photo, a file or an album takes the same formatting as
  a message: **bold**, __italic__, links and the rest.
- ARexx: CONTACTS answers with the names of the account's contacts,
  UNREAD "chat" with how many unread messages that chat has, and MESSAGES
  "chat" [n] with the newest messages of a chat that is not open, which
  stays unread.
- An ARexx script of your choice can run when the program starts, when it
  quits, when the connection is lost and when it comes back, as one
  already could for new messages. They are chosen in the settings, under
  ARexx.
- The rich messages some bots write, with headings, lists, tables, quotes
  and pictures among the words, are read and shown as text with styles.
  They used to come out empty, or not at all.

### Changed
- For developers: the window is now one front end among those possible.
  The drawing, the clipboard and the reading of the settings are files
  of their own, and the makefiles take the front end to link from
  GUI_FRONTEND_SRC, so that a client on another toolkit can use the
  same Telegram code. docs/FRONTENDS.md explains how, and examples/ has
  the smallest one. Nothing changes in use.
- A song in a chat shows who plays it and its title, as the other clients
  do, instead of the name of the file; a file that does not say keeps its
  name.

### Fixed
- The look for a newer version could miss a release for a while after it
  came out: Telegram answered with what it had found before. It is asked
  anew each time.
- Editing a message with a link put the preview of the page into the
  composer too, and saving sent it as if it had been written.
- After an edit the preview of the link stays, or is the one of the new
  link, and the message says at once that it was edited. The preview was
  gone until the chat was opened again.
- Choosing a folder while a forum's topics are in the list shows the
  chats of that folder. The topics stayed there, and only "All chats"
  led out of them.
- A message that answers one of another chat was missing from the
  conversation. It is there now, with the words it answers or, without
  any, the kind of thing they were on: a photo, a file, a link.
- A chat that another client set to "no sound" stays silent here too: it
  used to ring as the others.
- A long message can be edited: with more than about 450 characters the
  new text was refused.
- The chats follow what the account does with all private chats, all
  groups or all channels, as set in another client: with all groups
  silenced there, they popped up here. A chat with a setting of its own
  keeps it, and so does one asked to ring here.
- A poll with a picture in one of its answers can be read and voted. It
  used to say "[Media]" and nothing else.
- A login code that Telegram sends to the account's email address is
  accepted. It used to be refused as if it were wrong.
- An Ogg Vorbis song sent as a file arrives as music. Telegram used to turn
  it into a voice message, which many programs could not play.
- The words of a hidden text are covered in the chat list, in the
  notices and above a reply as well, not only in the message itself.
- The time of a message written in the other half of the year was an hour
  off, because the clock had changed since. It is right where the time
  zone is known: a TZ or TZONE variable with the rule of the summer time,
  or a European city, as MorphOS keeps it.
- An open group kept its messages only for a few attempts when the
  connection was lost, and then stood empty until it came back. They stay.
- Offers for gifts, prices of messages, answers added to a poll, suggested
  posts and other events that read "Service message" now say what happened.
- Places with a name, live locations, checklists, invoices, games,
  stories, giveaways, paid media and live streams say what they are
  instead of "[Media]": the place's name and address, the items of a
  list and which are done, what is sold and for how much. Reactions,
  views and buttons of those messages are shown too.
- A picture sent as a file has its small picture in the chat, as from
  the other clients: Telegram was not told what it was.
- The .lha archives open cleanly in UnArc on AmigaOS 3.9 and the systems
  built on it, which said "Failed to open file 'Amigram/'" once for each
  drawer: the archives no longer carry separate entries for the drawers.
  The 1.0 archives were made again this way; the programs in them are
  the same.
- Editing the caption of a photo or of a file no longer puts its label,
  "[Photo]" or "[File: name (3 MB)]", in the text that is saved, and a
  photo given its first caption shows it at once.
- Copy text and Translate no longer appear on a photo or a file sent
  without a caption, where they took its label, "[Photo]", for the text;
  with a caption, Copy text copies the caption alone.
- With a folder on show, a message to a chat outside it is counted on
  that chat and told by the pop-up and the sound, where it was passed
  over.
- Saved Messages shows in the folders that hold it.
- A start that finds no connection keeps the small avatars of the last
  run; it emptied their file.
- A chat put into a community or taken out of it says so in its
  messages, where they only said "Service message".
- The times of the messages are Telegram's own also when the machine's
  clock is a little off: with a clock some seconds slow or fast they
  read a minute early or late. A clock more than three minutes off is
  followed as before.
- A t.me link to a chat that is in the list opens it without asking
  Telegram, which answers only so many of these questions: after a few
  the links went to the browser.
- The letters of a chat without a picture are those of the first and of
  the last word of its name, as in the official clients, and signs and
  emoji are passed over.
- Edit is no longer offered on a poll or a sticker, which cannot be
  edited.
- The pinned bar, the last message in the chat list and the line of a
  reply no longer show the numbers and the addresses of a message's
  links, which are for the message itself.
- With a forum's topics in the list, the ARexx commands SEND, SENDFILE
  and MARKREAD answer that there is no such chat (code 5): the name of a
  topic was taken for a chat's, and could reach another chat.
- With the Polish texts on a system set to a Western alphabet, a letter
  that alphabet lacks is shown without its accent instead of as "?".
- The program's drawer is let go of when a program started from its icon
  ends: it stayed "in use" and could not be deleted until a restart.
- In a channel you run, a post has the channel's name, as in the other
  clients, and not the name of who wrote it, unless the channel signs its
  posts with their profile.

## [1.0] - 2026-12-22

### Added
- The manuals come as AmigaGuide too, Manual-EN.guide and
  Manuale-IT.guide, one page per section with a contents page; Help in
  the Amigram menu has a Manual button that opens the one of your
  language in MultiView.
- On MorphOS, Play on a music message (MP3, FLAC, Ogg Vorbis) plays it
  in the window through Reggae, with Stop in its menu and a line when
  it ends; what Reggae cannot read (an Opus voice message, today) goes
  to the media player as before, and for Opus the status line says that
  MorphOS has no decoder for it. `--voice-play <file>` plays a file the
  same way from the Shell.
- An MP3, FLAC, Ogg Vorbis or Ogg Opus file sent from Amigram goes as
  music, with its length (read from the file), so it plays in every
  app instead of arriving as a plain file.
- On AROS, an Amigram installed by PkgManager (in SYS:Packages) no
  longer replaces its own files when a new version is out: the notice
  says to update it with PkgManager, so that the package manager keeps
  knowing its files. The same for "Language..." and the text client's
  /update and /language.
- Settings > Public screen: the window opens on a public screen of
  another program (a Directory Opus or IBrowse screen, say), chosen
  among the ones open, or on the default one as before; when the chosen
  screen is not open, on the default one. Tried on MorphOS.
- The text client's line holds four messages (two on the 68000 build)
  and goes as consecutive messages, cut the way the window cuts a long
  text (issue #14): at a line break, else a space, never inside a
  letter. A "/silent" line is silent whole; at the first part that does
  not go the client says how many went. Tried on MorphOS: a 9000
  character line arrived as three messages.
- Cyrillic beside Latin letters in one window: Settings > Cyrillic font
  takes a second font, in Amiga-1251, opened at the size of the window's
  font; while it is set, a Cyrillic letter the text's own character set
  lacks is drawn with it, in the messages, the chat list and the line
  one writes in, so Russian and Italian can share a message. Settings >
  Type in Cyrillic makes the keyboard's letters 0xC0-0xFF (a Russian or
  Ukrainian keymap gives them) type Cyrillic instead of Latin accents.
  What leaves is UTF-8, as always; a requester, a menu or a
  notification still spells Cyrillic in Latin letters, and so does the
  window without a Cyrillic font. Tried on MorphOS with a copy of
  DejaVu Sans set to Amiga-1251.
- Play on a video Telegram marks as streamable (its index first, as
  the phones send them) starts the player of Settings > Media player...
  before the download ends. The window writes the pieces into a pipe
  (PIPE:Amigram-<id>) the player reads, without waiting on it, and
  starts the player once, at the speed measured so far, the rest will
  be here before the player gets to it. A player slower than the line
  is fed from the file once the download has closed it. Other videos,
  no player set or no PIPE: on the system: as before, after the
  download. Tried on MorphOS with a 3 MB and an 18 MB video, the copy
  the player read identical to the file.
- An MP4, M4V or MOV file sent from the paperclip or the menu goes as a
  video, as a phone sends it: its length and picture size read from the
  file, streamable when its index comes first, so it plays in the other
  apps and gets its frame. A file that does not say them goes as a file,
  as before.
- Communities, Telegram's groups, channels and bots gathered under one
  name (layer 236), in the window. Which communities the account is in
  and their chats are read from Telegram a little after the start and
  on Reload chat list, and kept for the next start. A community the
  account keeps gathered stands in the chat list as one row, where its
  newest chat would be, with that chat's last message and the unread
  messages of all its chats; its chats leave the list. A click lists
  them under a band with the community's name, the way back (as ESC);
  the chats of it the list does not hold follow, marked as not joined
  yet, and a click on one offers to join it, or to read it where
  Telegram lets members read it without joining. A community's row
  offers Show its chats apart, and a chat of a community shown apart
  offers Gather in <community>; both change it on Telegram, so the
  other devices follow. Tried live on a community made for the test
  around a test group: the row, its list, apart and gather. The text
  client lists the chats one by one, as before.
- What a community's admins do, in its list's row menus: Hide from the
  community or Show in the community (a hidden chat is listed to its
  own members only), and Remove from the community..., asked first. A
  group or channel the account runs that is in no community offers Add
  to <community> (Add to a community... picks one when the account runs
  more). The chats asking to join show as a number on the community's
  band and as Requests to join (n)... in its row menus: one requester
  each, to let it in, turn it down, let every one in, or leave them for
  later. In a group's members list, a member of a group whose community
  the account runs offers Ban from the community..., out of every chat
  of it, or Let back into the community. Telegram sets whether a chat
  is shown when it joins and will not change it after, so hiding or
  showing one takes it out and puts it back the other way (back as it
  was if that fails). The chat a community was made around stays shown:
  Telegram's "nothing changed" reads as such on the status line. Tried
  live on a test community with a second test group: added, hidden,
  shown, taken out.
- A community made from the client: a group or channel the account runs
  that is in no community offers Make a community from it... in its row
  menu; the community takes a name (the chat's own to begin with) and
  starts with that chat, its maker as owner, ready for the admins'
  items above. Tried live: made around a test group, read back from
  Telegram, then deleted.
- A supergroup's or channel's look, for its admins: Look... in Edit
  group / Edit channel shows its boost level, name colour (channels),
  profile colour, emoji status, wallpaper, emoji pack and sticker pack
  (groups), and changes each. The colours are the ones Telegram offers,
  named by their hue and marked with the boost level they want; the
  name and profile colours take a pattern from the emoji Telegram
  offers for patterns; statuses are named after their emoji; the
  wallpaper is a soft colour or a picture from a file; the packs come
  from the account's own or by name or t.me link. Telegram's "more
  boosts needed" and "too few members" show as such on the status
  line. Tried live on a boosted test channel (level 8): name and
  profile colours with their patterns and the status change, the
  wallpaper asks for more boosts as Telegram says. The emoji pack is a
  group's only: a channel's panel no longer offers it.
- Who reacted, on the message itself: when a message has three
  reactions at most and Telegram names who gave them (private chats
  and small groups), each reaction shows the small round pictures of
  those people in place of its count, overlapping as on the official
  apps, from the recent reactions the message already carries. A
  picture not at hand yet is a coloured disc; with Avatars off all of
  them are; a chip too narrow for them goes back to the count. Who
  reacted... in the message's menu still lists everyone.
- An account made from the client. When the code was right and no
  account stands behind the number, Telegram sends its terms of
  service with the answer: the window shows them in a requester
  (Accept or Cancel), then asks the first name and the last name,
  which may stay empty, and makes the account with auth.signUp; the
  terms then go back accepted, as the official apps do. The text
  client does the same at its prompts, with yes written out to
  accept. A name Telegram refuses brings the names back, an expired
  code or a number that got an account meanwhile goes back to the
  number. Telegram's test numbers no longer sign in (since early
  2026 every code is refused there), so there was no live sign-up:
  the test server read auth.signUp and answered as it should without
  a right code, the text client's prompts were driven on the Mac, and
  a drill build (TG_LOGIN_SIGNUP_DRILL, no network) showed the
  window's screens on MorphOS: the terms requester (with and without
  a minimum age), the one without terms, the names, a refused name
  and Cancel.
- Voice messages heard in the window on AmigaOS 3.x, where
  opusfile.library (Aminet util/libs, the user's to install: it is not
  in the package) and AHI are there. Play on a voice message decodes
  it a little at a time at the window's quiet moments, halved to 24 kHz
  mono, into a ring of two-second blocks that go to ahi.device two at
  a time without a gap, so a slow repaint of a large window does not
  leave the sound without its next block. A 68040, a 68060 or a Vampire
  starts the sound a second in and decodes while it plays; a 68020 or a
  68030 decodes
  first, as much as a quarter of the largest free block holds, with the
  status line counting, and plays a longer message in parts. Play,
  which then reads Stop, ends it, and opening another chat does too.
  Without the library, on the other systems, or for a voice message
  that is not Opus (a bot can send one as MP3), Play hands the file to
  the media player as before. `Amigram --voice-play <file>` plays one
  from the Shell and gives the times, to measure a machine.
- The sticker panel. The paperclip's Sticker... opens it over the
  composer, where the emoji panel sits: the favourite and recent
  stickers first, then each of the account's sets, a tab at a time
  between the band's arrows (Tab and Shift+Tab from the keyboard). A
  click on a sticker sends it, or the arrows and Return; Esc closes
  the panel. Where "Sticker pictures" is on and a WEBP datatype reads
  them (a 68040 or faster, PowerPC, AROS), each sticker shows its
  picture in a larger cell: the emoji stands in until the picture is
  ready, the pictures are fetched a few at a time and decoded one at a
  time when nothing is being typed, the cells in view first, and the
  files stay in the photo cache so a set opens fast the second time.
  Elsewhere each sticker shows its emoji, a grid that costs nothing to
  draw on any machine. The list of sets is kept in
  data/telegram-sticker-sets.txt with the hash Telegram gave for it,
  so an unchanged list costs one short answer, and a set is read only
  when its tab is shown; a sticker whose file reference has expired is
  sent again after its set is read once more. On the 68k a set longer
  than 60 stickers shows its first 60, elsewhere 120.
- Service lines for what layer 236 reports: the group's ownership
  handed to someone, or about to be; a bot invited; joining a group
  through its community; a suggested birthday. In every catalog.
- The admin log reads a member's title given or taken ("gave Ann the
  title "Chief""), and a colour picked from a gift, which ended the
  page before. In every catalog.

### Changed
- "Support development..." in the menu and /help in the text client
  give GitHub Sponsors beside Patreon and Ko-fi: the requester has a
  GitHub button, and every language says it.
- From 1.0 the version stands alone, with no "beta" before it: About
  shows "1.0" and the releases are tagged os3-1.0 and so on.
- An Archive larger than the chat list's share of it (32 chats, 16 on
  68k) goes on in the same view: "More archived chats..." reads the
  rest from Telegram and lists the archived chats under the ones shown,
  as rows like theirs, with the last message, its time and the unread
  count, as many as the view takes (about 95, 47 on 68k); a click opens
  one, which then joins the list. Past those, the same row lists the
  chats after them as before. They used to come as the results of a
  search, in place of the Archive, with their names alone. An Archive
  the list holds almost nothing of opens that way at once.
- Amigram speaks layer 236 of the Telegram API instead of 214. Every
  answer is read in both forms, so nothing changes for the person
  using it: messages, chat lists, drafts, polls, bot buttons, members
  and profiles read as before, and what is sent (messages, edits,
  replies, drafts, photos, polls and quizzes, forum topics, an admin's
  title, the name colour, contacts and translation) goes in the new
  form. What the new layer adds and Amigram does not show yet reads
  as before or as [Media]: a photo's live clip, a dice's game outcome,
  a poll answer with a picture, widgets and video streams. Members now
  read their own title, not only admins. A message read inside a forum
  topic on another device no longer clears the whole chat's badge.

### Fixed
- A chat found by the search box, or by Search Telegram, that is not in
  the folder (or community) on show left the header on the chat open
  before: the list now goes back to All chats and the chat opens.
- On a 68k, "Show when I type" was meant to start off and started on
  whenever its preference file had never been written: it now starts
  off there until it is switched on.
- The options of a start began with whatever the memory held: one
  added for the voice messages was never cleared, so on some systems
  any command could end in the voice player. All of them start at
  zero now, with a self-test that fills the memory first.
- Without a network, the QR login screen wrote "Could not reach
  Telegram" over step 3 of the instructions; it has its own line now.
- A message sent with an effect (the animation picked when sending)
  was read 8 bytes short, and the rest of its page went wrong with it.

## [0.9] - 2026-12-12

### Added
- A seventh package, ARM64-New (2026-12-13), for AROS on ARM built on
  2026-11-24 or later. That day AROS took tc_SpinLock out of struct
  Task, every struct Process field after it moved, and the ARM64
  package (built on the headers of September) stops with a Software
  Failure on such a system; a program built on the new headers would in
  turn write into the wrong fields on an older one. Same sources, built
  on the AROS headers of 2026-12-13; the ARM64 package stays for AROS
  built from 2026-08-22 to 2026-11-23. The update from inside Amigram
  keeps each program on its own package: the new one asks for the lane
  aros-arm64-new, chosen at build time from the layout of struct Task.
- An eighth package, AROS64-ABIv1 (2026-12-15), for AROS on x86_64 of
  the ABIv1 line, the current AROS sources: the nightlies and new
  distributions such as AROS.games. The AROS64 package is built for
  ABIv11, the base of AROS One x86_64, and the two lines differ in
  structures every program uses (struct Library and struct MsgPort have
  an SMP lock in ABIv1), so a program of one line does not run on the
  other. Same sources, built on the AROS headers of 2026-12-13, for an
  ABIv1 AROS built on 2026-11-24 or later. Its update lane is
  aros-x86_64-v1, chosen at build time from the AROS headers.
- Members... in the menu of a group's or channel's row: all of them,
  the admins, the removed (an admin's list) or those whose name holds a
  few letters, in the sidebar as the contacts stand there, each marked
  owner, admin, restricted or removed; a click opens a chat with one,
  Contact... and Block... work on them as on a contact, ESC goes back.
  Groups in common... in a person's row menu lists the groups and
  channels shared with them (messages.getCommonChats). A supergroup's
  list comes from channels.getParticipants, a basic group's from its
  full chat. The text client has /members [admins|removed|name] and
  /common. The first step of the 0.9 plan in ROADMAP.md.
- A member's rights, the second step: in a group or channel this
  account runs, a member's row of the members list has Remove...,
  Keep out for a time... (a day, a week, a month), Restrict... (what
  they may still send, switch by switch, for a day, a week or for
  ever), Let back in / Lift restrictions, Make admin... / Admin
  rights... (the rights this account holds, switch by switch; a
  group's admin gets a title) and Dismiss admin..., offered by this
  account's own role and rights (read once a group with
  channels.getParticipant). channels.editBanned and channels.editAdmin
  in supergroups and channels, messages.deleteChatUser and
  messages.editChatAdmin in basic groups. An admin's title is read
  again before their rights change, so it is kept.
- A group's name, description and picture, the third step: Edit
  group... (Edit channel...) in the row menu where this account may
  change them, as owner, as admin with the right to change the info, or
  as a member of a group that lets its members do it. The right is read
  from the chat object with the chat list and kept in the peers file
  ("info yes" or "info no" after the kind, which older versions skip);
  where the file does not say yet (written by an older version) the item
  is offered and a click asks Telegram first. Name and
  description come up in a box to change (the whole name, read from the
  peers file, not the row's shortened one; the description read with
  getFullChat); the picture is uploaded from a file chosen in the file
  requester, put back as the one before (the newest of the group's
  pictures that is not the current one, found with messages.search and
  the chat photos filter and set again with inputChatPhoto, so it comes
  back as it was), or taken away. After a change of picture the group's
  avatar is fetched again rather than kept from the cache. channels.editTitle and channels.editPhoto
  in supergroups and channels, messages.editChatTitle and
  messages.editChatPhoto in basic groups, messages.editChatAbout for
  both; the new name reaches the chat list from Telegram's answer. The
  68000 text client does not carry it.
- A group's settings, the fourth step: Settings... in Edit group /
  Edit channel reads the full chat (getFullChat or
  channels.getFullChannel, walked to the end of channelFull and
  chatFull) and the chat object, and lists the public link, how many
  of the members' permissions are allowed, slow mode, the reactions,
  auto-delete, and for a channel the discussion group and the
  signatures, with a button for each. The public link is checked with
  channels.checkUsername before channels.updateUsername; the
  permissions are the eight switches of Restrict... plus invite, pin,
  change the info and (in a forum) topics, sent with
  messages.editChatDefaultBannedRights and keeping the rights no switch
  shows; slow mode (channels.toggleSlowMode) and auto-delete
  (messages.setHistoryTTL) are a choice of the values Telegram takes;
  the reactions (messages.setChatAvailableReactions) are all, none, or
  some picked by switches; the discussion group comes from
  channels.getGroupsForDiscussion and is set with
  channels.setDiscussionGroup; the signatures with
  channels.toggleSignatures. The box of switches learned a mode where
  only one is on, for the discussion group. Basic groups get
  permissions, reactions and auto-delete (a public link would need
  them to become supergroups first). The 68000 text client does not
  carry it.
- Invite links and join requests, the fifth step: Invites... in Edit
  group / Edit channel lists this account's working links
  (messages.getExportedChatInvites with inputUserSelf), each with what
  sets it apart: permanent, how many came in of how many, until when,
  asks first, how many are asking. New... makes one
  (messages.exportChatInvite) that works always, a day, a week or a
  month, lets people straight in (for anyone, 1, 10 or 100 of them) or
  has them ask an admin first (Telegram takes no limit on those), and
  shows it as a QR code; Show... shows a link's QR code, the same
  encoder as the login screen's, with the link under it and Copy for
  the clipboard; Revoke... stops one
  (messages.editExportedChatInvite with revoked; a permanent link
  comes back new). Requests... reads who asks to come in
  (messages.getChatInviteImporters with requested) and lets them all
  in or turns them all away (messages.hideAllChatJoinRequests), or
  puts them in the sidebar as the members stand there, where a row's
  menu has Accept and Decline (messages.hideChatJoinRequest).
- Recent actions, the sixth step: Recent actions... in the row menu of
  a supergroup or channel this account runs (owner or admin, kept in
  the peers file as "admin yes" after the info word, which older
  versions skip) reads its admin log (channels.getAdminLog) fifteen
  actions at a time, newest first, one line each: when, who, and what
  they did, for all the 51 kinds of layer 214 (a new name, a message
  pinned, edited or deleted with its text, a member removed,
  restricted, let back in or made admin, slow mode, an invite link,
  a topic and so on). Older pages back, Filters... picks the kinds
  shown (channelAdminLogEventsFilter), Search... looks for words. An
  action of a kind this version cannot read ends the page with a line
  that says so, and the next page starts past it. The 68000 text
  client does not carry it.
- New groups and channels, the seventh step: New group... and New
  channel... in the Chats menu ask for a name (and a channel for a
  description), make it with channels.createChannel (a group is made a
  supergroup, so public links, recent actions and the rest work at
  once), open it from the chats the answer names, and put the address
  book in the left column, where each contact's menu starts with "Add
  to <name>" (channels.inviteToChannel) until ESC. Add members... in a
  group's or channel's row menu, where this account is an admin or may
  change it, does the same later (messages.addChatUser in a basic
  group). Someone whose privacy lets only some people add them is told
  apart (the missing invitees closing messages.invitedUsers) with the
  advice to send a link instead. The 68000 text client does not carry
  it.
- Privacy, the eighth step: Privacy... in the Amigram menu reads the
  eleven keys (phone number, who finds the number, last seen, profile
  photo, bio, birthday, forwards, calls, peer-to-peer calls,
  invitations, voice messages) with account.getPrivacy and shows each
  one's base and exceptions the way the apps do ("Nobody (+8)"), with
  account.getAccountTTL under them. Change... sets a key's base with
  account.setPrivacy, keeping its exceptions (the rules written people
  first, then the base, as the apps do; premium and bot rules kept),
  then shows who is always or never let in, by name, with Allow... and
  Never allow... (the address book in the left column, each contact's
  menu starting with "Allow: <key>" or "Never: <key>") and Remove
  exceptions. A key with more exceptions than one request reads is not
  rewritten. The same list sets after how long an unused account is
  deleted. Blocked... lists contacts.getBlocked with Unblock... for the
  first sixteen; Websites... lists account.getWebAuthorizations with
  Log out... and Log out all. The 68000 text client does not carry it.
- Security, the ninth step: Security... in the Amigram menu shows the
  two-step password as account.getPassword has it (on or off, the
  hint, a recovery email set or waiting for its code, a reset asked
  for) and the passcode. Password... sets one, changes it, sets only a
  recovery email or takes it away with account.updatePasswordSettings:
  the current password proved with SRP against a fresh challenge after
  the slow derivation, the new one sent as v = g^x with the server's
  salt1 lengthened by 32 random bytes, passwords and hint as UTF-8; an
  EMAIL_UNCONFIRMED answer asks at once for the mailed code
  (account.confirmPasswordEmail). Passcode... sets the passcode Amigram
  asks for at start, in a box that shows stars: the chats are not read
  in, nor the connection made, until it is typed, and giving up closes
  the window. data/telegram-passcode.txt keeps a salt and a slow
  SHA-256 hash, never the passcode; it locks the window and encrypts
  nothing. The 68000 text client does not carry it.
- Profile, the tenth step: My profile... shows the username, the
  birthday and the personal channel beside the names and the bio,
  read from the same users.getFullUser (the walk through userFull
  stops before a wallpaper, stories or the business fields, and then
  says "not read"). Change... picks what to change: the names and bio
  as before, the username (account.updateUsername), the birthday
  (account.updateBirthday, the year optional), the personal channel
  among the channels of the list (account.updatePersonalChannel) or the
  colour of the name (account.updateColor). Picture... reads a picture
  of any format the datatypes know, asks which part to keep when it is
  not square, makes it 640 pixels a side at most (512 on a 68k) and
  sends it with photos.uploadProfilePhoto as a JPEG that Amigram writes
  itself: a baseline encoder with an integer DCT, checked against the
  decoder and against Pillow. The 68000 text client does not carry it.
- Skins, the first part of the eleventh step: Settings has a Look
  group whose Skin line steps through Dark (the colours Amigram always
  had), Light, Workbench, MagicWB, Screen colours (each part of the
  window on one of the screen's own pens) and the .skin files of the
  Skins drawer: a colour a line ("accent = 2a6eb4") for the sixteen
  parts of the window, the six avatar tints and the six name colours,
  over a built-in one named by "base =". The packages carry a
  commented Example.skin and Amber.skin. The Font line picks the font
  of the lists and messages with the system's font requester, or the
  screen's font again. Both are kept in data/ and the window opens
  again to take them. The 68000 text client does not carry them.
- Chat background, the rest of the eleventh step: Settings > Chat
  background... puts a picture of any format the datatypes read
  behind the messages. One of 256 pixels a side or less is repeated;
  a larger one covers the messages' area, cut to it. It is drawn once
  into a bitmap of the screen's own kind (RGB rows on a truecolour
  screen, the photos' dithered pens on a palette one) and copied with
  a blit at each repaint; without the memory for it the window keeps
  its plain colour. The pictures read through the datatypes for this
  and for one's own profile picture may now be 4096 pixels a side
  (2048 on a 68k), as a camera makes them; the stickers keep 1024.
- Keys, part of the twelfth step: Ctrl+Tab opens the next chat of the
  list and Ctrl+Shift+Tab the one before. Ctrl+S puts the text being
  written aside and brings it back, in the same chat or another one
  (the two are swapped; one text is kept until quitting).
- Media and pinned messages, part of the twelfth step: Edit > Media of
  the chat... lists the open chat's photos, videos, files, links,
  voice messages, music or GIFs, and Edit > Pinned messages its pinned
  messages, newest first, in the left column as the hits of a search
  (messages.search with the filter of that kind): a click shows the
  chat around one, "More results..." the older ones, ESC the chats.
  A choice among several now says Choose, not Save.
- Calls, part of the twelfth step: Chats > Calls lists the account's
  calls, newest first (messages.search over no chat with the calls
  filter): who, which call ("Missed call", "Incoming call (0:02)") and
  when; a click opens the chat there, ESC brings the chats back.
- Dice and contacts, part of the twelfth step: the paperclip has
  Dice... (dice, darts, basketball, football, bowling or slot machine,
  thrown by Telegram so everyone sees the same) and Contact... (a name
  and a number, sent as a contact card). A throw or a contact that
  comes now reads "[Dice: 4]" and "[Contact: name, number]" instead of
  "[Media]".
- A calendar for Go to date, part of the twelfth step: Edit > Go to
  date... shows the month, Monday first, with today marked; the
  arrows (or "<" and ">") change the month, the cursor keys the day,
  a click or Return goes there: the chat from that day on, as a date
  typed in Find in chat does.
- Pictures stand upright, part of the twelfth step: a camera's JPEG
  read from disk (a profile picture, a chat background) is turned as
  its EXIF orientation says it was held, which the datatypes do not
  do; one a datatype has already turned is left as it comes.
- A picture pasted, part of the twelfth step: when the clipboard
  holds a picture (MultiView's Copy, a paint program's), Paste in a
  chat opens the send-photo window with it, caption and all; the
  datatypes read it and it goes as a JPEG.
- Saved Messages by origin, part of the twelfth step: Edit > Saved by
  origin..., in Saved Messages, lists the chats its messages came from
  (the sixteen newest, as Telegram keeps them); one chosen, its saved
  messages are the rows, a click shows each in place, Esc ends it.
- A bot's menu button, part of the twelfth step: in a bot's chat a
  "/" stands after the paperclip; a click lists the commands the bot
  gives (from its full user), and the one picked is sent to it at once,
  while the composer keeps what was being written.
- A chat caught up after a gap, part of the twelfth step: when more new
  messages came than the regular look asks for (a busy chat, a link that
  was down), they are no longer shown under the old ones with a hole in
  between: the hole is filled in order, a page at a time. An open
  channel or supergroup whose link was down asks Telegram what it did
  meanwhile (getChannelDifference), so edits and deletions lost with the
  link still arrive; when too much was missed its newest page is read
  again, at once if the chat is at the bottom, with the down arrow if
  older messages are being read.
- A share button on channel posts, part of the twelfth step: beside the
  foot of a channel's post, where there is room, a small arrow picks the
  chat to forward the post to, as Forward to... does.
- Menu keys of one's own, part of the twelfth step: Settings > Menu keys...
  picks a menu, one of its items and the Amiga key it gets, or none, or
  the one it came with again (*). An item that had that key gives it up.
  The keys stay in data/telegram-keys.txt; the window opens again with
  them.
- Restart after an update, part of the twelfth step: once an update is
  installed, by Update or by itself, the question is Restart|Later.
  Restart starts the new Amigram (through data/telegram-restart.txt:
  the stack, the drawer, the program), which waits until this one has
  closed and written its files before it reads anything; a public port
  of this one's tells it. After 30 seconds it asks whether to wait on.
  Amigram never restarts on its own.
- Who reacted... in the menu of a message with reactions, where
  Telegram names who left them (a person's chat, a group; a channel's
  reactions are counts alone): a requester lists them, a line a
  reaction, its emoji then the names, and how many Telegram holds when
  it sent only the latest hundred (messages.getMessageReactionsList).

### Changed
- The ten translations besides Italian (Danish, Dutch, Finnish,
  French, German, Norwegian, Polish, Portuguese, Spanish, Swedish)
  carry all the texts that are new in 0.9, so the windows of this
  release no longer fall back to English there.
- About shows the author's logo, a cup of coffee with a circuit on it,
  beside the text in a box of its own that follows the window's colours:
  the logo drawn in the text colour on the dark background, in nine
  shades on a truecolour screen and the window's own two or three,
  dithered, on a paletted one, half as tall where the pixels are twice
  as tall as wide (640x256). Return and Esc close it; Update, when a
  newer version can be installed, is a button and never a key. Where the
  box does not fit the screen the system's requester shows the text as
  before. The logo is 3 KB in the program (assets/logo, made into
  include/tg_logo_data.h by scripts/make-logo.py); the 68000 text client
  does not carry it.

### Fixed
- The AmigaOS 3.x (68020+) build starts again on an A1200 with 8 MB of
  fast RAM. It asked for 3.4 MB to load, a single 2 MB block among
  them, and then a 1 MB stack, which such a machine no longer had in
  one piece beside the binary ("not enough memory"). Now the statics
  are split into one block per source file, the buffers needed only
  now and then (an upload's parts, a download's write buffer, a photo's
  head, AfA OS's text template, the crypto bench) are taken while in
  use, and the stack is 512 KB, icons included: filled with a pattern
  on a stock A1200, the GUI had used 24 KB of it at its deepest and a
  key exchange 15 KB. The binary now asks for 3.2 MB. The other lanes
  are unchanged. The readmes and manuals now say what the 68k really
  needs: 8 MB of fast RAM for the 68020+ package (4 MB is not enough
  for the window), at least 4 MB for the plain-68000 one (not 2).
- Changing a group's name or description, or the profile's names and
  bio, no longer loses the emoji and the letters the window could not
  show. The field is filled with what an Amiga screen can draw, an emoji
  as its smiley (":D") and a word of another alphabet as "?", and that
  went back to Telegram in place of the real text: a group's name kept
  ":D" for good after " (prova)" was added and taken away. Now only the
  part that was typed is sent new; what was left as it was stays as
  Telegram had it, emoji and all.
- A window on its own screen keeps the Workbench's colours in its frame
  and the screen's bar. The screen copied from the Workbench took its
  pen numbers but not its colours, so on a dressed-up Workbench
  (AmiKit) the bar came up purple and the frames yellow from the
  system's default table, and the pens the Workbench holds stood free
  for an avatar or an emoji to take. The screen now gets the whole
  palette of the Workbench before it shows, and holds the pens the
  Workbench uses, leaving at least 64 for the window's own colours.
- Texts added in a new version no longer stay English beside an older
  translation. locale.library takes any amigram.catalog, so a copy left
  in LOCALE:Catalogs by an older install, or the old catalog it still
  held in memory after an update without a reboot, stood before the new
  one in the program's drawer: an Italian 0.8 window read "Folder: All
  chats". A catalog older than the program now gives way to the one in
  Catalogs/ beside it when that one is newer and in the same language.
- A file being sent no longer freezes the window when the connection
  drops halfway (OS4 report, seen again in the VM by cutting its link).
  Three waits kept the window deaf for minutes, the percentage standing
  still: send() of a whole part after the socket only had room for some
  of it (now non-blocking for that one call, on every lane; the rest
  goes after the next wait), the reconnect after a failed part, which
  ran with no timeout and waited about 80 s for the stack to give up
  (a transfer step now runs with the 30 s its waits already used, so
  the connect is bounded too), and a look at the chat between two tries
  that waited 50 s on the same dead link (skipped while the transfer is
  trying again). The status line says "Connection lost: retrying (ESC
  cancels)" from the first failure, and ESC now ends any of those waits
  within two seconds and cancels the transfer, as the close gadget
  already did.
- With no connection the window no longer stops answering for close to
  a minute at a time while nothing is being sent (seen on a Sam460 with
  its gateway cut). The look for new messages waited 20 s for a reply
  and then as long again reconnecting, the online status asked Telegram
  for 10 s at every change of the active window, and an icon dropped
  meanwhile waited its turn, so a drag looked ignored. Now a key, a
  click, a menu or an icon dropped on the window ends such a wait once
  nothing has come from the network for 5 s (a slow link that answers
  is not cut short), and after a look that lost the link only the next
  looks, spaced out as before, try it again: the online status, read
  marks, mutes, the pinned bar, "is typing" and the update notice wait
  until one finds it.
- A contact's or group's picture changed on another device now shows in
  Amigram too. An avatar downloaded once was kept forever, and only
  emptying avatars/ by hand brought the new one. Each avatar now keeps
  beside it, in avatars/tgav<id>.pid, the photo id it was made from;
  when the chat list or an answer brings a different id for that peer,
  the old files go and the new picture is fetched, with the same one
  try per session as any avatar. Avatars kept by an older version have
  no id yet and are fetched once more as their row or chat comes up.

## [0.8] - 2026-12-08

### Added
- A translation fetched from inside Amigram: "Language..." in the
  Settings fetches, from the update channel (@amigram1), the catalog of
  this version for the language chosen in the Locale preferences (the
  first of them the channel has), checks it against the manifest signed
  by the author, as for an update, and puts it in Catalogs/<language>/;
  it shows from the next start. The line shows the language in use. The
  text client has /language. The Locale preferences asking for English
  only, or no translation into them in the channel, are said as such.
- Letters outside Latin-1: Amigram now keeps its text in the character
  set of the screen's font instead of always Latin-1, so Polish, Czech,
  Turkish, Greek and Cyrillic show with their own letters where the
  font has them, and typing them with the system's keymap sends the
  right letters (before, a Polish keyboard sent "³" for "ł"). The set
  is the system's (the Locale's on OS4 and MorphOS, ENV:CHARSET on
  AROS), else the catalog's, else Latin-1; "Character set" in the
  Settings chooses another from the next start: ISO-8859-1, -2, -15,
  -9, -7, -5, Amiga-1251, windows-1251, KOI8-R and AmigaPL (the Polish
  fonts of OS 3.1 and 3.9). It is kept in data/telegram-charset.txt,
  which the text client reads too. A catalog in another set is
  converted as it is read, and a letter the set lacks still loses its
  accent or is spelled in Latin letters. One set at a time: with a
  Polish font a Russian message still reads in Latin letters.
- A Polish translation (polski, ISO-8859-2, as the system's own Polish
  catalogs), made with an LLM like the other nine; a reading by Polish
  speakers is welcome. scripts/catalog.py writes and reads catalogs in
  the set their "## codeset" line names.
- Chat folders: the folders made on Telegram (on the phone or another
  client) are read when Amigram starts, on Reload chat list and when
  they change elsewhere. With folders, a thin band over the list reads
  "Folder: All chats" or the folder's name; a click on it lists them
  (up to twelve), and Next folder (Amiga+.) and Previous folder
  (Amiga+,) in the Chats menu go through all of them. A folder shows
  the chats it names and the kinds it takes (contacts, other people,
  groups, channels, bots), less the muted, read or archived ones when
  it says so, its pinned chats first in its order. The choice is kept
  in data/telegram-folder.txt for the next start. The text client has
  /folders and /folder n, which filters /list. Only the chats the list
  already holds show: a chat the folder names but the list lacks comes
  with Reload chat list or a search. Folders are not made or changed
  here, and a row is not dragged inside a folder.
- Stickers, GIFs and a place to send. Under the paperclip, Sticker...
  lists the account's favourite and recent stickers (twelve at most,
  each as its emoji) and GIF... its saved GIFs (eleven at most, with
  their length and size), read from Telegram when the menu opens; the
  one picked goes to the open chat, in reply or into a topic like any
  message. GIF... ends with From a file..., and any file whose name
  ends in .gif now goes as a GIF instead of a plain file. Location...
  asks for a place as latitude, longitude in degrees (45.4642, 9.19;
  south and west below zero) and sends it as a point on Telegram's map.
  A sticker or a GIF someone sent has Send this sticker / Send this GIF
  in its menu: the same one goes again from this account, without
  "Forwarded from". A place received now reads "[Location 45.46420,
  9.19000]". The text client has /sticker [n], /gif [n] and /location
  lat, long. There is no sticker panel yet: the sets themselves come
  later. Telegram sends the saved GIFs all in one reply, 87 KB packed
  for two hundred of them on a real account: on PowerPC and AROS the
  reply buffers grow to 136 KB for it (only what receives; what sends
  stays at 72 KB) and a list longer than the unpacking buffer gives its
  first part, which is all the menu shows. On the 68k, where it does
  not fit, GIF... says "The list is too big for this machine" and still
  has From a file....

### Changed
- The WEBP datatype that Amigram offers to install for sticker
  pictures is now 45.4, fetched from the update channel as before.
- On the 68k the program is 76 KB larger than 0.7. On an A1200 with
  8 MB of fast RAM it runs with little to spare: start it soon after
  the machine starts, before other programs that use the network,
  whose leftovers can split the memory so that it no longer loads
  ("not enough memory available"); a reset makes room again. The
  package notes say so too.
- An update fetches only the translations of the languages chosen in the
  Locale preferences, not every catalog the manifest names: with a dozen
  languages that is a megabyte a 68k user would download for nothing. A
  catalog is taken only if the language it names is the one its line in
  the manifest says. scripts/update-manifest.sh names each catalog line
  after the language without accents (locale/francais.ct for
  "français") and refuses a manifest longer than the 0.7 clients
  read (32 programs and catalogs, about 3.5 KB before the signature).

### Fixed
- A chat that is not in the list now joins it when a message comes from
  it: someone writing for the first time, or a group one was added to.
  Before, the message was not shown anywhere and the chat had to be
  found with Search. Amigram reads the top of Telegram's chat list, puts
  that chat at the top of its own, alone, and tells its message with
  the count, pop-up and chime of any other. A hidden chat or one in the
  Archive stays where it is.

## [0.7] - 2026-11-29

### Added
- Update from inside Amigram. When the update notice finds a newer
  version, a requester offers to install it, and About offers it too
  for as long as it holds. Update fetches that version's manifest from
  the update channel (@amigram1), checks that it is signed with the
  author's key, whose public half is built into Amigram, then fetches
  this system's program, checks its size and SHA-256 against the
  manifest and puts it in place of the running one, which is kept as
  Amigram.old; Amigram is then started again. A channel taken over by
  someone else cannot hand out a program, a manifest of an older
  version is refused, and if the new program cannot be written the old
  one is put back. Nothing is installed unless Update is chosen. The
  text client, the 68000 one included, has the same: /update says
  whether a newer version is out, /update yes installs it. The
  translations come with the program: the manifest names each
  language's catalog too, with its size and SHA-256, and the update
  puts it in Catalogs/<language>/ (the 68000 package gets its smaller
  one); a catalog that does not come leaves the one that is there. The
  first update this way is from this release to the next one.
- Amigram in Italian. Amigram speaks the language chosen in the Locale
  preferences through the system's locale.library, the window and the
  text client alike, the plain-68000 package included: menus, context
  menus, the Settings panel with its values, every status line, the
  requesters (About, Help, Log out, Update, deleting, leaving, pinning,
  muting, the WEBP datatype), the poll and photo dialogs, the login and
  QR screens, the composer, dates and the title's count of new messages;
  in the text client the login, the chat list, /help and what every
  command answers. What the session says is translated too: the media
  labels ([Photo], [Voice 0:07], [File: ...]), polls, the service lines
  of a group ("Anna added Marco", "You pinned a message"), Saved
  Messages, who is typing, where Telegram sent the login code and why a
  login, a photo or an update did not go through. English, built into
  the program, stands wherever a catalog has no text. The Italian
  catalog ships in Catalogs/italiano/ next to the program; the 68000
  package carries a smaller one, with only what the text client says. Where
  locale.library looks for catalogs only in LOCALE:Catalogs (AmigaOS
  3.2), Amigram reads the one next to it by itself.
  The texts are in locale/amigram.cd, a translation is one text file in
  locale/, and scripts/catalog.py turns it into a catalog (no FlexCat or
  CatComp needed), refusing a translation that changes a text's
  conversions, its number of buttons, the spaces at its ends, or would
  not fit the status line; docs/TRANSLATING.md says how. Texts printed
  with a number or a name go through a bounded formatter of ours. Still
  in English, on purpose: the names of the text client's commands, the
  technical lines meant for a bug report and the debug log.
- A chat read on another device loses its badge here at once. The count
  beside a chat used to wait for the chat to be opened, or for the next
  start: reading it on the phone left the number in the list and in the
  window's title. Telegram says how many messages are still unread
  (`updateReadHistoryInbox`, `updateReadChannelInbox`) and the row, the
  title, the Archive's line and the saved list take that count. The chat
  open in the window keeps its own.
- The chat list shows each chat's last message under its name, as the
  official clients do: who wrote it in a group, "You:" before one's own,
  a photo or a file by its label, a service line as it reads, and the
  time on the right (the date, when it is not of today). The lines come
  from what the program receives anyway (the answer about each chat that
  the list already asks in the background, the pinned chats' answer, the
  messages that arrive while the window is open, what is sent from here
  and the chat that is opened), so it costs no request; an edit changes
  the line and a deletion takes it away, and what Telegram states as a
  chat's newest message stands also against a newer one still held here
  (one deleted elsewhere without the news of it coming). They are kept in
  data/telegram-last.txt between runs, so the list does not start bare,
  and a log out removes them. A draft still goes first. "Previews in the
  chat list", in the Settings, switches them off: nothing is kept then.
- A forwarded message says where it comes from: "Forwarded from Anna"
  on a line of its own, in italics, before its text (the text client
  writes it in brackets before the text). The name is the one of the
  user or channel the forward names, or the name alone that someone who
  keeps the account out of forwards lets through; the parts of a
  forwarded album say it once. A reply to such a message quotes its
  text, not that line.
- An edited message says "edited" beside its time, in the window and in
  the text client, also when the edit comes while the chat is open. An
  edit Telegram marks as not to be shown (a keyboard that changed, a
  reaction) leaves no mark.
- A channel's post shows how many saw it, an eye and the count (1.2K,
  45K, 1.2M) before the time.
- A private chat says under the person's name when they were last
  here: "online", "last seen at 14:05", "last seen on 26/11", or what
  Telegram says of someone who keeps the time private ("last seen
  recently", "within a week", "within a month", "a long time ago"); a
  bot is a bot. It comes with the chat's own page, so opening a chat
  costs no request, and follows the updates Telegram sends while the
  chat is open; "is typing..." still takes the line while it lasts.
- The others see "is typing..." while a message is being written here,
  as with every client: `messages.setTyping`, said again every few
  seconds for as long as the text in the composer keeps changing, never
  in Saved Messages. "Show others when I type", in the Settings, turns
  it off; it starts off on a 68k, where each of those small requests
  holds the keyboard for a moment.
- A message can be sent without a sound for the others (`silent`):
  Alt+ENTER in the composer, or Shift held while Send is clicked; the
  status line says "Sent without sound". The text client has
  `/silent text`.
- Who read...: in the menu of one's own message in a group. Telegram
  tells who read it and when (`messages.getMessageReadParticipants`),
  in small groups and for a week; the names are the group's members',
  and a reader the client cannot name is counted in a last line. Where
  Telegram does not tell (a big group, an old message) the status line
  says why.
- Block and unblock a person (`contacts.block`, `contacts.unblock`):
  "Block..." in the menu of a private chat's row, after a requester that
  says what it means. Telegram is asked first whether the person is
  blocked already (the block may have been made on another device), and
  the menu then reads "Unblock"; a block or an unblock made elsewhere
  while Amigram runs is heard of too. The text client has `/block` and
  `/unblock` for the open chat.
- A bot's buttons. The buttons a bot puts under a message, and the
  ones it offers in place of typing, are listed under the message's
  text, a row a line: `[Yes] [No]`. "Buttons..." in the message's menu
  reads them from Telegram as they are now and puts them in the menu's
  place; a click presses one. A callback goes to the bot
  (`messages.getBotCallbackAnswer`) and its answer is shown, on the
  status line or in a requester when the bot wants it read; a link is
  opened after a question that shows where it leads; a text to copy
  goes to the clipboard; a button of the bot's own keyboard sends its
  text. The kinds that need Telegram's own app (web apps, payments,
  games, sharing a phone number or a place) say so. The text client
  has `/press`: alone it lists the buttons of the last message that has
  some, `/press 2` presses the second. A message with buttons now also
  shows its views and keeps its place in an album, which the keyboard
  used to hide. A chat with a bot that holds no message yet says "Press
  Enter to start the bot": ENTER, or a click on Send, sends it `/start`,
  and the header says "bot" there too.
- Translate: in the menu of someone else's message, Telegram puts its
  text in the language Amigram speaks (`messages.translateText`) and a
  requester shows it. The text client has `/translate` for the last
  message received. A translation of Amigram names the language Telegram
  is to translate into (a two-letter code in the catalog).
- Updates that install by themselves: "Install updates by themselves" in
  the settings, off until switched on and greyed while "Check for
  updates" is off. When the day's look finds a newer version, it is
  fetched from the channel, its manifest's signature and its own size
  and SHA-256 checked, and put in place with the old one kept as
  Amigram.old, without the "Update now?" question; then the same
  "Quit|Later" to start the new one. Kept in data/telegram-update.txt
  ("auto 1"). About's Update and the text client's /update yes are as
  before.
- An ARexx script for new messages: "Script for new messages..." in the
  settings picks one, and the news a pop-up would tell (not a muted
  chat's) hands it to ARexx at its REXX port as a function, with the
  chat's name as its argument and AMIGRAM as its host. A new command,
  NEWS, answers with that news: the chat's name, a TAB and the text. The
  script's message comes back to the AMIGRAM port and is freed there; at
  the end the program waits a few seconds for scripts still running, and
  leaves its port behind, deaf, rather than let one answer into freed
  memory.
- A reply that quotes part of a message: Reply on a message with part of
  its text selected sends that part as the reply's quote (quote_text of
  inputReplyToMessage), and the reply bar shows it. When Telegram does
  not find it in the message as it has it (a sign the window shows in
  another way, say), the reply goes again without the quote and the
  status line says so.
- A person in the contacts: "Contact..." in a person's row menu asks
  Telegram whether they are one (users.getFullUser, the user's contact
  flag); one who is not is put in under the names Telegram has for them
  or typed ones (contacts.addContact), with a question about seeing this
  account's phone number, and one who is can be renamed there or taken
  out (contacts.deleteContacts). The text client, the 68000 one
  included, has /addcontact and /delcontact.
- One's own profile: "My profile..." in the Amigram menu shows the name
  and the bio as Telegram has them (users.getFullUser with
  inputUserSelf) and changes either (account.updateProfile): Name...
  asks the first and the last name, Bio... the bio, 70 letters at most,
  which the status line says when Telegram finds it too long. The text
  client, the 68000 one included, has /profile, /profile name and
  /profile bio.
- Two more ARexx commands: CHATS answers with the chat list, a line a
  chat with its name, a TAB and its unread count; LAST with the open
  chat's newest message, its sender, a TAB and the text on one line.
- A forgotten cloud password at login. On the password screen TAB asks
  Telegram to mail a code to the account's recovery email
  (`auth.requestPasswordRecovery`) and says where it went; the field
  then takes that code, and with it (`auth.recoverPassword`) the login
  is done and Telegram removes the cloud password, which a requester
  says. TAB goes back to the password. The text client has the same
  with /recover at its password prompt. Without a recovery email it
  says that only Telegram's apps can reset the password, after a week.
- Contacts: Chats > Contacts... puts the address book
  (`contacts.getContacts`) in the sidebar, by name, where a search's
  results stand: a click opens the chat with that person, ESC goes back.
  A big address book keeps its first names (128, 64 on a 68k machine)
  and says how many there are; Find in all chats finds the rest. The
  text client, the 68000 one included, has `/contacts`, a numbered list
  to pick from as `/add` has.
- Scheduled messages (`schedule_date`). "Send later..." under the
  paperclip asks when the composer's text goes (21:30, 28/11 21:30 or
  28/11/2026 21:30, up to a year ahead) and Telegram keeps it until
  then. "Scheduled..." lists the chat's waiting messages
  (`messages.getScheduledHistory`), soonest first; one picked is sent
  at once (`messages.sendScheduledMessages`) or deleted
  (`messages.deleteScheduledMessages`). The text client, the 68000 one
  included, has `/later 21:30 text`, `/later`, `/later send n` and
  `/later delete n`.
- A link to a public chat on Telegram (`t.me/name`, `t.me/name/123`)
  clicked in a message opens that chat in Amigram, at the message the
  link names, instead of going to the browser. Invitations, sticker
  sets and the other kinds of `t.me` link still go to the browser. A
  bot's link button does the same, and reads the form Telegram's own
  apps use too (`tg://resolve?domain=name&post=123`); any other `tg:`
  link, which only Telegram's apps open, says so on the status line
  instead of going to a browser that would not know it.
- Devices: "Devices..." in the Amigram menu lists where the account is
  logged in (`account.getAuthorizations`): the program, the machine,
  its system, the place and when it was last used, this one marked. The
  requester offers to end every other session
  (`auth.resetAuthorizations`), and asks once more before it does. The
  text client has `/devices`, and `/devices end yes`. The network
  address Telegram gives for each device is neither kept nor shown.
- Comments on a channel's post. A post that takes comments says how
  many it has in its time row, after the views, and "Comments..." in
  its menu opens them in the transcript: the discussion group they are
  written in is found (`messages.getDiscussionMessage`), kept among the
  chats Amigram knows without a row in the list, and read as the thread
  that answers the post (`messages.getReplies`), the way a forum's topic
  is read. What is written there is a comment on the post; ESC goes
  back to the channel, at the post.
- Go to a date: a date typed in Find in chat (12/11/2026, 12.11.26 or
  2026-11-12) shows the chat from that day on, the first message of the
  day with what stands around it. The day is the one of the clock the
  times are shown in.
- Start iconified: with the tooltype `ICONIFY` on the icon Amigram is
  started from (or `--iconify` after `--gui-live` in a Shell), the
  window gives way to the AppIcon on Workbench as soon as it has
  connected, and the notifications work from there. A login, or a
  connection that fails, keeps the window.

### Changed
- The WEBP datatype offered for stickers is now webp.datatype 45.3,
  posted in @amigram1 next to 45.1: the same decoder, a new
  installation (icons and Installer). Its four files are pinned by
  size and SHA-256 as before.
- The text client says "Auto-read every 1 second" and "1 hidden message
  back" where it used to add "(s)" or an "s" to a word: a plural is a
  text of its own now, as a translation needs it.

### Fixed
- The names in the lists of results (the Archive's "More archived
  chats...", the address book, a search) were converted for the window
  by a function of their own that stopped at the first character it
  could not show: a channel whose name began with such an emoji had
  no name at all, a "?" row (seen on a Vampire). They are converted as
  the chat list's names are now, that character left out (with the
  space it leaves at the head) and a known emoji kept, and a row's
  initial is its first letter, past an emoji.
- The Archive on a full chat list (64 chats on a 68k), seen on a Vampire:
  a chat opened from "More archived chats...", the address book or a
  search was left out of the list, so it never opened and the window
  went on showing the chat open before; it now takes the place of a
  hidden chat, else of the last one of the main list that is not
  pinned, archived or open, as a pinned chat does. When the list holds
  few archived chats (fewer than eight of those the Archive has), the
  Archive opens straight on all of them, as "More archived chats..."
  lists them, instead of showing one. And a chat whose name has only
  letters the Amiga cannot show, which read as question marks, shows
  its @username there when it has one.
- The lists of results (the Archive's whole list, the address book, a
  search) drew initials only, though the pictures of most of those chats
  came with the list: a result's row now carries its peer for the
  picture, and shows it as a chat's row does. The address book had no
  pictures even so (seen on a Vampire): its reading left each person's
  thumb behind, and on a 68k the thumbs kept in memory (128) were pushed
  out by the hundreds of people read before the rows on screen; the
  thumb now stays with the row, and goes back in the store when the list
  is shown. Opening the Archive
  straight on all of it no longer paints the few archived chats the list
  holds while the whole is read: they flashed by for a second, with
  their pictures, before the long list took their place (seen on a
  Vampire).
- The chat list drawn at start, before the connection, came without the
  newest message under each name and with the pinned chats in their
  place by date; a moment later, the session open, the lines appeared
  and the pinned chats went to the top, so the list seemed to change
  order (seen on a Vampire). It now shows the lines the last run kept
  and the pinned chats on top, as the last run read them; they are kept
  in data/telegram-pins.txt (taken away at log out) until Telegram is
  asked again.
- The way back from the Archive, when it opens straight on its whole list
  (a full chat list on a 68k): that list is drawn as the results of a
  search, which had no "Back to chats" band, and ESC led to the few
  archived chats the list holds, never seen, so it took a second ESC or
  the band there (seen on a Vampire). The band now stays over the whole
  list, and ESC there goes back to the chats at once.
- The avatars of the chat list came back as initials after the address
  book or the Archive had been open (seen on a Vampire): the thumbs kept
  in memory, 128 on a 68k, were pushed out one by one by the hundred and
  more people those lists bring. The main list's chats now keep theirs,
  up to half the store.
- The address book and the Archive, after a test on a Vampire: Contacts...
  opened from the Archive left the Archive on, so a contact clicked
  there opened a chat of the main list while the Archive stayed in view;
  it now leaves the Archive first. A person with no name and no
  username, an account deleted, reads "Deleted account" in the list and
  in the address book instead of an empty row with a "?". A right click
  on a row of the address book gives it a menu of its own: Open chat,
  Contact... and Block... (the window now claims the right button over
  those rows too, or the system's menu bar opened instead). Over the
  Archive the band at the top reads
  "Back to chats" and a click on it goes back, as ESC does.
- The hints in the chat list's search field ("Type a name...", "Find
  in this chat...", the Archive's) are drawn at their own length, with
  ".." where the field has no room: they used the English texts'
  lengths, which cut the Italian ones ("Scrivi un nome, ENTE"). The
  search's hint says no more than "Type a name...": that ENTER goes
  with it was plain to see.
- In the text client a command typed at the first "Chat number:" prompt
  (/logout yes, /add, /help) was taken as a chat to open. It runs as a
  command now, with no chat open; a number, a name or /saved still
  opens the chat.
- A long topic title could run past the room of the window's subtitle
  line (60 letters written where 47 fit). The line is cut where it ends.
- The reader of a user knew the status "last seen recently" (and
  "within a week", "within a month") only in the form older layers
  sent, without the flags word the current layer puts after it, and did
  not step over a bot's bot_info_version: reading a reply's users one
  after the other stopped at the first such user. Both are read as the
  layer 214 schema has them.
- A jump to one message (a search hit, the pinned message, the target
  of a reply, a link to a post, a day) in a chat of heavy posts could
  show another post, or an empty chat. A page of messages that does not
  fit the unpack buffer (64 KB on the 68k build, 32 KB on the 68000
  one) is asked again shorter, and the shorter page kept the offset of
  the first: six messages asked ten places above the one wanted ended
  four places above it. The offset now follows the page asked. Seen on
  a real 68k machine in a channel of posts with videos.
- After such a jump the message stays in the middle of the view while
  pictures arrive in the posts under it; each picture used to push it
  up, and a channel of posts with pictures showed the next post. It
  lets go as soon as the chat is scrolled.
- The line a reply shows when its target is not loaded, "Reply to an
  earlier message", was not in the catalog and stayed English in the
  Italian window.

## [0.6] - 2026-11-23

### Added
- Logging in with a QR code, the way Telegram Desktop does. The window
  starts on a code; Telegram on a phone that is signed in scans it
  (Settings > Devices > Link Desktop Device) and the login goes through
  by itself, with no login code to wait for. Telegram had begun to hold
  those codes back from this client for some accounts, on every system,
  so a new user could be left unable to sign in. A cloud password is
  asked for afterwards, an account that lives on another datacenter is
  followed there, and the code is renewed every thirty seconds. P turns
  to the phone number and the code, as before. The text client starts
  on the QR code too: a console of a 256-line Workbench cannot hold one,
  so the code goes in a small window of its own on the Workbench screen,
  which never takes the keyboard, and P with Return turns to the number
  there; Ctrl+C there closes that window before the program ends. The
  QR encoder is our own, written from the standard, and
  every code it makes was read back by the Mac's own QR reader. On a
  screen whose pixels are taller than wide (a PAL or NTSC hires screen
  without interlace, such as 640x256) the code is drawn with lower
  modules, from the display database's own figures, so that it shows
  square on the monitor, and bigger than before; graphics card screens,
  whose pixels are square, keep square modules.
- Log out, in the Amigram menu. After a requester it ends the session
  at Telegram, removes what Amigram keeps of the account on this
  computer (telegram-auth.bin and the other keys, the chat list and its
  archive, hidden chats and messages, chat notification choices,
  avatars and cached photos; downloads and settings stay) and quits;
  the next start shows the login. When Telegram cannot be reached, or
  the window started offline, a second requester offers to remove those
  files from this computer anyway; the session then stays in Telegram's
  list of devices until it is ended from another one. The text client
  has /logout: /logout yes logs out, /logout here removes the files
  only.
- Future auth tokens, as Telegram's documentation describes them: when
  Telegram hands one out, at a log out or a login, Amigram keeps it in
  data/telegram-future-tokens.txt (twenty at most, never shown), and the
  next request for a login code on the same computer presents them. A
  token Telegram recognises lets the login go through at once, or
  straight to the cloud password, with no code to wait for. In our tests
  Telegram gave none, neither at a QR login nor at a log out minutes
  later, so the QR code stays the way in when codes do not arrive.
- A text longer than one message goes as several messages, as the
  official clients send it (issue #14). A 6 KB paste was cut to what
  one message holds; the input line now holds four messages, 16 KB
  (8 KB on 68k), and ENTER sends the text in parts, each cut at the last
  line break that fits or, failing that, at the last space, with the
  reply on the first part. Paste says how many messages the text will
  make. If a part does not go, the parts sent stay in the chat and the
  rest stays in the input line with the reason. An edit stays one
  message and says so when it grows longer; a long text left in a chat
  keeps its first message as the draft. In the text client a line still
  holds one message, 4096 characters.
- Play on a video, a voice message or an audio file (a user asked for
  one step instead of downloading and opening by hand). Such a message
  has Play at the top of its menu: the file is downloaded if it is not
  here yet and then opened by itself, by the program chosen in the new
  "Media player..." line of the settings (MPlayer, for instance, which
  plays voice messages too), or by the Workbench when none is chosen.
  Once the file is here Play takes the place of Open. The player gets
  the file's path as its argument and runs as a process of its own, so
  the window goes on; a file that is in fact a program is not run.
  Voice messages are Ogg Opus, which nothing in Amigram decodes yet: the
  player does it.
- Pinned chats change their order by dragging, and Saved Messages can be
  pinned. A pinned chat dragged among the others takes its new place at
  once and the order goes to Telegram, so the other devices show it too;
  if Telegram refuses, the old order comes back. A chat that is not
  pinned stays below the pins, and the line the drag draws shows where
  the chat will go. Pin and Unpin are now in the menu of Saved Messages
  as well; pinned there or on another device, it moves up among the
  pins in its place.
- The Archive shows on the chat list: a thin line "Archived chats" at the
  top, above the pins, while the Archive has chats, with how many of them
  have something unread, in grey while they are all muted, as archived
  chats mostly are. A click on it opens the Archive, as Amiga+A does. The
  number is Telegram's own, read with the pinned chats; it is read again
  when a message comes in an archived chat (at most every 20 seconds,
  every minute on 68k), when a chat moves in or out of the Archive and
  when the Archive view is left. The line is no chat: F1 to F10 still
  open the first ten chats.
- A draft keeps the message it answers. Text left in a chat while
  replying goes to Telegram as a draft with its reply, and a draft that
  replies, written here or on another device, comes back into the input
  line with the reply over it, named after the message when the chat has
  it loaded, else as a message further up. Saved Messages keeps a draft
  too, shown on its row like any chat's: Telegram names that chat by the
  account's own user, which the window now asks once at each start.
- Albums of files, of more than ten photos, and of icons dropped
  together. Files picked together (or photos sent as files) leave as an
  album of files, one grouped message as the official clients send it,
  instead of one message each. Up to thirty can be picked at once, and
  more than ten leave as several albums of ten, the caption on the
  first. Several icons dropped on the window together are taken as
  files picked together: photos go through the photo dialog as an
  album, anything else as an album of files. A video goes as a file
  among them.
- Topics of forum groups made, renamed and closed. Chats > New topic...
  asks for a name, makes the topic in the open group and opens it; the
  right button on a topic's row offers Rename topic... and Close topic
  (Reopen topic when it is closed). Telegram decides who may: what it
  refuses is said in the status line. The text client has /topic new
  <name>, and /topic rename <name>, /topic close and /topic reopen for
  the topic chosen. The service lines now say "closed the topic" and
  "reopened the topic" instead of "edited the topic".
- Drafts in forum topics. Text left in a topic stays as that topic's
  draft, on Telegram too (it names the topic in top_msg_id, or Telegram
  files it as the whole group's), and comes back when the topic opens
  again, also after Amigram is started again; going to another topic
  of the same group keeps it, as going to another chat does. The
  topic's row shows it after "Draft:", as a chat's row does (not the
  topic open, whose draft is in the composer). In the text client the
  "Draft:" line is the topic's chosen with /topic n, and /topics marks
  the topics that hold one with [draft].
- Drafts in the text client. Text typed and left unsent when F1 to F10
  change chat is no longer thrown away: it is kept as that chat's draft,
  on Telegram too. A chat with a draft, made here, in the window or on
  another device, shows it as a "Draft:" line under its messages when
  it opens, and a message sent there deletes it. The drafts are asked
  once when the first chat opens (one request), and the updates keep
  them current.
- More than the most recent chats of a large Archive. Its view shows
  the 32 most recent (16 on 68k) and then ends with "More archived
  chats...": a click lists the rest a part at a time (about 90 chats,
  30 on 68k), and the same row at the end of a part goes on with the
  next. A click on one opens it, and it joins the Archive's view; ESC
  goes back to the Archive.
- A click left of a message's bubble selects it, as Select in its menu
  does: the bar with Forward, Delete and Cancel comes up, and the next
  clicks choose the others. For one's own messages, which stand on the
  right, that is all the room beside them.
- Show in drawer selects the file's icon in the drawer it opens, on
  AmigaOS 3.5 and later and AmigaOS 4. The Workbench of MorphOS
  (Ambient) and of AROS (Wanderer) answers no to that request, so there
  the drawer opens without a selection, and without waiting for one.
  A downloaded file has no icon of its own, so from 3.9 the drawer
  opens showing all its files. On a Workbench that cannot open files
  for a program (3.0, 3.1), Open hands to MultiView what a datatype can
  show, instead of only saying where the file is.
- Underlined words, as the phone sends them, show underlined here too,
  in the text's own colour (a link's words stay in the link's colour).
  ++words++ in the composer underline them, and an edit writes an
  underline back that way, so it is no longer lost.
- An edit keeps the people its message names by name (someone without a
  username, picked from the "@" list): the message is read once more
  when the edit begins, and the names in the edited text go out as
  theirs again. Before, the edit turned them into plain words.

### Changed
- A chat no longer stays quiet for half a minute after it rang (a tester
  heard the first and third message of a quick exchange, not the
  second). The pause is a setting now, "Pause between sounds" in the
  settings panel: off by default, so every message rings, or 5, 10 or
  30 seconds, or a minute, kept in data/telegram-notify.txt. The text
  client follows it too.
- The first menu is split in two (issue #20). It had grown to fifteen
  lines, most of them about the chats, and those now have a menu of
  their own, Chats, after Edit: Remove chat from list, Reload chat list
  and Archived chats, then Send file..., Send photo..., Create poll...
  and Insert emoji... The Amigram menu keeps Iconify, Settings...,
  About..., Help..., Support development... and Quit. Every shortcut is
  the same as before.
- The line "Unofficial Telegram Amiga Client" after the name is gone.
  It was there for the first releases after the rename, for whoever knew
  the old name. The About window, the login screen, the text client, the
  readmes, the manuals and the archive descriptions now carry the name
  alone. The descriptions open with what the program is: the first
  native Telegram client for the Amiga. The sentence that it uses the
  Telegram API and is part of the Telegram ecosystem, but is not made by
  Telegram, stays.
- The pinned message's bar has a frame and reaches the window's right
  edge (a tester reported that it read as one more message). It was the
  colour of an incoming message, lined up with the messages, with the
  stripe a selected message has. On a four-colour screen it was black on
  black; the frame shows there too.
- ENTER sends while the emoji panel is open, as in the official
  clients. A click on a glyph puts it in the text; after that ENTER
  inserted the same glyph again and the message only went with Send (a
  tester reported it). Now no cell is highlighted until an arrow key
  shows the highlight, and only then does ENTER insert that glyph. After
  each insertion the next ENTER sends again and closes the panel.

### Fixed
- On AmiKit (AfA OS, with Directory Opus as the Workbench) the first
  download into a drawer that had no icon yet froze the program, and
  icon.library with it for every other program, until a reboot. The
  drawer's icon was written, and then the notice to the Workbench that
  icon.library sends after it never came back. The icon is now written
  without that notice (icon.library 44 and later); the drawer shows its
  icon the next time its parent window is opened or refreshed. Each
  step of a download is also named in the debug log.
- On MorphOS a first login opens on the chat list. It showed only the
  pinned chats and Saved Messages until "Reload chat list": the list was
  not fetched there at all since June, when fetching it froze the
  machine. That freeze was cured two days later, and on a G5 with
  MorphOS 3.20 the list now comes at once, as on the other systems.
- A login left half way no longer leaves telegram-auth.bin behind. The
  key a login makes was saved there as soon as Telegram sent the code,
  so a closed window or a Ctrl+C at the code prompt left a key nobody
  had signed in, and the next start took it for a saved login and could
  not get in. The key now waits in data/telegram-login.bin and becomes
  telegram-auth.bin only once Telegram has signed it in, in the window
  and in the text client alike.
- A session that Telegram has closed for good is said so, instead of
  being asked again every two seconds in silence. Telegram closes a
  session when the same telegram-auth.bin is used in two places at once
  (AUTH_KEY_DUPLICATED), or when it is ended from another device. The
  window had kept its chats on screen, loaded nothing and answered an
  edit with "Not saved". Now no request goes out with that key any more,
  and a requester explains what happened and offers Log in again, which
  puts the old file aside as telegram-auth-closed.bin and quits, so the
  next start shows the login. The manuals now say to use
  telegram-auth.bin on one computer at a time.
- A message that mentions you and came in while its chat was open stayed
  an unread mention on Telegram: the "@" button then offered it, on the
  other devices too, although it had been read in front of you. Reading
  the history does not read a mention. Such mentions are now read with
  the chat (`readMessageContents`); the ones already there when the chat
  opened still wait for the "@" button.
- A forum group found with "Search Telegram..." opened on General with
  the chat list beside it instead of its topics, until its row was
  clicked again. The search was still on when the group opened, and
  the sidebar keeps the hits of a search. It now ends first, as a click
  on a result already did.
- A topic whose newest message is one's own could show it as unread.
  Telegram counts one's own changes of a topic made from the list
  (closing it, opening it again, renaming it) as news in it, and each
  one put a number on the row. A topic whose newest message is one's
  own now counts nothing unread, as a chat does after one writes in it.
- In the text client on the full screen, Tab back to the previous chat
  left the prompt of the chat it left among the messages, as a line of
  its own. A function key never did.
- The window could stop answering for good after a few hours, Ctrl-C
  included (a tester reported it on AmigaOS 4). The notification chime
  waited for ahi.device to give its request back, and on that machine
  the device once kept one: everything stopped there until a reboot. The
  chime now goes without waiting, comes back on its own, and is aborted
  after three seconds if the device still holds it; a chime the device
  never returns no longer holds anything up, and the next message beeps
  instead. On AmigaOS 3 the chime also no longer waits for a free Paula
  channel, and on AROS a sound file is stopped without waiting for the
  device either.
- A picture whose name does not end in .jpg or .png could not be sent
  as a photo (a tester reported it). "Send photo..." did not list it,
  its icon dropped on the window left as a file without asking, and
  when it was sent as a photo all the same Telegram refused it:
  Telegram reads the ending of the name a photo is uploaded under, and
  takes none, .iff or .txt for something else. On an Amiga a picture
  needs no extension. The requester now lists every file, what is
  picked or dropped is known by its content, and a photo travels under
  a name that ends the way its content says.
- When Telegram refused an upload, the status line said "Upload failed"
  and nothing else. It now says why.
- The MorphOS manual still said that the "@" list of a group's members
  was off on MorphOS. It has opened there since 0.5.
- The MorphOS manual also said that the typing line of a group reads
  "someone is typing". Since 0.5 it names who is typing there too, as
  on the other systems: the members are fetched on MorphOS as well.
- "Is typing" hardly ever showed. Telegram tells who is typing only to
  an account that is online, and this client never said it was: the
  line lit up only while another device of the same account was online
  (seen on a G5 on 2026-11-15, where the typing came in the moment the
  phone was opened). The account is now online while the window, or its
  photo viewer, is in front, renewed every three minutes as Telegram
  wants, and offline when the window goes behind, is iconified or
  closes, as with the official apps.
- The input line's recall with the arrow keys kept the first 255
  characters of a message sent, and ENTER sent them as if whole. It now
  recalls a message in full.
- A chat pinned on Telegram was missing from the top of the list, pin
  and all, when the list here did not have it (seen on a G5 on
  2026-11-15: two pinned groups did not show). The list is the one kept
  here, which on MorphOS starts empty and grows by Search and Reload
  chat list, and the pins only marked chats already in it. A pinned
  chat the list lacks now joins it whenever the pins are read: at start,
  on Reload chat list and when they change on another device. In a full
  list it takes the place of a hidden chat, or else of the last one that
  is neither pinned nor open. A chat removed from the list here stays
  out, pinned or not.
- After a chat was dragged to another place in the list, a message
  written in the open chat could go to a different chat. The open chat
  was known by its number in the list, and a drag from above it to below
  it (or the other way round) renumbers it, while the transcript and the
  highlighted row still showed the right one. The open chat is now found
  again by who it is after every change of the list; if the list no
  longer has it, a message fails rather than reach someone else.
- Once the chat list was full (128 chats, 64 on the 68k), a chat that
  became active afterwards never appeared, not even with Reload chat
  list (seen on a G5 on 2026-11-15: two busy groups were missing,
  neither hidden nor archived). Reload chat list only ever added to the
  list. Telegram sends the chats most recent first, and now, when the
  list is full, a chat it lacks takes the place of one that Reload did
  not find among the more recent ones: a hidden chat first, then the
  last chat in the list that is not pinned, open or archived. The other
  chats keep their place and number, the Archive keeps its share, and a
  chat removed from the list here stays out.
- A WEBP datatype installed from outside while Amigram was open (from
  Aminet, with Easy2Install or its Install script) was not seen until
  Amigram was started again. Amigram asked the system once whether it
  reads WEBP and kept the answer, so turning "Sticker pictures" off and
  on offered Amigram's own datatype again, whose Install then stopped
  at "A file is already there". Turning the line on now asks the system
  again. The datatype installed from the settings was already seen at
  once, and still is.
- A chat moved in or out of the Archive on another device while Amigram
  was closed stayed where Amigram last knew it: hidden from the chat
  list, or still in it, until the Archive was opened. When there is an
  Archive, Amigram now reads it again from Telegram a few seconds after
  it starts (8 seconds, 20 on 68k, once, so the window does not open
  later) and puts the list right.
- An archived chat whose draft answers a message, or has bold or other
  formatting in it (as Amigram and the phones save drafts now), could
  show in the chat list instead of the Archive: the reader of the chat
  list skipped such a draft only roughly and lost what Telegram sends
  after it, the chat's folder among it. Both are now read exactly.

## [0.5] - 2026-11-14

### Added
- Topics in forum groups. A group divided into topics opened as one
  transcript with every topic's messages mixed, each one quoting the
  line that created its topic, and what was sent landed in General. Now
  such a group opens on General, its main topic, with the list of its
  topics in place of the chat list: "All chats" first, which goes back,
  then each topic with its title, its newest message and who wrote it,
  the time, how many messages are unread, a pin when the group pins it,
  and the topic's colour as its square. A click, ENTER or an F-key
  opens another topic: the header says which is open, the messages are
  that topic's alone, older ones page in as in any chat, and what is
  written, replied, attached or polled goes into it. (A group whose
  General gives nothing opens on the list alone, says to choose a topic
  and sends nothing until one is open.) ESC, or "All chats", brings the
  chat list back with the topic still open; a click on the group's row shows
  its topics again. The list is read again every 30 seconds while it is
  on show, and a topic is marked as read when it is open in front of
  you. A message that arrives in another topic of the open group counts
  on that topic's row at once and is told like any other chat's news
  (title, sound, pop-up), and the news of the other chats are not lost
  while the topics stand in their place: they are counted for when the
  chat list comes back. A topic you never opened shows all its messages
  as unread, as the official clients do: Telegram's own count for such a
  topic is zero whatever it holds, so the number is asked from the
  topic's thread (for the topics opened after you joined the group).
  The group's own row counts what its topics hold unread, so it is right
  the moment the chat list comes back. The text client has /topics,
  which lists them numbered, and /topic n, which reads only that topic
  from then on (history, new messages, what is sent); /topic alone goes
  back to every topic; with /ids on, /topics adds each topic's id and
  how far it is read. Not yet: creating, renaming or closing topics, the
  pinned message of a topic, and the "@" count of a topic.
- Find in chat (Edit menu, Amiga+S): the search box at the top of the
  chat list searches the messages of the open chat on Telegram. Type the
  words and press ENTER; the messages found take the place of the chat
  list, newest first, with who wrote them, how they start and their
  date. A click or ENTER on one shows the chat around that message, with
  the message highlighted in the middle; another hit can be picked right
  away, and ESC brings the chat list back. From an older stretch of the
  chat the jump button brings back the newest messages, and messages
  that arrive meanwhile are counted on it rather than glued below the
  old ones.
- Find in all chats (Edit menu, Amiga+G): the same search box searches
  the messages of every chat of the account. Each message found shows
  the name of its chat, who wrote it and how it starts, and its date; a
  click or ENTER opens that chat around the message, and the list of
  results stays in place for the next one until ESC. A chat that was not
  in the chat list is added to it when opened this way.
- /find words in the text client: it searches the messages of the open
  chat and prints the newest ten found, like a page of history.
- The Archive. Archived chats (Amigram menu, Amiga+A) shows the chats
  kept in Telegram's Archive in place of the chat list; ESC, or the menu
  item again, goes back. They open like any other chat. Archive in a
  chat's menu (right click on its row) moves it there and Unarchive, in
  the Archive, brings it back; both reach the other devices, and a chat
  moved on another device follows here. A large Archive shows its most
  recent chats (32, or 16 on 68k). The text client leaves the archived
  chats out of /list.
- Pinned messages. A chat with a pinned message shows it on a bar under
  the header, "Pinned:" and how it starts; a click on the bar shows the
  chat around that message, highlighted, and the jump button goes back
  to the newest. With several pinned messages the bar shows one at a
  time and says which ("Pinned 2/5:"): each click shows that message and
  moves the bar to the one pinned before it, round to the latest again.
  They are read from Telegram right after the chat opens and again when
  someone pins or unpins a message there. The latest 8 pins are kept (5
  on MorphOS, 4 on 68k). A message just pinned, here or by someone else
  while the chat is open, is the one the bar shows, at once; one just
  unpinned leaves the bar at once.
- Links with words of their own. A link hidden behind words showed
  only the words: its address was read and dropped, and without a
  preview there was no way to open it. The words are now underlined in
  the link's colour and followed by a number, and the address stands
  on a line of its own under the text, `[1] https://...`; a click on
  the words, on the number or on the address opens it. An address the
  text or its preview already shows gets no second line. In the
  composer `[words](https://address)` sends such a link, and an edit
  brings it back written that way. The text client prints the words,
  the number and the lines with the addresses.
- Drafts keep their formatting. A draft left here with markers
  (`**bold**`, a spoiler, a link, a block) is saved on Telegram with
  its styles, so the other devices show them; a draft with styles
  written elsewhere comes into the message box as the markers that give
  them again, and as plain text when "Markdown formatting" is off. It
  used to be saved, and shown, as plain text with the markers in it.
- A block of code can name its language: three backticks, the
  language, and the code from the next line. It is sent with the block
  and shown as the block's first line, here and in a message received;
  an edit keeps it, and never turns the first line of a plain block
  into a language.
- Spoilers. Hidden text, in a message received or in one sent with
  `||spoiler||`, is covered by a bar in the text's colour until its
  message is clicked; the click opens every spoiler of that message and
  does nothing else. It used to show as plain text. An edit brings the
  spoiler back as its markers, so saving keeps it. The text client
  prints it between two bars.
- The text client has the chat menu's commands for the open chat:
  /mute (for good, or with a time: /mute 30m, 1h, 8h, 2d) and /unmute
  send the mute to Telegram; /markread marks the chat as read on every
  device, which the text client never did by itself, and /markunread
  marks it as unread; /vote votes the last poll shown (/vote 2, or
  /vote 1 3 where several answers are allowed, /vote none to take the
  vote back) and prints the poll with the votes as they stand.
- Find in chat and Find in all chats go past their first page. When a
  page of hits comes back full (20, 12 on MorphOS) the list ends with a
  row, More results...; a click or ENTER on it brings the next, older
  hits under the ones listed, and so on until the list is full (for the
  search across chats: 60 hits, 40 on 68k, 36 on MorphOS). A hit of any
  page opens its chat on the message, and the list, with its last row,
  comes back for the next one.
- Message <name>, in the menu of someone else's message in a group,
  opens a private chat with who wrote it. The chat joins the chat list
  when it was not there and stays after a restart; nothing reaches the
  other person until a message is written. It is left out where there
  is nobody to write to: one's own messages, service lines, a channel
  writing as itself.
- Mute... in a chat's menu asks for how long: an hour, eight hours, or
  until it is taken back. A timed mute ends by itself on Telegram's
  clock, on every device. Until now a mute was always for good.
- Delete chat..., for a chat with one person, asks whether its messages
  go for both of you or for you only; until now they went for this
  account alone.
- Delete and Pin ask how. In a chat with one person Delete is now on
  every message, theirs too, and asks whether the message goes for both
  of you or for you only; several selected messages get the same
  question once and leave in one request. Pin asks, in a chat with one
  person, whether the message is pinned for both of you or for you
  only, and in a group or a channel whether the members are told ("Pin
  and notify") or not ("Pin quietly"). Cancel leaves everything as it
  was. Until now a pin was always quiet and, in a chat with one person,
  always for this account alone, and there only one's own messages
  could be deleted from the menu.
- Create poll... in the first menu makes a poll in the open chat. A
  small window takes the question, two to ten answers and three
  switches: Several answers, Public votes (who voted what can be seen;
  votes are anonymous otherwise) and Quiz. A quiz has one right answer,
  picked with the two arrows beside the switch, by typing its number on
  the switch, or with a click on the answer's label, which then reads
  "Right"; it cannot allow several answers, and where the screen has the
  room it has a line, Why, for the explanation shown to who has
  answered. TAB or the cursor keys move between the lines, ENTER goes to
  the next and, on Create, sends, and a click picks a line. Answers left
  empty are dropped, and the window says what is missing when the
  question, the second answer or the quiz's right answer is. Telegram
  takes polls in groups and channels (and in Saved Messages), not in a
  chat with one person, where the menu item says so. If Telegram refuses
  the poll, or cannot be reached, what was typed is kept and the menu
  item opens on it again.
- Formatting typed in the message box is sent as formatting:
  `**bold**`, `__italic__`, `~~strike~~`, `||spoiler||`, a backtick
  before and after for code, three of them for a block of code. The
  markers leave the text and the message carries the styles, so the
  other clients show them; the message just sent shows them here too.
  A marker counts only at the start and at
  the end of a word, a style of one line ends on that line, and nothing
  inside code is a marker, so that `2 ** 3`, `a || b` or `__init__.py`
  go as they are. "Markdown formatting" in the settings switches it
  off (`data/telegram-markdown.txt`); the text client sends as typed.
  Edit brings a message back with its bold, italic, code and strike
  written as those markers, and saving sends the styles again; before,
  an edit sent the bare text and the message lost its formatting. Where
  the markers cannot say what the message shows, the plain text comes
  back and the status line says that saving changes the formatting.
- Stop poll, in the menu of a poll's message, on one's own polls while
  they are open: after a confirmation the poll is closed for good and
  the message shows the final results.
- A quiz shows its explanation once it is answered, on a line that
  starts with "Why:", under the votes; a poll whose votes are public
  says so next to the number of votes. Both were read past until now.
- An album shows as one block. The photos or files sent together are
  one message each: they used to stand apart, each with its name and
  its time. Now the parts of an album are drawn a pixel apart, with the
  sender's name above the first and the time under the last, on either
  side of the chat. The album is known behind photos and files
  (`grouped_id`, read behind the media), not behind other media.
- Stickers show their picture where the system has a datatype for
  WEBP. A sticker's still (animated and video stickers have one too) is
  a WEBP picture, which Amigram does not decode: it is fetched like a
  photo's and handed to `datatypes.library`, once, and what comes back
  is kept in the photo cache. The picture stands on the chat's
  background, without a bubble, 160 pixels wide at most. The pixels are
  asked for in one request, the whole picture as ARGB, which is what
  every picture.datatype from V43 on answers alike: on a real PiStorm
  with AfA OS (its picture.datatype is 46.9) a request for RGBA was
  answered with nothing and a request for a part of the picture with
  scrambled rows, and a sticker came out as stripes. The check that
  decides whether stickers can be pictures now looks at the colour of
  what comes back, not only at its size. Where the picture.datatype
  knows no alpha (AfA OS, AmigaOS 3.5 to 3.2 before 47.9) the datatype
  hands the sticker over on a white ground. Where no
  datatype reads WEBP, or reading fails, a sticker stays the emoji it
  stands for, as before, and nothing is fetched. "Sticker pictures" in
  the settings switches it (`data/telegram-stickers.txt`): on by
  default, off by default on a 68k below the 68040, where a datatype
  takes seconds for each sticker, and it needs "Show inline photos".
  Like the photos' switch, a choice equal to the machine's own is kept
  as "auto" and follows the machine the drawer is on. AROS has a WEBP
  datatype in the system; AmigaOS 3 (with picture.datatype V43 or
  later), AmigaOS 4 and MorphOS need one installed.
- Where AmigaOS 3, AmigaOS 4 or MorphOS has no WEBP datatype, Amigram
  offers its own. It is not in the archives: webp.datatype is a project
  of its own (github.com/kaffeine1/webp-datatype), and the client
  fetches it only when asked. Pressing "Sticker pictures" in the
  settings on a system with no datatype opens a requester that says
  which two files would be written (`SYS:Classes/DataTypes/webp.datatype`
  and `DEVS:DataTypes/WebP`) and from where. On Install the two files
  of version 45.1 are fetched from the public Telegram channel
  @amigram1, each is kept only if its SHA-256 is the one this program
  carries (`include/tg_version.h`), they are copied into place, the
  system is told (`AddDataTypes REFRESH`) and stickers are pictures
  from the next chat opened (the library with its run bit, as its own
  archive installs it). It is all or none: no file already there
  is ever replaced or removed, a file that is not the one expected is
  deleted, and if the second file cannot be written the first comes out
  again. The offer is not made on AROS, which has its datatype, nor
  where picture.datatype is older than V43, which cannot hand a
  true-colour picture to the client (the status line says so). A press
  on the line when it shows "off" now always asks for the pictures:
  before, with the pictures wanted and no datatype, the first press
  switched them off.
- Who voted..., in the menu of a poll whose votes are public, once you
  have voted (or the poll is yours, or closed): Telegram is asked for
  the voters and a requester lists them under each answer, the latest
  50 votes (30 on 68k), with a last line when there are more. In the
  text client /voters does the same for the last poll shown.
- A chat pinned or unpinned, or marked as unread or read, on another
  device is followed while the client runs: the pins and the marks are
  read again from Telegram at the next poll and the chat list is drawn
  again. They used to wait for the next start or for Reload chat list.
- Muted chats are marked in the chat list, as in the official clients:
  the unread badge of a muted chat is grey instead of blue, and with
  nothing unread a small crossed loudspeaker sits at the right of its
  row, left of the pin when the chat is pinned too. The chat list is
  not read from Telegram at every start, so the mutes are learnt in the
  background: one chat every few seconds, from the top of the list
  (every ten seconds on 68k), never while typing, during a transfer or
  under an open menu. The marks then follow a Mute or Unmute from here,
  at once, or from another device.
- The update notice. Releases are announced on the public Telegram
  channel @amigram1 (the list can hold more channels or groups), in a
  post that says "Amigram" and the version. Once a day the client goes round
  them, one at each quiet moment: it asks a channel for its newest
  posts with the program's name in them, and the highest version the
  round reads counts; when it is higher than the one running, the
  status line says so, once for each version, and About says it for as
  long as it holds. Nothing is downloaded and nothing is installed.
  "Check for updates" in the settings switches it off; what it knows is
  kept in `data/telegram-update.txt`. The list of channels is
  `TG_UPDATE_CHANNELS` in `include/tg_version.h`, eight names at most;
  a build with an empty list never looks, and there that line of the
  settings is greyed. @amigram1 is also where the WEBP datatype is
  fetched from: a post counts as an announcement only where "Amigram"
  is followed, after a space, by a version, so the datatype's files
  raise nothing as long as no caption puts its number right after the
  program's name.
- Albums, and several files at once. The requester of "Send photo..."
  and of "Send file...", from the menus or from the paperclip, now
  takes several files: hold
  Shift and click more than one, ten at most. Photos picked together
  leave as an album, one message: a small window says how many they are
  and how big, takes the caption, which goes on the first photo, and
  offers Album, Files or Cancel. Other files, photos sent as Files, and
  photos picked together with other files go one message each, one
  after the other, the caption on the first.
  The status line says which one is going up ("2/5 name 40%"), and Esc
  stops them all; a file that cannot be read, or that is not a JPEG or
  PNG when it is meant for an album, is left out and the others still
  go, and the closing line says how many went and how many were left
  out. They all go to the chat that was open when they were picked,
  even if another one is opened meanwhile. Each photo is uploaded as a
  single photo is, then kept with `messages.uploadMedia`, and one
  `messages.sendMultiMedia` makes the album. A drop on the window still
  sends one file.
- Open a downloaded file, or show it in its drawer. Once a download
  from this client has saved a message's file, the message's menu offers
  Open and Show in drawer in place of Download. Open hands the file to
  the Workbench as a double click on its icon would (workbench.library
  44: AmigaOS 3.5 and later, AmigaOS 4, MorphOS, AROS); Show in drawer
  opens the drawer it is in. A program is opened only after a
  confirmation, since opening one runs it. On an older Workbench the
  status line says where the file is. Where each file went is kept in
  `data/telegram-saved.txt` (the latest 48, 16 on 68k) and checked when
  the menu opens: a file moved or deleted by hand brings Download back.
  Files downloaded by an earlier version are not known until they are
  downloaded again.
- Several messages at once. Select, in a message's menu, starts a
  selection: a click on a message marks it or takes its mark away, and
  Shift+click marks everything from the message last clicked to that
  one. The composer gives way to a bar that says how many are selected,
  with Forward, Delete and Cancel (Esc cancels too, and so does opening
  another chat). Forward uses the usual chat chooser and sends them all
  in one request, oldest first. Delete asks once for all of them and
  does what the single entries do: your own messages are deleted for
  everyone; other people's are hidden here in a group, and in a private
  chat deleted for you only. The selection covers the messages that are
  loaded.
- Polls. A poll used to show as "[Media]"; it now shows its question,
  its answers, numbered, and what kind it is (a quiz, several answers
  allowed, closed). Vote... in the message's menu (right click) lists
  the answers in the menu's place: a click votes; where several answers
  are allowed each has a mark that a click turns, and Send vote sends
  them. Once voted, or when the poll is yours or closed, each answer
  shows its share of the votes, yours are marked, and a quiz marks the
  right one; the votes of the others follow while the chat is open
  (`updateMessagePoll`). Take back vote undoes a vote, except in a
  quiz. The text client shows the poll the same way and cannot vote
  yet. The latest 8 polls read can be voted (3 on 68k); an older one
  still shows, and can be voted after opening its chat again.
- Unread mentions. When messages of the open chat mention you and you
  have not seen them, a round "@" button with their number shows at the
  bottom right, over the jump button. A click shows the chat around the
  oldest of them, highlighted, and marks that mention as read on
  Telegram; the next click goes to the next one.
- An ARexx port, AMIGRAM (AMIGRAM.1 when a copy already runs), for
  scripts and the Shell: `rx "address AMIGRAM 'SHOW'"`. SHOW brings the
  window up, from its AppIcon too; HIDE parks it on the AppIcon; OPEN
  <name> opens the chat with that name, or the first whose name starts
  with it or contains it, in either case of letters; QUIT ends the
  program. UNREAD, CHAT and VERSION answer with a text in RESULT: how
  many unread messages there are, the open chat's name, the program's
  version. SEND <chat> <text> sends a message to the chat with exactly
  that name, open or not, the window up or on its AppIcon; it is
  switched off until you allow it, because any program on the machine
  could otherwise write as you. The result code is 0; 5 when no chat has
  that name; 10 for an unknown command, a missing argument, or SEND
  while it is off; 20 when Telegram could not be reached. The port and
  SEND each have a switch in the settings.
- The time zone from the environment. On a machine whose clock is not
  set (no battery clock: it starts in 1978), message times were shown
  in the time zone of the Locale preferences, which know no summer time.
  If `ENV:TZONE` or `ENV:TZ` holds a zone in the usual form, for example
  `CET-1CEST,M3.5.0,M10.5.0/3`, that zone is used instead, with its
  summer time. A clock that is set keeps showing its own time, as before.
- Pin and Unpin in a message's menu (right click on the message). In a
  group or a channel the message is pinned for everyone, without
  notifying the members; in a private chat the pin is yours alone, the
  other person is shown nothing. Telegram decides who may pin: where you
  may not, the status line says it refused.
- Drafts. What is left unsent in the composer stays with its chat: it
  is saved on Telegram when another chat is opened or the client is
  closed, so the other devices show it, and it comes back in the
  composer when the chat is opened again. A chat that holds a draft
  shows it under its name in the chat list, after "Draft:"; the open
  chat's row shows none, its draft being in the composer. Drafts
  written on other devices are read when the client starts and on Reload
  chat list, and followed while it runs: the open chat's composer takes
  the change as long as nothing else was typed in it. Sending the
  message clears the draft everywhere; emptying the composer (ESC) and
  leaving the chat deletes it. A draft is plain text here: the formatting
  or the reply set on another device are not shown, and stay on Telegram
  until the text is changed. The newest 16 drafts are kept (8 on 68k);
  Saved Messages and forum topics have none yet. The window only.
- Mark as unread and Mark as read in a chat's menu (right click on its
  row). Unread sets Telegram's own mark, a round dot in place of the
  count, on every device; read marks the chat's messages as read on
  Telegram and clears the dot. The marks set on other devices are read
  when the client starts and on Reload chat list.
- Leave... and Delete chat... in a chat's menu, on Telegram and not only
  in this list as Remove chat does: a group or a channel is left; a
  private chat has its messages deleted for you, on all your devices,
  while the other person keeps theirs. Both ask first.
- In the Archive, Back to chats is also the last line of the menu that
  a right click on a chat opens.
- Pinned chats. The chats pinned on Telegram (on the phone, in the
  desktop client or here) come first in the chat list, in Telegram's
  order, with a pin mark at the right of the row where the unread badge
  would be, sized with the font. Pin and Unpin are in the chat's menu (right click on the
  row) and reach the other devices. The pins are read when the client
  starts and on Reload chat list; Saved Messages stays at the bottom.

### Changed
- A pinned chat with unread messages shows its pin beside the badge.
  The pin stood where the badge goes and gave way to it, as in Telegram
  Desktop, so a pinned chat with something new could not be told from
  the others (the phone tells it by its shade). The topics of a forum
  follow the same rule.
- The pictures of the chats come much sooner on a quick machine. The
  avatars of chats never opened were fetched one every four seconds on
  every machine, and those kept on another of Telegram's datacenters
  only when their chat was opened. Where one is fetched and drawn in
  half a second at most, and from the start on PowerPC, x86 and ARM,
  the next now follows at once, and the ones on another datacenter are
  fetched too (the one-off key exchange with it is paid once, about a
  second on those machines). A slow machine or a slow link keeps the
  pause after each picture, and a 68k never pays that key exchange for
  the list.
- The right-click menus hold only what concerns the thing clicked. A
  chat's menu no longer repeats Archived chats and Reload chat list,
  which are in the Amigram menu (Amiga+A for the first); a message's
  menu no longer ends with Find in chat, Send file... and Send
  photo..., which are in the menus (Amiga+S, Amiga+F, Amiga+P) and
  under the paperclip. The longest menu goes from fifteen lines to
  twelve.
- Amigram is now free software under the GNU General Public License,
  version 3 or later (the LICENSE file in every archive). Up to and
  including the 0.1 beta it was under the MIT License: those releases
  stay under it, and so does the code contributed in that time.
- The 68k program asks for less memory in one piece. Its static data
  was one block of 2.1 MB that had to be free as a whole for the
  program to load at all, which a machine with 4 MB of fast RAM does
  not have: the window's own state (300 KB) is now taken from the free
  memory when the window opens, the text kept for each message read is
  4.5 KB instead of 8 (the window shows 2 KB of it on the 68k), and
  five functions that each had their own scratch copies of the chat
  list share three. The block is 1.5 MB, and the text client of the
  68000 package takes 1.7 MB instead of 1.8. On an emulated A1200 with
  2 MB of chip and 4 MB of fast RAM under AmigaOS 3.2, where the
  program did not load before, the window opens and chats open, with
  about 3.9 MB taken in all and 1.4 MB left free.
- The paperclip at the left of the message box is redrawn after the
  desktop client's: a thin clip tilted on its side, outer and inner
  loop, in crisp one-pixel lines. It comes in two sizes, 16 pixels for
  small fonts and 20 when the box is taller.
- The paperclip now opens a small menu instead of a file requester:
  Photo..., File... and, in a group, a channel or Saved Messages,
  Poll... The menu sits just above the paperclip; any key or a click
  elsewhere closes it. Photo... and File... are the menu's "Send
  photo..." and "Send file...". Before, the paperclip opened one
  requester for any file and asked Photo or File when a picture was
  picked.
- Clicking another chat while typing no longer throws the text away: it
  becomes the draft of the chat being left.
- Mute and Unmute in a chat's menu now go to Telegram: the chat is muted
  on every device, for good, until it is unmuted, here or elsewhere. A
  chat muted or unmuted on another device follows while the client runs.
  The menu says Unmute for a chat Telegram holds muted, wherever it was
  muted. Without a connection the mute stays on this machine, as before,
  and the status line says so; mutes set by older versions keep working
  and Unmute clears them. Sound and previews of the chat are left as
  they are.
- A chat on screen is now marked as read on Telegram, as every official
  client does: the other devices stop counting its messages and the
  sender sees them read. It happens while the window is the active one
  and the chat shows its newest messages, a moment after the chat opens
  and again as new messages arrive; not while the window is behind, not
  while an older stretch of the chat is on screen, and not for the chat
  the program opens by itself at start, until you type or click in it:
  picking another chat leaves it unread.
- The settings have a panel of their own, opened with "Settings..." in
  the first menu (Amiga+T), in place of the Settings menu, which had
  grown to three levels. Every preference is a line: a switch, a choice
  that a click moves on, or an action that opens a requester, in four
  groups (new messages, photos and emoji, window and files, ARexx). Up
  and Down move, SPACE, ENTER or a click change the line, LEFT and RIGHT
  step a choice; a Close button at the top right, ESC, or a click on the
  chat list closes it. It follows the theme and the screen's font,
  scrolls when the window is short, and stays open across the switch to
  an own screen.
- Mentioning someone with "@" in a group works in more places and for
  more people. The list that opens now holds who wrote in the chat (so
  it works in basic groups and on MorphOS, where it never opened), then
  the group's recent members; each line shows the name and, when there
  is one, the username, and what is typed narrows it by either. It holds
  up to 64 people (12 on 68k) and shows eight at a time, scrolling under
  the highlight with the cursor keys or the mouse wheel. From
  three letters on, when nobody listed matches, Telegram is asked for
  the members that do, so someone who has not written lately can be
  found in a large group. People without a username can be mentioned
  too: their first name is written, and the message tells Telegram whose
  name it is, as the official clients do. MorphOS now asks for the
  member list like the other systems: 64 recent members (24 on 68k).

### Fixed
- A pinned chat showed the unread count it had the last time the chat
  list was read, until it was opened: what had been read on the phone
  since still counted. After the start the counts are corrected in the
  background, a chat at a time, but the pinned chats were skipped (their
  mute was already known from the answer that lists the pins, and the
  walk asks only about chats whose mute it does not know). Their counts
  now come from that same answer: at the start, on Reload chat list and
  when the pins change on another device.
- The chat the program opens by itself at the start kept its unread
  badge after it had been read: the badge went only with a click on the
  row. It now goes when Telegram is told the chat was read.
- A result of Search Telegram no longer shows the pin or the mute mark of
  the chat that was on that row of the list before the search. The
  results took the rows as they were and changed only the name, so the
  second result of a search could carry the pin of the second chat of
  the list.
- On a slow machine the window could stop showing what arrived. When a
  look at Telegram for new messages took as long as the pause between
  two looks (a real A1200 with a 68020 at 14 MHz and a busy chat: two
  and a half seconds each), the next one started at once and the window
  never reached the rest of its work: new messages were not drawn,
  ARexx commands were not answered and the pop-up did not come, until
  a key or a click broke the run. The pause now counts from the end of
  a look, and the window makes one look in each turn.
- The pills of the reactions under a message were too tight: with four
  pixels at each end the count ran into the pill's round end, plainly
  so with a wide font. The room at the ends now follows the pill's
  height (a very narrow window keeps the old measure).
- A message with a photo, a file, a link preview or a bot's keyboard
  lost its formatting: the caption of a photo was never bold, and a
  post with a link preview, the usual place for a link with words of
  its own, showed as plain text. On the wire the styles come after the
  media, which is not read whole, so the reader never reached them.
  They are now looked for further on in the answer (a list in which
  every item reads as a style and lies inside the caption, before the
  next message starts) and put on the caption alone, with the file's
  label or the preview's lines left after it.
- The unread badges of the chat list were those of the last time the
  list was saved: a chat read meanwhile on the phone still showed its
  old count after a start, until Reload chat list. The background step
  that learns the mutes now asks Telegram for each chat's dialog
  (`messages.getPeerDialogs`, one chat every few seconds, top of the
  list first), which carries the mute and the unread count together,
  and the badges follow. The open chat keeps its own count.
- Struck-through text was drawn underlined, like code. It now has a
  line through it.
- A chat whose latest messages are heavy (links with previews, photos,
  files) could open empty on the 68k builds and then show only its
  newest five messages: thirty of them unpack to more than the 64 KB
  those builds keep for an answer (32 KB in the 68000 text client), and
  the whole page was dropped. Such a page is now asked again shorter, a
  third each time, so the chat opens with what fits; its older pages and
  a search in it are asked that short from the start, and a search still
  offers its further results. Seen on an emulated A1200.
- A message that Telegram refused, or that got no answer, vanished from
  the message box without a word. It now stays there, and the status
  line says why in plain words: you cannot write in this chat, only
  their contacts can write, this account was deleted, slow mode and how
  long to wait, no answer from Telegram, and so on; a reason it does not
  know is shown as Telegram's own code. When no confirmation came the
  message may have gone all the same, and the line says to check the
  chat before sending again.
- An edit of a long message (more than about a thousand characters)
  with accented letters reached the other clients with replacement
  characters in their place: the buffer for its UTF-8 text was smaller
  than the one of a new message.
- ENTER on an edit that changed nothing asked Telegram all the same and
  was refused in silence; it now sends nothing. An edit that cannot be
  saved no longer throws the text away: it stays in the message box,
  and the status line says so.
- A message with a quote block lost its bold, italic, code and strike,
  and its reactions were not shown: the quote entity of the current
  layer carries its flags before its place and was read as an unknown
  one, which ended the reading of that message.
- A link with a preview could be impossible to open: when the message
  hid its address behind a word, nothing in the bubble could be clicked
  but the picture, and that opened the picture. The address of the page
  now stands on a line of its own under the preview whenever the message
  does not show it, and a click on the preview's picture opens the link,
  as on the other clients. Where no browser command is installed, and
  for a page that is a picture itself, the click still shows the picture.
- A chat muted on Telegram could still pop up and ring here: its mute
  was only known for the chats of the last Reload chat list, not after a
  normal start. The client now asks Telegram about a chat the first time
  a message arrives from it (and when its menu opens), once per run, and
  only when pop-ups or the sound are in use.
- Opening another chat while a message was being edited left the edit
  armed: the next ENTER tried to edit a message with that number in the
  other chat. The edit now ends with the chat.
- Reload chat list read the first page of the chat list over and over:
  it stopped at 30 chats plus the pinned ones (10 on MorphOS), however
  many the account had. It now reads page after page to the end of the
  list or until the list is full, and so do the first login and Browse
  all chats. It also no longer adds, as chats, people who merely wrote
  the last message of a group or were forwarded from.
- After a chat was dragged to another place in the list, two rows
  stayed lit: the open chat and the row that took the dragged one's
  place. The second went away only at the next redraw.
- A message deleted for everyone somewhere else (on the phone, in the
  web client, by a group admin) now leaves the open chat in the window
  at once; before, it stayed until the chat was opened again
  (issue #19).
- Shift+Enter at the end of the message shows its new line at once, with
  the caret at its start. Before, the caret stayed on the line above,
  one blank further right, and the box grew only at the next key, so a
  second Shift+Enter seemed to add two lines (issue #18).
- A reply now always shows which message it answers: the window draws
  the sender and the start of that message above it, and the text
  client quotes it when it is on the same page. Before, only a reply
  that quoted a piece of text was marked, so a reply to a photo, or a
  plain reply, looked like an ordinary message. When the answered
  message is not loaded yet, the reply says so and fills in when it
  arrives.

## [0.1] - 2026-11-07

### Added
- Shift+Enter starts a new line in the message instead of sending it,
  as in the official clients (issue #18). Enter still sends.
- Ko-fi beside Patreon, for a one-time tip: "Support development..." in
  the window's first menu now has a button for each, and the text
  client's /help, the manuals and the Aminet readme name both links,
  as the README already does. The Donate button on the OS4Depot and
  AROS Archives pages goes to Ko-fi.

### Changed
- The program is called Amigram. The executable, its icons, the drawer
  and the archives carry the new name; the window title and the version
  string say it too. For the first releases "Unofficial Telegram Amiga
  Client" follows the name in About, on the login screen where it fits,
  in the text client and in the readmes, so the old name is still
  recognised. The files the client keeps, telegram-auth.bin and
  the data drawer, keep their names, so copying them from the old
  TelegramAmiga drawer into the new one brings the session, the chats
  and the settings along. The window's first menu, the one with About
  and Quit, is called Amigram too.
- The Telegram api credentials are inside the program, and the packages
  no longer carry data/telegram-api.txt, as Telegram's terms ask of
  every client. A complete data/telegram-api.txt of one's own still
  takes precedence; an empty or broken one, like the copy a drawer moved
  from TelegramAmiga brings along, no longer stops the login.
- Telegram's login notice and the list of active sessions name the
  system and the real version: "0.1 on MorphOS", "on AmigaOS 3",
  "on AmigaOS 4" or "on AROS", with the processor (68020+, 68000,
  PowerPC, i386, x86_64, ARM64) in the session details. Every lane used
  to say "0.1 on Amiga", whatever the machine and the release.
- The manuals, README.txt and the archive readmes are shorter and up to
  date. The manuals had kept a section saying emoji were text only, put
  the window settings file outside data/, and told to set the own screen
  by editing it; the Aminet readme offered the TUI icon on systems whose
  package has none, and the 68000 manual described a window it does not
  have.

### Fixed
- A file sent without a name of its own, as videos shot on a phone,
  GIFs, voice notes and most audio are, was saved as "download.bin":
  nothing could open it, and the next one overwrote it. It is now saved
  under what it is, an id and the extension of its type, for example
  "video_1a2b3c4d.mp4", so it opens and each one keeps its own file.
  Saving the same file again still replaces it.
- Ctrl+C in the text client on AmigaOS 3.2 ended the program inside the C
  library, which printed "***Break" and skipped the clean exit: started
  from its icon, the client left its console window on the screen with
  nothing behind it. Ctrl+C now quits the way /quit does, and the window
  closes after the last key press.
- The text client said "No cached chat list found" at every start once the
  chat list file had grown past a few lines, which is always. It now says
  so only when there is no list.

## [0.0.99] - 2026-11-02

### Added
- "Support development..." in the window's Telegram menu, after Help:
  it says where to support my work on Patreon and opens the link, or
  copies it when no OpenURL command is there. Voluntary, nothing changes
  without it, and it never shows on its own. The text client has the
  same two lines at the end of /help.
- More reactions than the ten of the grid. When a chat allows more, the
  grid's last cell is an arrow that opens every reaction it allows, ten
  to a row: in a chat that allows all, the 69 free reactions in
  Telegram's order, and a group's own list whole instead of cut to ten.
  The text client's /react takes every standard reaction by name, and
  /reactions lists the names.
- Hide message, after a user asked to get rid of posts that do not
  interest them in groups. Telegram lets nobody delete someone else's
  message for themselves in a supergroup, so in a group or a channel the
  right-button menu of someone else's message offers Hide message: it
  leaves the transcript and stays out on every reload, kept in
  data/telegram-hidden-msgs.txt (the newest 256). "Show hidden messages"
  in the chat's menu in the list brings them back. In a basic group the
  client also asks Telegram to delete it for this account, so it goes
  from one's other devices too, and that cannot be undone. The text
  client has /hide, on the last message received or on an id, and
  /unhide.
- /ring in the text client, for the open chat: /ring on lets a group or
  a channel ring, /ring off makes it quiet again, the same choice as
  "Enable ring" in the window's chat menu and kept in the same file, so
  it holds in both. Since 0.0.98 groups start quiet, and the 68000
  build, which has only the text client, had no way to wake one. In a
  direct chat on and off unmute and mute it, and /ring alone says what
  the chat does now, Telegram's own mute and /bell included.
- /ids in the text client, after a user asked what to put where /react
  wants a message id: the text client never showed one. Switched on,
  each message starts with its number, like #4821, which /react,
  /forward and /forwardto take; off by default, so the lines stay as
  they were. And /react no longer needs the number: without one it
  takes the last message received from the others, never one's own, so
  /react heart is enough.
- 38 more emoji on the sheet, from the same Noto Emoji set: the free
  reactions that were missing, among them the exploding head, the clown,
  the whale, the trophy, the ghost, the unicorn and the three monkeys.
  They show in messages and reactions, join the end of the emoji panel,
  and read as short words in the text client, like (unicorn) or o7.

### Changed
- The hint a lone / shows in the text client lists every command /help
  does, on four lines of at most 64 columns. It had fallen behind:
  /reactions, /ids, /hide, /ring and older ones like /swap and /diff
  were missing, and its second line ran past 80 columns.
- More contrast in the dark colours, same hues, after a user asked for
  no dark blue on black. The selected chat takes the desktop's selection
  blue, and on it the time and preview are drawn in the full text colour.
  Sender names in groups take a lighter shade of their avatar colour, the
  incoming bubbles and the side panel stand a little further from the
  window, the read ticks are lighter on one's own bubble, and the unread
  badge is a brighter blue with a white number.

### Fixed
- A message's right-button menu acts on the message it was opened on. It
  remembered the message by its row, and in a chat with a full transcript
  every new message moves each row up by one, so a message arriving while
  the menu or the reaction grid was open turned the choice to the message
  below: a reaction landed there, and when that message already carried
  the same reaction of yours, it was taken away instead. Reply, Edit,
  Delete, Download and Copy could miss in the same way. The menu now
  finds its message again by id, and closes when that message is no
  longer loaded.
- Reactions on a photo, a file or a message with a link preview stay
  shown. The history reader stops at such a message's media, short of its
  reactions, and passed that unread field on as "no reactions": each
  refresh of the chat wiped the reactions just added, and reopening the
  chat showed none, though Telegram and the other clients had them. The
  history now leaves such a message's reactions as they are, and the
  periodic reactions poll asks Telegram for them once, the user's own
  messages included. Opening a chat asks at once instead of waiting for
  the poll's twenty seconds, and the answer shows on the same tick.
- Smoother round shapes on true-colour screens: the reaction chips, the
  unread badges, the jump button and the initials discs. Their edge was a
  one-pixel ring halfway between the shape and the background, with the
  shape one pixel inside it, which read as a dark rim along the straight
  sides. Each edge pixel now takes the share of it the true circle covers,
  in quarters, and the shape keeps its full size. Paletted screens keep
  the hard edge.

## [0.0.98] - 2026-10-28

### Added
- Each chat decides whether its new messages ring. A chat muted in
  Telegram, on the phone or anywhere else, stays silent here too and shows
  no pop-up until the time it was muted for has passed; it still counts in
  the window title and on its row. That time is checked against Telegram's
  clock, so a machine whose own clock nobody set still gets it right. Chats
  Telegram keeps silent, messages sent silently and your own messages from
  another device never ring. Direct chats ring; groups and channels stay
  quiet until you let them; a chat that rang waits half a minute before it
  can ring again; the chat open in front of you never rings, while the
  others now ring even with the window in front. The right mouse button
  over a chat in the list opens a menu of its own: Remove chat, Mute or
  Unmute, and for groups and channels Enable or Disable ring; anywhere
  else in the window it still opens the menu bar. The choices are kept in
  data/telegram-chat-notify.txt.
- A sound of your choice for new messages. "Settings > Notifications >
  Sound file..." picks any sound the system's sound datatype reads (IFF
  8SVX everywhere, WAV and others where a datatype is installed), up to
  1 MB; "Built-in chime" goes back to the client's own short chime. A chat
  can have a sound of its own: "Sound..." in the chat row's right-button
  menu, and "Default sound" to drop it. A sound plays when Beep is on and
  the chat rings, for at most three seconds, while the client goes on
  working; without a sound device the screen flashes as before. The text
  client rings the same sounds while /bell is on. Six short sounds of our
  own come in the sounds/ drawer of the packages, in IFF 8SVX so that every
  system plays them, and choosing a sound plays it at once. On AROS the
  sound goes out through the unit set in Prefs/AHI, as the chime does: the
  system's sound datatype picks an audio mode of its own, which on a
  Raspberry Pi is not HDMI. On an Amiga without AHI the built-in chime
  goes to Paula with its volume and pitch; it was silent there. The menu once called
  "New messages" is now "Notifications". The choices are kept in
  data/telegram-notify.txt and data/telegram-chat-notify.txt.
- In a group, the new-message pop-up says who wrote: "Name: text". The
  name comes with the update or from the names the client already knows;
  when it is unknown, and for channel posts and anonymous admins, the line
  shows the text alone as before. A long name is cut so the text keeps
  most of the line.
- The login says that a Telegram account must exist already: the number
  screen, the text client before it asks for the number, the manuals'
  first start and the README. The client signs in to an account but
  cannot create one yet, and a first-time user without one waited for a
  code that could never have been used.

- Messages from earlier days show their day: the transcript opens each
  day with a line carrying its date ("Today", "Yesterday", or the day and
  the month, with the year when it is not the current one), and a run of
  messages from one sender breaks at a new day. The text client, which
  already marked a change of day, now also opens an older page with its
  date. Today comes from the same clock as the message times, so a
  machine whose clock was never set still gets it right.
- Typed emoticons become emoji: :) :D ;) :P :( :'( :O :* <3 and xD,
  standing alone, turn into their emoji when a space follows or the
  message is sent, and Backspace straight after brings the typed
  characters back. "Settings > Emoticons become emoji" turns it off; the
  choice is kept in data/telegram-emoticons.txt.
- Reactions: the reactions on a message show under its bubble, an emoji
  of the sheet with its count (custom and paid ones as a plain mark),
  yours highlighted, and they follow Telegram's updates while the chat is
  open. Every 20 seconds the open chat also asks Telegram for the
  current reactions of the messages in view that are not yours and
  already have some, as Telegram asks apps to do, since most chats send
  no update when someone else reacts. "React..." in a message's right-button menu adds one of ten
  common reactions, and choosing yours again takes it back; a reaction a
  group does not allow gets a plain-words status line. The text client
  prints the counts after the line and adds /react <id> <name>. "React...",
  first in a message's menu, opens a grid of the ten reactions' own emoji,
  five to a row like the strip of the official desktop client, with yours
  on the accent colour. The ten are among the reactions Telegram accepts
  everywhere: tears of joy and an open mouth, which it refuses, became
  rolling on the floor laughing and a shocked face. A group or a channel
  that allows only some reactions gets those in the grid, in its own
  order (asked from Telegram the first time React... opens there); one
  that allows none says so in the status line. A reaction added in a
  private chat shows too:
  Telegram reports it there by editing the message, not with the reaction
  update groups get, and when that edit is of a message with a photo or
  formatted text the client asks Telegram for the message's reactions.

### Fixed
- Avatars and emoji look as they should on screens of more than 256
  colours. They were drawn with the screen's palette pens, at most 256 and
  shared with every other program, so their colours came out as whatever
  near ones were left and the emoji's shading went flat. Where the
  graphics card's library writes the window's frame, as on MorphOS and
  AROS, they are now drawn in their own colours, smoothly scaled, with a
  soft edge on the round avatars and the emoji's edges blended into what
  is behind them. Paletted screens, slower 68k machines and frames the
  library does not take keep the pens.
- AROS: the client no longer asks for /dev/urandom on every encrypted
  message. AROS has none, so the answer always came from the client's own
  generator, and the failing open cost a trip through DOS each time.
  MorphOS asks once and remembers the answer.

### Known issues
- AROS x86_64 with an e1000 network card (the default in QEMU and
  VirtualBox): the system can crash after minutes or hours of network
  use. AROS's e1000 driver frees memory from its interrupt, which breaks
  the allocator when a program is allocating at that moment; small test
  programs without any Telegram code crash the same way. Fixed on AROS's
  side after an earlier report, most likely in the AROS nightly builds
  first and not yet in AROS One; until the installed AROS carries the
  fix, another network card model avoids it.
- An underscore, an asterisk, a backquote or a tilde in a message is
  drawn as the character it is. They used to double as the switches for
  italic, bold, code and strike, so a typed "_" vanished and turned the
  rest of the bubble italic; Telegram's own formatting now travels on
  bytes no text carries. The text client looks the same as before.
- A name, a message or a preview too long for the room kept for it no
  longer ends in a box: an emoji that does not fit whole is left out
  instead of being cut in half. A rare control character inside a message
  can no longer turn the letter after it into an emoji.
- The temporary files in T: that keep the network's progress lines out of
  sight no longer get crossed. Switching chat while a photo was still
  loading and a file was being sent could take the sender's file away from
  it and hand its name to the next request; that request could not open it
  and wrote its progress lines to the Shell window instead. Each request
  now keeps its own file until it is done.

## [0.0.97] - 2026-10-19

### Added
- Service messages show in the chat, centred on a pill as the official
  clients draw them: "Anna added Marco", "Marco left the group", "You
  pinned a message", a new group name or photo, calls with their length,
  video chats, the auto-delete timer, "Marco joined Telegram". An action
  the client has no words for reads "Service message". A chat whose only
  message was one of these, such as a new contact's "joined Telegram",
  opened empty, and in groups they were skipped without a trace. The text
  client prints them as "* Anna added Marco". They do not notify.
- New messages tell you when you are elsewhere, without taking the focus
  from whoever is typing. The window title counts what came in the other
  chats, "Unofficial Telegram Amiga (3 new)", and the count goes when the
  chat is opened. A pop-up of our own, the same on every system with
  nothing to install, shows the chat and the count, or the start of the
  message if you want it, in the top right corner of the screen for ten
  seconds, drawn like an incoming bubble of the chat: flat dark grey with
  rounded corners, the chat's name in a light shade of its own colour,
  the text in white, in a font sized to the screen: a quarter above the
  screen's font, more on a tall screen (20 points at 1080 lines). A click
  on it opens that chat and brings the window forward.
  An optional beep, a short chime of its own through AHI or the Amiga's
  own sound chip, plays once per run of news; only where neither opens
  does the screen flash instead, since a 16- or 24-bit screen shows no
  flash and stayed silent. Iconified, the client keeps reading the network:
  the AppIcon's label counts the news, "TelegramAmiga (3)", the pop-up
  shows on the Workbench, and a double-click opens the window on the chat
  with them. With the window behind or iconified the open chat counts as
  well. Settings > New messages: Off, Count in title, Count and pop-up,
  Pop-up with the text, and Beep. Pop-up with the text is the default on
  machines that draw it at ease, Count in title on a classic Amiga below
  the 68040 or without a graphics card, as with photos and avatars; a
  choice made in the menu is kept from then on. Off leaves the iconified
  client asleep, as before.
- The text client shows its chats as tabs on the line under the top one,
  the bar the plain-68000 user sketched after the IRC clients of old:
  "F1 Mario | F2 AmigaIta | F3 ...", as many as the window is wide, each
  one always in its place, the open chat in brackets and highlighted, a
  star on a chat with new messages until you open it. F1 to F10 already
  changed chat; now they show which is which, and they also answer the
  first "Chat number" question. /move 5 1 makes chat 5 number 1, the one F1
  opens, so the chats you use most sit under the first keys; the window
  keeps the same order. On a narrow window, such as a console on a
  320-pixel screen, the tabs go compact, "1 Tele  2 Amig  3 Amic", four
  where two fitted, with the open chat's whole name in the top line. The
  Help key shows the command list, and the line above the text reminds how
  to send a file. A window under 12 rows keeps that line for the
  messages.

### Fixed
- An emoji in a name reads as its text emoticon wherever the window's own
  painter does not draw it: in the new-message pop-up, in the "Remove chat"
  question and in the title of the photo viewer. The window keeps an emoji
  it can draw as two bytes of its own, and these places wrote the bytes as
  they were, so the font showed a box and a stray sign: a group name ending
  in a grinning face ended in a box and a "&" in the pop-up on a Raspberry
  Pi 400. It now ends in ":D", as on the clipboard.
- Ctrl-C with the window open, typed in the Shell that started the client
  or sent with Break from another Shell, quits as Amiga+Q does: the window
  closes and the program ends cleanly. The C library caught the break
  first, at the next write to a file or to the Shell, printed "*** BREAK"
  and ended the program there, leaving the window on the screen with no
  program behind it, where a click could bring the system down. On AROS,
  whose C library does not watch for Ctrl-C, the window ignored it. A
  network wait stuck on a dead link gives way to it too.
- A message you send shows its time as soon as the next update comes in.
  Its bubble stayed without a time until the chat was opened again: the
  bubble takes its number from the send itself, so when the update brought
  the message back with its time, the window took it for a copy already on
  screen and dropped it, time included.
- In Saved Messages what you wrote stands on the right, as yours. Telegram
  returns that history without the outgoing mark on what your account wrote
  there from another session or device, so after a reload those messages
  looked received, grey and on the left, while the one just sent stood on
  the right. As the official clients do, every message there is now yours
  unless it was forwarded in, which keeps the look of where it came from.
- While the chat list shows search results, the header keeps the picture of
  the chat open below. It showed the picture of the row the arrow was on,
  next to the name of the open chat.
- On a screen with few colours, such as a 4-colour Workbench, the arrow-key
  focus in the chat list shows: the row is framed. Its tint got the
  background's own colour there, so nothing marked where ENTER would land.
- The chat list shows the real picture of chats you have not opened. Only
  an open chat fetched its picture, so the others kept the blurred preview
  Telegram sends with the list. In quiet moments the window now fetches
  one every few seconds, the most recent chats first. A picture kept on a
  datacenter the window has not talked to yet still waits for its chat to
  be opened, as that first contact costs a key exchange. Nothing changes
  where avatars are off (Settings > Show avatars), as on slow machines by
  default. Seen in the AROS x86_64 VM: within a minute and a half most of
  the list had its pictures.
- Inline photos no longer slow every redraw on a screen of 256 colours or
  fewer, such as a stock A1200's. Each repaint drew every photo again with
  one fill for every run of equal colour, tens of thousands for one photo;
  now the photo is drawn once into a picture in the screen's own format and
  copied with the blitter from then on, drawn again only when it gets
  sharper, changes size or the screen changes. On an emulated stock A1200
  (14 MHz 68EC020, 640x512 in 32 colours) a redraw of a chat with one photo
  in view went from 2.7-3.0 seconds to 0.45; the copy takes about a quarter
  of a second to make when the photo appears. Screens with more colours
  write photos in true colour and are unchanged.
- The login says what went wrong in plain words, with what to do under the
  field: "That number is not valid" over "Type it with the country code,
  e.g. +39 3331234567", "Too many attempts" over "Telegram asks to wait 5
  minutes", "Could not reach Telegram" over "Check the network connection
  and try again". It showed Telegram's own error line instead, cut to the
  width of the status: a user who typed the number without its country
  code saw only "...auth.sendCode: rpc-error 40". An expired code no longer
  reads as a wrong one: the window goes back to the number, already typed,
  so ENTER asks for a new code, and the text client asks for it by itself.
- A chat holding an unsent draft, typed here or on another device, no longer
  hides itself and the chats below it. Telegram sends the drafts with the
  chat list, and a draft the client could not read stopped the list at that
  chat: the chats below kept old unread counts, a new chat there did not
  appear, and in an open chat with a draft your messages could miss their
  second tick. Plain drafts are now read through, and a draft with
  formatting, a reply or a photo is stepped over to the next chat.
- In supergroups and channels the second tick also comes from Telegram's live
  notice, as in private chats, instead of only from the next check a few
  seconds later.
- A new message in another chat that arrives bundled with other updates marks
  its chat at once. When another update came first in the bundle, it waited
  for the periodic catch-up, a minute or more.
- On AmigaOS 3 the keys typed at the first login feed the random numbers of
  the new session key with their real timing. Until the first random number
  was drawn the timer was not open, and they were timed to the second.
- On AROS a connection to a server that does not answer gives up after the
  same time as on the other systems and can be interrupted; it could hang for
  a long time. A connection refused at once, as with the network down, still
  fails at once. Network errors there say what happened, such as "Connection
  refused", or "socket connect stopped" after Ctrl-C, instead of "No error"
  or "No such file or directory".
- On MorphOS inline photos no longer flash when the window redraws, as when
  a photo you just sent sharpens in steps. The window is drawn off screen and
  copied in one go, but there the off-screen frame was not in the graphics
  card's own format, so the photos were painted on the window after the copy
  and their place showed empty for a moment at every full redraw. The frame
  now has the card's format and the photos go into it.
- Cyrillic and Greek are spelled out in Latin letters, "Privet" and
  "Ellada", instead of a question mark per letter in the text client and
  nothing at all in the window. In the text client a word in an alphabet
  with no such spelling here, such as Hebrew or Chinese, shows a single "?",
  and a text with nothing readable at all says "(another alphabet)".

### Changed
- The text client is simpler to live with, as the plain-68000 user asked.
  It starts with three lines of help instead of the whole command list, and
  /help puts the everyday commands first. The prompt names the chat you
  write to, "[Mario] >", and your own lines read "You:": your account's name
  stood in both places, and a name written in emoji came out as ":/ ?". A
  group member the client cannot name reads "someone" instead of "?".
  Messages from groups that are not in your chat list, from someone not in
  it either, no longer scroll past one nameless line each: the top line
  counts them, "(+3 elsewhere)", until /list, and only chats you know make
  the screen flash. /list and /chats show your chats as /peers does, and the
  first question asks for a "Chat number".
- Less memory: the 68000 text client needs 1.32 MB to load instead of 1.53,
  and the AmigaOS 3 window build about 500 KB less, by sharing buffers that
  are never in use at the same time.
- The key exchange at the first login and the two-step password check take
  about 17% fewer big-number multiplications (about 2560 instead of 3072 for
  each 2048-bit power).
- telegram-auth.bin is written only when Telegram changes the session's salt,
  no longer after every request.
- The 68000 build leaves out the old Bot API commands, which need HTTPS that
  build does not have; asking for one says so.
- The "Send photo" window opens centred over the main window and takes the
  focus only after its first drawing; the blinking cursor of the login screen
  redraws only its field.

## [0.0.96] - 2026-10-11

### Fixed
- On AROS x86_64 and aarch64 the window shows its colours. The first
  0.0.96 packages for those two systems, out on 2026-10-11, drew the
  whole window black: the colours were asked for exactly with a value
  that 64-bit AROS reads as something else, so each fell to black. Those
  two packages were rebuilt on 2026-10-13 with this fix alone.
- Typing in the window keeps up with the keys on a stock A1200. Since 0.0.8
  only machines running AfA OS redrew just the text field after each key;
  everywhere else every key redrew the whole window, which on a 14 MHz
  68EC020 took about three seconds a letter. Every system now
  redraws the field alone while its height stays the same, the way the
  blinking cursor already did, and copies only that strip to the screen.
  While the keys are flowing, a new message, someone typing or a photo
  step waits for a two-second pause before it redraws the window, but only
  where such a redraw measured over 300 ms; fast systems keep showing them
  at once.
- A drawer copied from a fast machine no longer opens a stock A1200 with
  inline photos. Turning inline photos or emoji on or off saved that
  choice for good, even when it only matched what the machine picks by
  itself, and the choice travelled with the drawer. Such a choice is now
  saved as "auto", so each machine applies its own default; a choice
  against the default is still kept and travels as before. A file written
  by an older version keeps its choice until it is changed once.
- A download that cannot fit is refused before its first byte, with the
  sizes: "Need 4097 KB, only 2130 KB free in RAM:". A 4 MB file into RAM:
  on a stock A1200 with the window open used to stop at 2.3 MB, minutes
  in, and the part it had was removed. On the RAM disk the room is the
  free memory, since an older ram-handler always reports itself full; a
  volume that reports no room at all is left to try, as it may simply not
  know. When a write fails on a full volume, the window and the text
  client now say "RAM: is full, stopped at 2240 KB" instead of "Could not
  write to RAM:".
- The window opens at once, on the cached chat list, with "Connecting to
  Telegram..." in the status bar, and connects from there. It used to
  connect first and open only afterwards: on a stock A1200 with a stalled
  link that meant two and a half minutes of nothing, which from Workbench
  looked like a program that does not start. When the connection fails,
  the status bar says why, for example "Offline: cannot reach Telegram";
  the reason used to go to a console that a Workbench launch does not
  have.
- Chats hidden from the list stay hidden when the window cannot connect.
  The offline list read the chat cache directly and showed them again.
- Avatars no longer hold the window back on a slow machine. On a 68k below
  the 68040 the first paint shows initials and the avatars are built
  afterwards, one per idle moment, four at a time on screen; elsewhere a
  paint builds them for up to 300 ms and leaves the rest for later. Each
  processed 32x32 avatar is kept next to its JPEG (avatars/*.rgb), so the
  next start skips the decode that cost about four seconds an avatar on a
  stock A1200 and kept its window away for a minute.
- The context menu follows the pointer on a stock A1200. Opening it and
  moving to another item redrew the whole window, about three seconds each
  time, so the highlight trailed far behind and the right item was hard to
  pick. Both now redraw only the menu's own box.
- Typing and menus no longer stall while avatars arrive on a slow machine.
  An avatar is built only after two seconds without input and with no menu
  or popup open, and then only the chat list is redrawn; one full redraw
  follows when all of them are done. On a 68k below the 68040 each avatar
  is built at 20x20, the size the chat list shows, with the JPEG decoded
  at 1/8 (block averages, no IDCT) and 400 colour lookups instead of 1024.
  The nearest-colour search behind avatars, photos and emoji now runs in
  the part of the program the 68k builds compile at -O2, with a table of
  squares instead of multiplications, and picks exactly the same pens. On
  a stock A1200 an avatar took 4.5 s: 2.5 s to decode, 1.6 s for colours.
- Emoji keep their colours on a paletted screen such as a 32- or 64-colour
  AGA Workbench, where the yellow faces came out brown. The emoji artwork
  uses 228 colours, mostly anti-aliased shades, and they were requested
  one by one in palette order until the screen ran out of pens, so the main
  yellow got whatever brown was left. Now the shades are grouped by tint
  and weighed by the pixels they cover; the heaviest groups claim pens of
  their own before the avatars do; and every colour then takes the screen
  pen nearest in tint, read from the real palette, or a checkerboard of two
  pens where that mix comes much closer. With --gui-live-debug the log
  says how many pens the screen had free and what the main colours became.
  Truecolour screens are unchanged.
- Changing the Workbench screen mode or colours no longer stalls while the
  window is open. Intuition must close the Workbench screen for that, and
  could not while our window stayed on it, so the prefs program kept
  asking to close all windows. The window now closes when the system warns
  that the Workbench is about to close, and opens again on the new screen
  when it is back; the chats and the connection stay as they were. When
  another window still holds the reset back (a Shell, for one), the window
  stays closed while the prefs program names it, and opens again once the
  reset has gone through or been cancelled: coming back at once only made
  the prefs program try again and again. The window also closes as soon as
  the warning arrives, without first running a click still queued behind
  it: on a stalled link such a click kept the reset waiting for minutes.
  OS4 and AROS warn through Intuition, MorphOS through its
  screennotify.library. On AROS Intuition says at once when another window
  keeps the Workbench open, so there the window comes straight back. On
  AmigaOS 3 the warning needs screennotify.library from Aminet
  (util/libs/ScreenNotify10) in LIBS:; without it nothing changes, and the
  own screen (Settings > Use own screen) avoids the problem.
- A window dragged down to its smallest size is remembered too. The size
  is saved without the borders, and the floor for a saved size was the
  window's own 320x200 minimum, which the inside of the smallest window
  never reaches.
- A link that has gone dead no longer holds the window for minutes. On
  AmigaOS 3 and 4 opening a connection had no time limit of its own and
  waited for the TCP stack to give up, over a minute (one poll on a stock
  A1200 took 84 s); it now stops after 15 s, or the longer limit a step
  already sets (MorphOS and AROS had one already). Every network wait runs
  in one-second steps, and once it has lasted two seconds a click on the
  close gadget or a Workbench reset warning ends it, so the window closes
  or makes way at once (a Ctrl+C break signal ends it too). When
  polls lose the connection twice or more in a row, the next one waits
  longer, from 5 s doubling up to a minute, which leaves the window usable
  in between.
- Typing in a busy chat on a stock A1200 no longer stalls behind long
  repaints. Laying out the conversation measured each line again at every
  character added, and every measured piece went through a byte-by-byte
  search for emoji first: with one chat open, a repaint on a cycle-exact
  A1200 took 6 s and now takes 0.9 s, with the same line breaks (checked
  against the old way on generated texts). The renderer is also built -O2
  on the 68020 lane, its self-tests passing on a 68020. While typing, a
  repaint asked for by a new message or a typing notice now waits for a
  pause as long as the last repaint took, up to 10 s, instead of 2 s, so a
  short pause no longer hands the keyboard to it. With --gui-live-debug, a
  repaint of a second or more and a key that took a fifth of a second to
  show each leave a line saying how much text was measured and drawn.
- A repaint in a long chat measures only what changed. Each message keeps
  the height worked out for it, with a key of everything that height
  depends on (its text and parts, the column width, the font and the emoji
  setting), so a repaint no longer wraps every loaded message again,
  twice: in a busy group on a stock A1200 that was some 8500 measurements
  for 70 texts drawn. And when someone in the open chat starts or stops
  typing, only the chat header is redrawn; in a busy group that happens
  every few seconds, and each time it cost a whole repaint.
- A window that opens again, after a Workbench reset, from its AppIcon or
  on switching to or from the own screen, now shows what it will do. Its
  first frame was drawn from the window that had closed, and only then
  were the text field and the scroll positions reset: the field still
  looked active and the status bar still said "Type - ENTER sends, ESC
  cancels", yet typing no longer reached the field, and a Q or ESC typed
  into it closed the program. The chat list and the conversation showed
  one scroll position and took clicks for another, so a click could land
  on a different chat or message from the one under the pointer. Now the
  field shows "Write a message..." or the text not yet sent, which ENTER
  picks up again; the status bar shows the usual keys; an emoji picker left
  open is closed; and the open chat stays in view in the list.
- What you type on the login screen (phone number, code, password) sits in
  the middle of its field. With emoji on, a line is as tall as an emoji and
  the text was placed from the top of that taller line, which left it four
  pixels low in the field; it is now centred the way the message field
  already was.
- A message bubble has as much room above its text as below its time, and
  the time sits just under the text. With emoji on, every line is as tall
  as an emoji: the first line started on the bubble's top edge, which left
  small letters a few pixels from it, and the time sat at the foot of
  another emoji-tall row, with a wide empty band above it. The padding now
  takes into account the room the taller line already gives, and the time
  row is as tall as its letters, so bubbles are also shorter with emoji on.
  Without emoji the text no longer touches the top edge either.
- Message times on a machine whose clock nobody set, such as a stock A1200
  or A600 without a battery clock, show the time of day instead of 00:00.
  Times follow the Workbench clock, and such a clock starts on 1 January
  1978: every message older than the last boot fell before that date, which
  the C library turns into midnight. When the clock is further off than any
  time zone could be, the times now come from Telegram's clock with the
  time zone set in the Locale preferences, without summer time.
- On a 16-bit Workbench under AmigaOS 4 the message bubbles, the chat
  column and the text field have their own background colour. The window
  asked for its colours with the default precision, which lets the system
  hand out an existing pen that is merely close, and there the window and
  the surface colours both got the same pen: everything drawn on the
  surface vanished into the window. On a screen with more than 256
  colours, where pens are plentiful, the window's colours, the tints
  behind the initials and the soft corners are now asked for exactly;
  screens with a palette keep sharing pens as before. With
  --gui-live-debug the log names the pens the window, the surface and the
  selection got.

### Added
- "Settings > Show avatars" turns the profile pictures in the chat list and
  the chat header on and off. Off, the coloured initials stay, and nothing
  is downloaded, decoded or matched to the palette for them: on a stock
  A1200 each picture cost over a second, and one kept on another
  datacenter could first cost a minute-long key exchange with it.
  Like the inline photos and the emoji, it starts off on native AGA/ECS/OCS
  screens and on 68k CPUs below a 68040, on elsewhere, and a choice from the
  menu is saved in data/telegram-avatars.txt (one equal to the machine's own
  default is saved as "auto").
- A package for the plain 68000 (A500, A600, A1000, A2000, CDTV): the text
  client alone, built to load in about 1.5 MB, so it runs with about 2 MB
  of free fast RAM. It goes to GitHub and, as TelegramAmiga-68000.lha, to
  Aminet. The first login is made on a faster Amiga or in an emulator, as
  its manual explains, and telegram-auth.bin and the data drawer are then
  copied over. A tester's A600 (68000, 2 MB chip and 4 MB fast, network on
  a PCMCIA card) runs it.

### Changed
- The window quits with Amiga+Q or its close gadget, as Amiga programs do,
  and the status bar now says so, as does the line the program prints in
  the Shell when the window opens. A plain Q quit too while the text field
  was not active, so a message typed before clicking into the field closed
  the program at its first q, and so did ESC one press after the ESC that
  cancels typing; neither quits any longer. On the login screen ESC still
  gives up the login, as the screen says.
- The AROS ARM64 package goes to Aminet too, as TelegramAmiga-ARM64.lha in
  comm/tcp. Aminet's list of architectures has no ARM entry, so its readme
  says "other", as other ARM AROS programs there do, and the file name and
  the Requires line say what it is: AROS aarch64 on a Raspberry Pi 4, 400
  or 5. The 0.0.95 package went up on 2026-10-08 as the first one; from
  the next release on it replaces itself like the other five.

## [0.0.95] - 2026-10-07

### Added
- The text client takes its commands from a script or a redirection
  (`TelegramAmiga <commands ...`) as well as from a console, on every lane.
  WaitForChar() only answers for consoles, so on any other input it always
  said "nothing yet" and a scripted chat never read a line; such input now
  counts as ready, since a read there returns data or the end at once. NIL:
  is left as it was on AmigaOS 3.x, AmigaOS 4 and MorphOS, so a detached
  client does not take an empty input for one that has ended. AROS keeps
  its file handles private, so there a client given NIL: for input reads
  the end at once and says "Input closed." instead of waiting for keys that
  cannot come. This is what let the transfer measurements run on a real
  Vampire without anyone at the keyboard.

- A "Full-size photos" setting in the Settings menu, off by default. With
  it on, the photo viewer opens the largest copy of a picture the decoder
  can read, with no byte cap, and draws it up to the size of the screen,
  at most 1024 pixels on the 68k and 2048 elsewhere instead of 512 and
  768. Save photo as... writes the original, the largest copy Telegram
  keeps (2560 pixels for some uploads), even when it is a progressive JPEG
  the viewer cannot show; when the original is the viewer's copy, one
  download serves both. The big copy is decoded at up to twice the view's
  edge and scaled down block by block, so no full-size frame is ever held:
  on a 68k the price is the longer download and a few megabytes while the
  viewer is open, which is why it is a choice. Each kind of copy has a
  cache file of its own, so switching the setting never shows the other
  kind's picture, and the choice is kept in data/telegram-photos.txt as
  full_size=, which older versions skip. Self-tests check the picks, the
  file names, which copy a save takes, the setting's round trip (also
  through a save of another photo setting) and the decoder's new limit,
  and each fails when the code it covers is broken. Checked on a Vampire
  and on MorphOS in QEMU, where Save photo as... wrote the 2560x1920
  original of a test upload.

### Changed
- SHA-256 works on 32-bit words. Every message the client receives is
  hashed whole to check its message key, so a 32 KB download part costs
  one SHA-256 of 32 KB. The rounds now rename their eight working variables
  instead of moving them, rotate with single instructions and need no masks,
  and whole blocks are hashed straight from the input instead of being
  copied through the context first. On a Vampire a 32 KB hash takes 26 ms
  instead of 30, and a download goes from 191 KB/s to 199: a modest step,
  because the compiler had already done well with the old code. A self-test
  checks the FIPS two-block vector, the new transform against the old one
  on random states and blocks, and a digest taken in one call against the
  same data fed one byte at a time; each part fails when its code is
  broken. The benchmark is now `--mtproto-crypto-bench` and times SHA-256
  too.
- Downloads keep several requests in flight. Every getFile used to wait for
  its reply before the next one went out, and that wait was most of each
  part: 125 of the 150 ms a 64 KB part took on a desktop, and the same order
  of wait on every Amiga. A window of requests now goes out ahead (8, or 4 on
  the 68k and 2 on the low-memory 68000 build), and since Telegram answers
  them out of order about half the time, a chunk that comes early is parked
  in a buffer and written when its turn comes. On a desktop a 4 MB file now
  comes in 1.8 s instead of 8.6 with a window of 4, and in 0.85 s with 8.
  On a Vampire, from the text client, it doubles: 97 KB/s before, 191 with
  the 68k's window of 4, and the wait for Telegram fell from 147 ms of each
  32 KB part to 1. On a real MorphOS machine, from the text client, a 4 MB
  file comes in at 1.35 to 1.6 MB/s: a 64 KB part takes about 37 ms, nearly
  all of it reading the stream, where in September 88 ms of a part went on
  waiting for Telegram.
  Two things changed underneath. The wait for a reply accepts any of the
  requests out, and lets through the acknowledgements the server sends on
  their own when several are pending. And the client's message ids no
  longer step back when the reply to an older request arrives: each message
  from the server used to set the last id, so the next message could reuse
  one and Telegram refused it. A self-test checks the parking order, that a
  reset gives every buffer back, and the ids; each check fails when the code
  it covers is broken.
- Uploads keep several parts in flight too, with the same window as
  downloads. Every saveFilePart used to wait for its acknowledgement before
  the next part went out. Telegram may confirm the parts in any order and a
  part can be sent twice at no cost, so nothing is parked here: the client
  only remembers which parts are still unconfirmed. After anything unusual
  it closes the connection, goes back to the lowest of them, and sends the
  next part the old way, alone, before the window opens again; the first
  part of every upload goes that way too, to open the connection. On a
  desktop a 4 MB file goes up at 4.75 MB/s instead of 776 KB/s, and a file
  over 10 MB (saveBigFilePart) at 4.6 MB/s. On a Vampire, from the text
  client, 2 MB go up at 213 KB/s instead of 112. Every test file was
  downloaded back and compared with the original. There the time of a
  32 KB part is now the CPU's: 67 ms of encryption and about as much for
  the TCP/IP stack, which runs on the same processor. On MorphOS, from
  the text client, 4 MB go up at 530 to 590 KB/s, against 210 KB/s with
  one part at a time in September, and the file downloaded back matched
  the original. Socket buffers of 64 and 128 KB, in place of the 32 KB
  Roadshow gives, changed nothing that stood out from the network's own
  swings, and 128 KB on MorphOS (32 KB out and 64 KB in by default) did
  no better, so the stacks keep their sizes.
  A self-test checks acknowledgements taken out of order and a rewind to
  the right place in the file; each check fails when the code it covers is
  broken.
- A first start no longer waits for the key exchange with the datacenter
  that keeps the pictures. A profile picture lives on its owner's
  datacenter, and the first time the client needs one from a datacenter
  other than its own it must agree a key with it: on a 14 MHz 68030 that
  was 74 of the 89 seconds before the window appeared. The exchange no
  longer runs while a chat opens. The window comes up, or the chat just
  chosen shows, then the status line says "Setting up pictures, once: may
  take a minute" and the exchange runs; the picture appears when it is
  through. It still holds the window while it runs, as the login does,
  but only once per datacenter, since the key is kept. Under WinUAE, on
  that 68030, a cold start had its window up after 14 s instead of 89,
  and the exchange then took 41 s with the faster pq split. A self-test
  checks which datacenter is left waiting and that nothing is offered
  without a session, and fails when that check is broken.
- The text client no longer prints a placeholder for an emoji it has no
  emoticon for. Such an emoji is left out together with the space before
  it, as the GUI already did, so "ciao <emoji> mondo" reads "ciao mondo";
  a message of nothing but such emoji shows "(emoji)" rather than an empty
  line. The common emoji keep their emoticons (":)", "<3", "(y)"), letters
  of other alphabets still show as "?" so a word does not vanish, and both
  clients learn a few more symbols: the euro becomes "EUR", a bullet the
  middle dot, "TM", "!!" and "!?" their plain forms, the play and back
  triangles "> " and "<", typographic spaces a space, and the invisible
  parts of keycap digits, subdivision flags and combining accents drop
  out instead of showing as "?". The console's text path is now compiled
  in the host build too, and a self-test runs it on twelve cases; dropping
  the rule that a left-out emoji takes its space fails it.
- Neither window opens when a transfer runs on the chat's own connection,
  which happens when the separate file connection cannot open. Between two
  steps of a transfer the GUI reads that connection for new messages, and
  it would take the replies still on their way.
- The program calls itself Unofficial Telegram Amiga, and says what it is.
  Telegram's API terms let an app's title carry the word Telegram only after
  "Unofficial" (2.3), and ask every client to tell its users that it uses
  the Telegram API and is part of the Telegram ecosystem (2.2). The title
  changes in the window, on the screen, in About, on the login screen and in
  the text client, all from one definition, which is also how the platform
  code finds the console window again. The login screen, About, the manuals,
  the README and the readme of every channel carry the sentence the terms
  ask for, and the channel listings start their description with
  "Unofficial". File and package names do not change: TelegramAmiga,
  TelegramAmiga.lha and the drawers are names, not the title, and renaming
  them would break updates.
- AES works a column at a time. Every byte that crosses the connection
  goes through AES-256 in IGE mode, and the client did it one byte at a
  time: SubBytes, ShiftRows and MixColumns as three passes over the state
  in every round, which cost a Vampire 155 ms to decrypt a single 32 KB
  download part. A round is now sixteen lookups in tables of 32-bit words
  and a few XORs per block, with decryption through the equivalent inverse
  cipher; the tables (8 KB) are built from the S-box when first needed. On
  a Vampire a 32 KB part now takes 34 ms to decrypt instead of 128, and 39
  ms to encrypt instead of 183. A self-test checks the new code against
  the FIPS-197 vector and against the byte form on random keys, IVs and
  lengths in both directions, and fails when either direction is broken.
  `--mtproto-crypto-bench` reports the cost per 32 KB part on the machine
  it runs on, and a build with the self-tests also times the byte form
  for comparison.
- The text client writes a message up to Telegram's own limit, 4096
  characters. Its line stopped at 511 without a word, so a longer text or
  a paste lost its end, and the line it sent was echoed into the
  transcript cut at 500. The line now holds 4096 characters, the
  composer's three rows show the part around the cursor, the echo wraps
  onto as many lines as the message needs, and when the line is full the
  client says once that 4096 is the most one message holds. Recall with
  the arrow keys keeps lines up to 511 characters and leaves longer ones
  out, rather than recall them cut short for Enter to send as if whole.
  The sendMessage buffers are sized for the longer of the two composers,
  two bytes a character once Latin-1 becomes UTF-8. On the host, with the
  Amiga's Latin-1 text path, a 4096-character line of accented letters
  (7888 bytes of UTF-8) went to Saved Messages and Telegram kept it whole.
  A self-test lays out a 4000-character line in the composer and fails
  with the old 640-byte buffer.
- On AmigaOS 3.x the JPEG decoder, the image scaling around it and inflate
  are built at -O2. The 68k lane builds at -O0, since this compiler has
  miscompiled the program at higher levels before, and only code the
  self-tests prove correct goes faster. These three now do: on a stock
  A1200 (68EC020, cycle-exact under WinUAE) an avatar decodes in 0.93 s
  instead of 2.39, a 640x480 photo is scaled into a message in 8.9 s
  instead of 20.9, a bilinear upscale takes 3.1 s instead of 9.3, and
  inflating a 9 KB answer 146 ms instead of 366, every result identical
  byte for byte. The TL reader gained 3% and stays at -O0, being on the
  network path as well, and the plain-68000 build keeps all three at -O0
  until it is measured on a 68000. `--media-bench <drawer>` times this
  work on any machine, on three files scripts/make-media-bench.py makes,
  and prints a checksum of each result. A self-test now inflates a
  stored, a fixed and a dynamic deflate block, and fails when the branch
  of the inflater for any of them is broken; it passes, with the others,
  on the emulated 68020.
- On the 68k a photo reaches a truecolor screen 16 rows per cybergraphics
  call instead of 8, as on the other lines, halving the calls for 12 KB
  more of staging buffer. It was meant for a tail of slow slices under
  AfA_OS; measured there, the tail stayed, and the log showed its real
  causes (the viewer's cache write and the cost of a full repaint under
  AfA), now in the roadmap.

### Fixed
- The drawer icon of the AmigaOS 3.x packages looked like a cloud of stray
  pixels where the Workbench draws the four-colour image an icon carries
  besides its colour one, as AmigaOS 3.0 and 3.1 do; a stock A1200 showed
  it so. That image was made from the shaded drawer of the colour icon by
  error diffusion in the four Workbench pens, which suits the flat program icon
  but turns soft gradients into scattered dots. It is now drawn with a
  black outline, brightness levels and a regular 2x2 texture, and no
  longer keeps the faint dots of the selected state's glow. The colour
  image is Carlo's as before, and the program icons do not change.
- Two-step verification can now finish on a slow 68k. Checking the
  password derives a key with PBKDF2, 100000 rounds of SHA-512: 54 s on a
  Vampire, 27 minutes on a 14 MHz 68030 under WinUAE, and 31 on a stock
  A1200 emulated cycle-exact (68EC020, 8 MB of fast memory), where the
  challenge Telegram hands out with account.getPassword had expired long
  before the end, as had the idle connection. The password could never be
  checked; a field report saw exactly that, with no error at the end. The
  proof is now made in two steps. Everything that depends only on the
  password and the account's salts comes first, with the connection
  closed and the session saved: the derivation, g^a and g^x. Then the
  client connects again, asks for a fresh challenge and finishes with the
  one exponentiation that needs it, about a second on a Vampire and half a
  minute on that 68030, before it sends auth.checkPassword. If the salts
  changed in between, the password was changed elsewhere, and the client
  says so. The text client's warning no longer tells slow machines to
  turn Two-Step Verification off. A self-test checks the new code against
  the values the single-step code computed, that a proof prepared with one
  challenge and finished with another is the one the second alone gives,
  and that a changed salt is caught; each check fails when the code it
  covers is broken, and the test passes on the host and on a Vampire. A
  real login with Two-Step Verification then went through on a stock
  A1200, from the text client, in 35 minutes. The manuals no longer send
  such accounts to a faster machine, or tell them to turn Two-Step
  Verification off.
- A key exchange could fail on a slow 68k before it had really begun. It
  opens with pq, a product of two primes below 2^32 that the client must
  split before it can answer, and the client split it with 64-bit
  arithmetic made of shifts and additions and a division bit by bit at
  every step, in a file the 68k builds without optimisation. On a 14 MHz
  68030 that took minutes, and Telegram closed the connection first: under
  WinUAE the exchange a cold start makes with the datacenter of the
  pictures failed that way after 138 s, where the same start on the 23rd
  of September had got through in 74 s with kinder numbers. The split now
  runs on 32-bit words in Montgomery form, four 32x32 products and no
  division per multiplication, with the processor's own 64-bit multiply
  where it has one (68020, 030, 040 and the 68080), in a file built with
  -O2. It takes 6.5 s on average on that 68030, and on a Vampire 0.29 s
  instead of 7.1. The steps and the factor found are exactly those of the
  old code, which stays in builds with self-tests as the reference: the
  self-test compares the two on eight numbers of Telegram's size with
  three constants each, on a 68k a second time through the 16-bit products
  the 68060 and the 68000 use, and fails when either path is broken. A
  walk that could go on for ever after a wrong product now stops after one
  batch. The login's own key exchange runs the same code.
- When an upload gave up on a part, the reason it reported ("part N of M"
  and what went wrong) could run one byte past its 64-byte buffer, with a
  file of a thousand parts or more and a long enough reason. It is now cut
  to fit.
- A photo or file sent with a long caption no longer fails once it has
  gone up. The sendMedia that attaches the uploaded parts was built in 512
  bytes, which left a caption from about 140 to 420 bytes, depending on the
  file name; with a longer one, from the GUI's send dialog or from /photo
  in the text client, it failed to build after every part had been sent,
  and the transfer ended as failed. It now has room for the longest
  caption and file name. The caption itself held 1024 bytes, which
  Telegram's limit of 1024 characters fills only in plain ASCII; it now
  holds 1024 characters as UTF-8. The text client, whose line now reaches
  4096 characters, says before uploading when a caption is longer than
  Telegram takes. A self-test builds the three kinds of sendMedia with the
  longest caption and file name and, where the text is Latin-1, converts
  1024 accented characters into the caption; each part fails with the old
  size.
- A long message that arrives is no longer cut inside a letter, and a cut
  one says so. Its text comes in UTF-8 and was kept in 4096 bytes, which
  hold Telegram's 4096 characters only in plain ASCII: accented letters
  and emoji take two bytes or more, so a long Italian message could lose
  its last words. The cut fell wherever the 4096th byte was, often in the
  middle of a letter, which then showed as a stray A with a tilde at the
  end. The text now has 8 KB on every lane, enough for 4096 characters of
  two bytes: 528 KB more memory on the PowerPC and AROS lanes, 272 KB on
  the 68k, and the low-memory 68000 build keeps its 2 KB. Every string the
  client reads, names and the previews of pushed messages included, is
  now cut between characters, and a message that does not fit ends with
  " [...]", its bold, italic and code kept inside the part shown. On the
  host a 4096-character message of accented letters (7888 bytes) came
  back whole with 8 KB, and with 4 KB as its first 2112 characters and
  " [...]". Self-tests cut a string, a long styled message, a styled text
  that overflows and a pushed preview; each fails when the code it covers
  is taken out.
- A text of several lines pasted into the text client no longer goes out
  as one message a line. Every line break of the paste reached the client
  as the Return key. A break with more of the text already waiting behind
  it now stays in the message as a line break, shown in the composer as a
  pilcrow, and the transcript echoes each line on its own; Return itself
  still sends, and so does the break that ends a paste, with nothing
  behind it. A CR LF pair counts as one break. This holds for the message
  line of an interactive console only: the lines of a script stay lines,
  and so do the short prompts. On the host, three pasted lines went to
  Saved Messages as one message with its two line breaks; there the raw
  console now leaves Return as a CR, the way an Amiga console sends it, so
  the same path runs. A self-test checks that a break takes one cell in
  the composer and fails when it does not.
- On AROS the Shell that started the client no longer prints its colour
  codes as text afterwards ("[42m[31m9." instead of a coloured prompt).
  The client turns its output buffering off at start, and on AROS the C
  library does that on the Shell's own console handle, so the change
  outlived the program: the Shell then wrote its prompt a character at a
  time, and the console dropped each lone ESC and printed the rest. On
  the way out the client now gives the handle back the line buffering
  dos.library opens a console with. Seen on the i386 VM after the window
  closed, and gone with the fix there and on the ARM VM; the same Shell
  came back to colour.
- Photos keep their colours after the window comes back from an iconify
  or from a switch to its own screen and back. Each time the window
  closes it gives back cybergraphics.library, and a flag meant to try
  opening it once per window stayed set, so the window that opened next
  never tried again and drew every photo through palette pens, on a
  truecolor screen too. A debug log on MorphOS showed it: the first
  window replayed photos in RGB, the window after the switch used pens
  on the same 32-bit screen. The flag now goes back with the library,
  and on a real MorphOS machine the photos kept their colours through
  both. Present since true-colour photos came to AmigaOS 3.x RTG in
  0.0.9.
- Save photo as... works before anything has been downloaded. Its
  requester opens in the download drawer, and only a file download made
  that drawer, so on a fresh install the first save failed with "Could not
  save that photo". The client now makes the drawer, with its icon, before
  the requester opens, as a download does. Found under MorphOS in QEMU
  while saving the original of a 2560x1920 test photo; with the drawer in
  place the saved file was the 2560x1920 JPEG Telegram keeps. Present
  since Save photo as... came in August.

## [0.0.94] - 2026-09-25

### Added
- A sixth package: AROS on ARM64 (aarch64, ABIv1), for the Raspberry Pi 4,
  400 and 5 running the native AROS image. It is built from the same commit
  as the other five, on the same bench as the x86_64 lane, and it ships on
  GitHub and on The AROS Archives (Aminet has no ARM64 entry to give it).
  The lane started as a community port; this release is the first the
  client's own build carries, after a full round on a Raspberry Pi 400:
  login, chats, history, photos, documents and a download, with the chat
  list, the seed and the window geometry surviving the card's FAT handler.
- Our icon, optimised by Carlo Spadoni, one set per platform, plus an icon
  for the drawer itself, which had none: a standard drawer with our design
  on it. AmigaOS 4, MorphOS and AROS get his files as he made them, in the
  format each system reads natively (an ARGB colour icon, PNG icons with
  the launcher fields written into them). AmigaOS 3.x cannot read PNG
  icons, so its set becomes AmigaOS 3.5 colour icons of 256 colours: the
  drawer is his 3.x drawer, the program his 64 pixel version shrunk to the
  size of the 3.x set, which keeps its rim clean
  on a real Workbench. The antialiased rim is blended over the Workbench
  grey and the drawing is also carried with its alpha, which the
  icon.library AmiKit ships draws over any backdrop; a planar image in the
  four Workbench pens covers 3.1. Every program icon keeps what the self-launch
  needs: a project icon whose default tool is the binary, with a 1 MB stack
  (384 KB on the 68000 build). The credit is in the About box, the readme
  and the manuals, and the artwork as delivered is kept in the repository.

### Fixed
- A download no longer makes the window flash. Every new percentage used to
  repaint the whole window, and the full paint draws the inline photos
  straight onto it after copying the rest, so on a Vampire the photos in
  view vanished and came back several times a second and the window was hard
  to use while a file came in. The progress now repaints the status bar
  alone, copied from the off-screen buffer as one strip; with a menu open it
  still falls back to the full paint. It also gives a Vampire back the 260
  ms each 32 KB part spent repainting.
- AROS ARM executables load directly after `make`, without a manual relink.
  GCC 6.5 defaults to COMMON symbols for uninitialized globals, which the
  AROS relocatable ELF loader rejects. The ARM build now enforces
  `-fno-common`, and the shared emoji geometry value is explicitly initialized.
- The GUI self-tests run on AROS ARM, and the live window there starts with
  the stack it was promised. On a 64-bit build the model the window paints
  from is over half a megabyte, and the client kept a copy of it in the
  frame of the routine that runs everything, under the live window and under
  every self-test alike: with the two GUI self-tests, which held copies of
  their own, that overran the 1 MB AmigaOS stack by a hundred kilobytes, and
  each test went silent after its bootstrap lines, its first line of output
  landing in whatever memory sat below the stack. Reproduced in the AROS ARM
  machine under QEMU, with a probe that reports the task's stack bounds (a
  full megabyte, so the frames were at fault, not the Shell's Stack command).
  The four users of that model now share one object off the stack, and every
  self-test block borrows one scratch copy per file instead of keeping its
  own, so the frames fall from 584 KB to 25 KB in the runner and to under
  10 KB in the tests, and the 68k package pays nothing new for it. Both GUI
  self-tests now pass on AROS ARM with the same output as on the host.
- Chats open again on AROS ARM, and on any FAT volume under AROS. The chat
  list is saved back whenever an unread count changes, and that save
  rewrote the file in place: on the AROS FAT handler (its issue 161, the
  same bug that ate the saved login in 0.0.93) a file rewritten in place
  reads back empty, so from the first save on every chat you opened was "not
  found" in a list you were looking at. It reached us from a Raspberry Pi
  400 and was reproduced in an AROS ARM machine under QEMU with four small
  probes: the C library reads and writes correctly, appends and renames are
  fine, only the in-place rewrite is broken. Every file the client replaces
  now goes through one door that deletes and recreates it: the chat list,
  the random seed (a Raspberry Pi 400 card came back with it at zero bytes),
  the avatar store, the window geometry, the recent emoji, downloads to a
  name that exists, and every temporary the client writes before a rename.
  The chat-list line is also read by one hand-written reader instead of
  five scanf formats, so whatever the sidebar lists, the lookup finds.
- A link Telegram already knew gets its preview on the message just sent, in
  Saved Messages, groups and channels too. When the page was in Telegram's
  cache the preview came back inside the answer to the send itself, and no
  updateWebPage followed; the short answer of a private chat was read, but
  the full Updates the other chats return kept only a pending id, so the
  preview waited for the next reload of the history. Seen on AROS x86_64
  during the 0.0.93 round. The TUI prints the lines under its sent marker.
- A saved login survives a restart on a FAT volume. Rewriting a file that
  already exists there reported success from every call and still left zero
  bytes behind, so the client wrote its session, said nothing, and asked for
  the phone number again on the next run. The fault is in the system, not in
  this client: AROS carries it as an open bug of its FAT handler, with a
  reproducer that involves no Telegram at all. Until that is fixed, files are
  deleted before they are created, which commits reliably, and a write is
  flushed while the file is still open so a failure is reported where it
  happens. It reached us from a Raspberry Pi, where bohunamiga tracked it down
  and proposed the workaround; the same code runs everywhere, so a drawer kept
  on a FAT stick or card is covered on every platform.
- Letters outside Latin-1 no longer disappear. Text is one byte per character
  because that is what an Amiga font draws, and a codepoint with no Latin-1
  shape rendered as nothing, so a Polish name arrived with holes where its own
  letters were, reported from the field on AROS ARM. Latin Extended-A now
  folds to the base letter: a reader gets "Czesc" instead of "Cze", the two
  ligatures widen to two letters, and the four Romanian letters with a comma
  below come along. Accents that Latin-1 already has are untouched, and the
  wire is unchanged: what goes out has always been UTF-8. The fold is a
  fallback and not a translation. Drawing the real letters needs a second
  codepage on the systems whose font has them, which is in the roadmap.

### Changed
- The word in front of the version comes from one place. Everything that
  prints "alpha 0.0.94" reads it from the version header, the packaging and
  the release check included: three components means an alpha, two mean the
  beta numbering. The beta starts at 0.1 and not at 0.1.0,
  because an AmigaOS version cookie is two integers and every release so far
  has read as plain "0.0" to the system. This is so that the day the number
  loses a dot, nothing is left saying alpha by accident.
- The debug log says which font the window drew with, next to its size. The
  window takes whatever face the screen hands it, and which face that is
  decides what a name written in Polish or Czech can look like at all, so it
  belongs in the line rather than in a guess from a screenshot.
- The About box credits the contributor who took the build to AROS on ARM,
  next to the one already there.

## [0.0.93] - 2026-09-12

### Added
- When the code Telegram delivers inside its app does not show up, the
  login screen offers the other route Telegram proposes for it, usually
  an SMS: press S once the wait it asks for has passed. The text client
  takes S at its code prompt too. The route and the wait were already in
  Telegram's answer and were being thrown away; the debug log now records
  both next to the delivery type.
- A paperclip at the left of the composer opens the attachment requester.
  JPEG and PNG attachments offer Photo, File or Cancel, with the existing
  caption dialog; other attachments follow the file upload path. It remains
  available when emoji and inline photos are disabled.
- "Settings > Enable emoji" switches the picker, composer button and graphical
  emoji on or off. With it off, messages keep their text emoticons and the
  composer keeps any emoji already entered. The choice is saved separately
  from photos. Like inline photos, emoji start off on native AGA/ECS/OCS
  screens or a 68k CPU below 68040; both need a 68040 or faster and an
  RTG screen to start on. Explicit on/off choices override the defaults.
- A link preview that Telegram finishes later appears in the open chat by
  itself, including on a link just sent from this client. The title and
  description update the existing message; its picture uses the same Inline
  photos setting and bounded pipeline. The text client's cached transcript
  gains the preview too.
- Emoji can be sent. "Insert emoji..." in the Telegram menu (Amiga+E) opens a
  panel above the composer: the recently used ones first, then the 109 emoji
  this client already reads back as text emoticons, in a grid walked with the
  arrow keys or clicked. ENTER inserts one at the caret and keeps the panel
  open, ESC closes it, and the recent row survives between runs. Inside the
  composer an emoji is drawn as a picture at least 16 pixels high, is
  edited and stepped over as one character, and goes out as its real Unicode
  codepoint. The pictures are Noto Emoji glyphs reduced to 16 pixels, shipped
  under the SIL Open Font License; see third_party/noto-emoji. A smiley
  button between the input and Send opens the same panel with the mouse,
  centred vertically on the visible input box even with a small font.
- Received emoji show as pictures too, the same ones the picker offers. Small
  OS3 fonts such as Topaz 8 keep their size while the layout reserves a cell
  of at least 16 pixels for a readable emoji, with matching row spacing and
  caret positioning. Turning emoji off restores compact text rows and text
  emoticons. Clipboard text keeps the emoticon representation.
- A PNG goes out as a photo. The photo gate now reads the file's own bytes
  rather than its name: a JPEG is walked through its first scan as before, a
  PNG through its chunks to IEND, so a truncated file of either kind is
  refused before a single part is uploaded. Telegram's photo limits, width
  plus height at most 10000 and at most 20 to 1, are checked from the header
  for the same reason, and the server's own refusals now come back in words
  instead of an RPC name. The menu requester, the drop target and the text
  client's /photo all take .png alongside .jpg.
- A build file for AROS aarch64 (ARM64), aimed at the cross-toolchain
  used for AROS on the Raspberry Pi. The client needs no external SSL
  library, so the port is only a matter of the build recipe. That lane is
  not part of a release and is not validated yet: it builds and the login
  goes through, while the session file it leaves behind is still being
  looked at. Contributed by bohunamiga (PR #16).

### Fixed
- A new login gets its code again. Telegram had stopped delivering the
  in-app login code to this client: it accepted the request, said the code
  was on its way inside the app, and nothing ever reached the phone, on more
  than one account and with more than one api key. The connection now
  declares its system language as a full locale, en-US, instead of a bare
  en, the change other third-party clients found to bring the codes back;
  on a number where two requests in half an hour had produced nothing, the
  first one after it arrived. The same setting had worked since the first
  release and nobody had reported a problem with it: what changed was how
  Telegram treats it. Logins that were already saved were never affected.
- The login screen no longer promises a code Telegram is not sending. One
  delivery answer means "add and verify a login email first", and it used to
  read like any other, so a first user waited for a message that could never
  arrive. That case now says what the account needs, and a delivery type this
  build does not recognise says so instead of pretending, with its number in
  the console and in the debug log. The log also records the delivery route
  and the digit count next to "send_code done", so a login that receives
  nothing can be diagnosed from the log alone. The delivery line on the
  code screen no longer cuts "phone" short.
- Clicking URL text keeps the pointer aligned with literal characters such
  as underscores and tildes, including below a link preview. Wrapped URLs
  keep their complete text and link styling across lines. Clicking the
  preview picture still opens the image viewer.
- Opening a photo's context menu or the Send photo dialog no longer freezes
  AfAOS while drawing its labels. Popup areas are copied from the completed
  buffer after photo replay, so menus, mentions and emoji stay above pictures
  during full repaints, refreshes and caret updates. The photo dialog also
  uses the compatible bitmap text and matching caption/button metrics.
- Toggling emoji no longer resizes avatars in the chat list or header.
  The search field, chat rows and open-chat header keep their compact native
  font dimensions too, with centred text and avatars, including initials.
  Names and previews still fit graphical emoji; clicks, scrolling and row
  reordering follow the same compact layout.
- Composer text, caret and selection use the font's real baseline, correcting
  the low text position with taller MorphOS fonts. The Send label stays
  centred when the composer wraps onto several lines.
- "Save photo as..." suggests .png for PNG bytes and .jpg for JPEG bytes,
  regardless of the internal cache name. An uncached image is fetched before
  the requester opens, then copied without conversion. Photos re-encoded by
  Telegram keep the received format; sending as File preserves the original.
- The automatic inline-photo default checks the screen's actual bitmap.
  Having cybergraphics.library installed no longer makes an AGA/ECS/OCS
  screen count as RTG. Emoji use the same check, including on classic OS4.

## [0.0.92] - 2026-09-04

### Added
- Links get their preview. A pasted link showed as the bare URL, because the
  preview the server had already built for it was skipped whole; the bubble
  now carries the site and page title on one line and the first line of the
  description under it. When the preview comes with a picture, that picture
  goes through the same bounded photo pipeline as any other and obeys the
  same Inline photos setting. A preview the server is still fetching stays
  silent rather than guessing.
- Videos show a frame. A document carries the same thumbnail vector a photo's
  sizes come from, so the still goes through the bounded inline pipeline
  unchanged: same disk cache, same pacing, same Inline photos setting, and
  nothing new to download twice. The clip keeps its length and size beside
  the frame, because those are not in the frame. Stickers do not get a
  picture: the thumbnail Telegram serves for one is WEBP, which this client
  has no decoder for, so it is not fetched at all and the bubble keeps the
  sticker's emoji. With inline photos switched off the marker now says what
  the thing is rather than "[Photo]", and it still opens the viewer when
  clicked.
- The transcript says what an attachment is instead of what it is called. A
  sticker shows the emoji it stands for, a clip its length and its shape, a
  voice note its duration. Music keeps its filename, which is how you know
  which track it is, and a plain file is unchanged.
- The login panel says where Telegram sent the code. With another device
  signed in the code arrives inside Telegram itself, not by SMS, and a first
  user waited for a message that was never coming. The window now says which
  it was, and the digit count when the server gives one. The manuals say it
  too, on the first-start page.

### Fixed
- On MorphOS a photo no longer paints over a popup. The direct photo replay
  writes into the window after the buffer is blitted, which put pictures on
  top of the context menu, the mention list and the emoji panel; the popups
  are now painted once more after the replay, straight onto the window.
- A bubble no longer holds space open for a picture the client has given up
  on. Once every size of an image has been fetched and refused, which is what
  an undecodable format looks like from here, the message falls back to its
  text instead of showing an empty frame that no later paint will ever fill.
- A downloaded Amiga program comes out runnable. The executable bit is set
  from the file's own magic bytes rather than its name, on the completed
  download only, and the other protection bits survive. Both loadable
  families count: HUNK for classic 68k programs and ELF for AmigaOS 4,
  MorphOS and AROS ones, which the first cut had missed. Reported with the
  polarity warning that saved a round: on Amiga those bits are active low.
- A long message goes out. The send query was built into a 512 byte buffer,
  so anything past roughly 460 characters failed to build and the client
  quietly refused to send it. Both send paths now size that buffer from the
  composer. Pasting more than the composer holds also used to truncate in
  silence while still reporting success; it now says how much landed.
- A symbol with no Latin-1 shape no longer leaves a hole. It renders as
  nothing, and the space that introduced it stayed behind, so a line read
  with a gap in the middle. The space now leaves with the symbol. Modifiers
  are exempt, since they attach to the character before them.

## [0.0.91] - 2026-08-27

### Added
- Sending a photo now opens its own dialog instead of a bare requester: the
  file's name and size, a caption line already holding whatever was in the
  composer, and Photo, File and Cancel as explicit choices. ENTER sends,
  ESC cancels, and the draft only leaves the composer once the send starts.
  The same dialog serves the menu, the file requester and a Workbench drop.
- Photos can carry a caption. It rides the sendMedia of the photo and of the
  document fallback used above 10 MiB alike, converted from the platform
  charset to UTF-8, so accented text arrives intact. The text client takes
  it as `/photo <path> [caption]`.
- The chat header shows the open chat's avatar beside its name, drawn like
  its sidebar row, with the coloured initials as the fallback.
- About names where the project lives, so a user who wants to report
  something or fetch a newer build has the address in front of them.

### Changed
- Consecutive messages from the same sender no longer repeat the name: a run
  shows it once, the way the desktop client groups a busy conversation, which
  also buys back vertical space on a small screen.
- The round chrome of the desktop client: avatars and the unread badges are
  circles and pills, the jump-to-newest button is a disc, and message bubbles
  have their corners clipped. On screens that afford exact colours the edge
  carries a one-pixel blend ring, which is the anti-aliasing hard-edged
  hardware can do; paletted screens keep their crisp edges.
- Every Amiga lane now ships without the offline self-tests, which CI runs on
  the host binary instead. The binaries lose about 15 per cent: 110 KB on
  AmigaOS 3, 136 on MorphOS, 178 on AmigaOS 4, 128 on AROS. Field diagnostics
  are still compiled in everywhere, and a stripped build says so plainly when
  a self-test flag is used.
- Background photo work can no longer be starved for good by a busy event
  loop on 68k: after a bounded number of deferred turns it proceeds anyway,
  the same valve the other lanes already had.

### Fixed
- Text that sits inside something now sits in the middle of it. The caret
  covers the glyph cell instead of floating above it, the reply strip centres
  its text and clears the composer by a few pixels, the unread counts centre
  in their badge, and the avatar initials centre in their circle. All four
  were the same mistake, a baseline guessed from the line height, and all four
  grew worse the taller the font, which is why MorphOS showed them first.
- A photo whose cache entry vanishes after a successful write is now reported
  as the failure it is, instead of being fetched again on every repaint
  forever. A tired or full volume can do this, and the loop hid it.
- The plain-68000 build pauses briefly between the rounds of the initial
  chat-list download, so a PCMCIA network card gets breathing room instead of
  a continuous burst.

## [0.0.9] - 2026-08-07

### Added
- The full-screen TUI now word-wraps transcript messages on narrow consoles,
  with indented continuation lines and hard breaks for overlong words. Its
  composer grows from one to three screen rows before reverting to a bounded
  tail view, while scrollback continues to move by logical messages.
- Photo messages now offer `Save photo as...` from their context menu whether
  inline display is enabled or not. The fixed-size viewer exposes the same
  action on the `S` key; both use a save requester, prefer the best cached
  original JPEG, fetch the viewer-size JPEG on demand when necessary and ask
  before replacing an existing file.
- `Settings` now includes a persistent photo-cache limit (10, 50 or 200 MiB,
  or Unlimited; default 50 MiB) and a confirmed `Clear photo cache` action.
  The client catalogs `photos/` incrementally during idle time, prunes the
  oldest files without evicting photos currently on screen, and never touches
  the separate avatar cache.
- Photo messages now use Telegram's embedded stripped thumbnail as an instant
  blurred preview while the bounded network image is fetched and refined. The
  tiny preview is cached separately, works in the transcript and viewer, and
  does not start background work when inline photos are disabled.
- The Telegram menu now groups persistent preferences under `Settings`:
  download drawer, inline photos and `Photo dithering` with Full, Light and
  Off levels. Each change is written immediately and restored at next start.
- Clicking a photo, including the `[Photo]` label while inline photos are
  disabled, now opens one reusable fixed-size viewer window. It requests a
  larger bounded Telegram image, keeps a separate `-l.jpg` disk cache and
  reveals the JPEG progressively without evicting transcript photo slots.
- The GUI now has a persistent `Settings > Inline photos` toggle. It defaults
  to on except on AmigaOS 3 systems without RTG or with a CPU below a 68040;
  every explicit choice wins over the hardware default. Disabling it restores
  lightweight `[Photo]` bubbles without background photo fetch or decode work.
- A message can now be forwarded to Saved Messages from its GUI context menu.
  The TUI provides `/forward` for the latest message and `/forward <id>` for an
  explicit Telegram message ID. Forwarding uses the layer-214
  `messages.forwardMessages` method and reports Telegram RPC failures by name.
- The GUI's `Forward to...` action now reuses the local-first chat search as a
  destination picker, including browse and online results. The TUI provides
  `/forwardto <chat-number> [message-id]` for the same peer-to-peer operation.
- Photo messages now render inline in GUI bubbles. The client selects a bounded
  Telegram thumbnail for each platform, downloads it incrementally through the
  existing multi-DC file channel, and reuses the on-disk `photos/` cache on
  later paints and runs. Text-only and failed-download fallbacks remain usable.
- JPEG files can now be sent as Telegram photos from the GUI, Workbench drop or
  the TUI `/photo` command. The existing non-blocking upload engine is reused;
  photos above 10 MiB are sent as documents with explicit status feedback.

### Changed
- AmigaOS 3 chooses the first-run `Inline photos` default from the active
  screen and CPU: it starts disabled without RTG or below a 68040. This
  automatic value is never written to disk, so hardware upgrades are detected;
  an explicit user toggle remains persistent in either direction.
- AmigaOS 3.x now discovers `cybergraphics.library` at runtime and sends
  inline-photo and viewer RGB888 rows directly to compatible true-colour RTG
  screens. AGA and systems without a validated CyberGraphX target keep the
  existing zero-dependency pen-grid renderer.
- Photo decode and canonical-cache reads now size their idle slices from
  measured execution time instead of a fixed CPU-family assumption. Slow 68k
  machines retain the conservative floor, while fast 68k accelerators ramp up
  toward a roughly 120 ms work budget and use a short wake cadence until the
  visible photo queue is drained.
- JPEG decode, canonical-cache reads and photo replay now keep independent
  measured budgets. Slow palette mapping can no longer throttle entropy decode
  on accelerated 68k systems, and diagnostics identify the cost centre for
  every pacing adjustment.
- Non-68k photo scheduling now starts bounded background work without waiting
  behind a continuous pointer-event stream, advances larger JPEG and palette
  slices, and loads normal canonical RGB frames in about two chunks. The
  conservative m68k pacing remains unchanged.
- Final canonical photo frames are now cached atomically as versioned RGB888
  files beside their JPEGs. Reopening a viewed chat can load the exact pixels
  in bounded idle chunks without decoding JPEG again; corrupt or stale cache
  entries are discarded and rebuilt automatically.
- Non-68k targets now select an approximately 800-pixel inline Telegram source
  within a 1 MiB cap. Final-pass upscales use bilinear filtering, while coarse
  preview passes and ordinary downscales retain the bounded fast path.
- MorphOS RTG screens now keep photos in RGB888 and replay them directly to the
  CyberGraphX window after the off-screen frame blit when its friend bitmap is
  not a CGX target. The runtime-checked pen-grid fallback remains available for
  paletted screens and incompatible drivers.
- Live resize now paints only the window background while intermediate sizes
  are arriving. On AfA_OS it also clears the current client area at the first
  size event, so the system's opaque resize stretches only blank background;
  the complete frame is rebuilt once after release. Crash-safe diagnostics mark
  resize begin, rebuild, repaint and end without changing the final layout.
- Inline photos now decode once into a platform-sized canonical cache and
  repaint from that cache at every bubble size. Resize paints never trigger a
  JPEG decode, modern RTG targets use optional RGB888 output, paletted screens
  use ordered dithering, and larger bounded thumbnails improve detail without
  making repaints depend on image size.
- Inline JPEG decoding now advances in bounded idle slices outside the paint
  path using browser-style quality passes: a complete coarse 1/8 image appears
  first, then 1/4 and final detail replace it atomically. Input, scrolling and
  resize events keep priority, and incomplete bands never enter a paint.
- The AfA_OS compatibility renderer now composes complete bitmap-font runs in
  memory and submits one `BltTemplate` per run instead of one per glyph. Native
  text rendering on systems without AfA_OS is unchanged.
- Inline-photo decoding now follows the visible viewport: the topmost visible
  photo is advanced first, off-screen partial decoders wait, and idle periods
  use larger bounded slices without taking priority over queued GUI events.
- The canonical photo cache now keeps four slots on 68k and six on wider
  targets. True LRU eviction skips active and currently visible photos, so a
  third visible image no longer makes an earlier one disappear.
- Hidden chats now remain in the local peer cache. They stay out of the normal
  sidebar, appear immediately in local search with a `(hidden)` marker, and
  return to the sidebar when opened, without an online search or cache reload.

### Fixed
- Temporary quiet-log files no longer litter the program drawer: they live
  in T: and are cleaned up at startup and exit.
- TUI composer threshold crossings now repaint only the separator and the
  one-to-three composer rows, restoring just the transcript rows that become
  visible again. Direct character echo and rubout remain active on wrapped
  composer rows, so narrow 68000 consoles no longer flash or pause per key.
- Local five-lane test packaging now creates AROS media only with Rock Ridge
  plus Joliet, verifies the executable inside every archive and ISO, rejects
  reused volume labels and keeps the macOS hybrid path limited to AmigaOS 4.
- Progressive transcript photos and the photo viewer now share one
  owner-checked decode pipeline. Back-to-back fetch completions remain queued
  until the current image commits, preventing one photo from being repeated or
  split across another message bubble on fast targets.
- Shell launches now carry the same 1 MiB minimum-stack contract as Workbench
  icons. AROS also swaps to a private safe stack when a launcher supplies less;
  OS3 and OS4 reject unsafe bounds instead of entering the stack-heavy GUI.
- Photo source selection now prefers baseline JPEG sizes that the bundled
  decoder supports. If a downloaded size is rejected, the client retries a
  smaller untried baseline size instead of rejecting the whole photo for the
  rest of the session; transcript and viewer use the same bounded fallback.
- Final photo-quality upscales now derive fixed-point coordinates without a
  32-bit overflow, preventing large images from repeating rows or tiles when
  the detailed frame replaces a stripped or coarse preview.
- Every visible stripped photo preview is now prepared before serialized
  network and quality work begins, so later photos and the on-demand viewer no
  longer remain grey while an earlier image is being refined.
- Background photo work can no longer wait forever behind continuous window
  events or an inactive window. The heartbeat now advances it, visible failed
  fetches are re-queued, and a clicked viewer photo has queue priority.
- The JPEG drop requester now offers Photo, File and Cancel as distinct
  actions; its Cancel button and Escape key leave the file untouched.
- Empty inline-photo preference files now fall back cleanly to the default
  setting without relying on an unchecked read result.
- Documents with a caption now keep the caption and append the downloadable
  file label on a new line instead of hiding the attachment name.
- Inline-photo cache downloads no longer become permanently suppressed after a
  transient network, datacenter or filesystem failure. Opt-in live diagnostics
  now identify each fetch and render stage without logging chat content.
- Inline photos on MorphOS now use the proven pen-grid renderer instead of an
  RGB888 path that could leave decoded photos grey. Other RTG targets validate
  the destination bitmap with a write/read self-check and fall back for the
  whole session when the driver cannot replay RGB pixels reliably.
- Photo fetch, decode and partial replay now remain suspended for the complete
  resize cycle. A stable placeholder frame is built first and cached images are
  restored on the next idle paint, avoiding buffer access during reallocation.
- `--gui-live-debug` now records a bounded set of AfA_OS full-paint metrics:
  render/blit clock ticks, primitive count, batched and fallback text blits,
  and RGB-row or pen-run photo replay work. Normal GUI runs remain unchanged.

## [0.0.8] - 2026-07-31

### Added
- Multi-DC downloads: a document stored on another Telegram datacenter now
  downloads from there (per-DC auth key with a one-time handshake, cached in
  `data/telegram-auth-dc<N>.bin`; `FILE_MIGRATE` mid-transfer hops too).
- Local-first search: typing in the sidebar box filters YOUR chats instantly
  from the local cache; the final "Search Telegram..." row (or ENTER with no
  local match) runs the online search. The online search itself has two
  stages: it first looks through YOUR OWN dialogs on the server (which finds
  hidden chats and private groups that have no public username -- the way
  back after removing a chat from the list), and only when nothing matches
  does it ask the global Telegram search. With an EMPTY search box, the top
  row becomes "Browse all chats...": ENTER lists every dialog of the account
  from the server, hidden chats included -- the way back when the exact name
  escapes you.
- Arrow-key navigation: up/down act on the panel under the pointer, like the
  wheel: over the sidebar they walk the chat list (ENTER opens), over the
  transcript they scroll the messages. In the search box they walk the
  result list.
- Experimental plain-68000 build option (`M68K_CPU=68000`), not part of the
  released packages yet.
- Clickable links: a http(s):// or www. URL inside a message is drawn blue
  and underlined, and clicking it opens the system browser via the
  OpenURL/URLOpen command; without one the URL is copied to the clipboard
  instead.
- Foreign-DC avatars: a profile photo stored on another datacenter now
  downloads through the same multi-DC file channel instead of staying a
  blurred thumbnail forever.
- Drag-and-drop upload: drop a file icon from the Workbench onto the chat
  window and it uploads to the open chat (the status names the file as soon
  as the drop lands), with the same non-blocking pump, progress and cancel
  as Send file...
- Reload chat list menu item: re-page the dialog list from the server on
  demand, on every platform including MorphOS. Start-up no longer refetches
  the list on every run (a busy account felt heavy); the full fetch happens
  on the first login only.
- Hidden chats memory: a chat removed from the list now STAYS removed across
  reloads and restarts; reopening it from the online search makes it visible
  again.
- Archived chats are filtered out of the dialog list (main folder only);
  archive management is on the roadmap.
- Configurable download drawer, picked from the menu ("Download drawer..."
  in the Telegram menu): a standard drawer
  requester, remembered for the next run. Downloading to a RAM: drawer is
  much quicker on a floppy or a slow disk. Defaults to `downloads` as
  before, and the file it writes (`data/telegram-downloads.txt`) can still
  be edited by hand.

### Changed
- AmigaOS 4: message ports and IO requests are now allocated through the
  OS4-native AllocSysObject/FreeSysObject family instead of the classic
  CreateMsgPort/CreateIORequest calls (community contribution, PR #10).
- The transfer status line shows the rate next to the percentage
  (e.g. "Downloading 42% 38 KB/s"), averaged over a rolling window.
- Downloads pipeline their chunks: the request for the next chunk goes out
  while the current one is still arriving, so its round trip stops costing
  wall-clock. Worth the most on slow or distant routes. Any hiccup drops the
  pipeline and the proven synchronous retry takes the chunk.
- File transfers no longer freeze the window: one chunk moves per event-loop
  turn, so you can keep chatting, switch chats and receive messages while a
  file uploads or downloads. Close gadget or ESC cancels the transfer (a
  second close quits).
- File transfers run on their own dedicated connection (second MTProto
  session), no longer interleaved with the live chat session.
- Menus follow the system colours: new-look menubar and the context popup now
  drawn with the screen's own pens (dark stays dark on OS4.1, classic grey
  stays grey elsewhere).
- Downloads write through a large buffer, so the drive is touched in big
  blocks instead of many small ones (a tester could hear the difference on
  an 030).
- The transfer status says "ESC cancels" instead of "close or ESC cancels":
  the close gadget still works, but the hint now names the obvious key.
- While a transfer is running the heavy live poll is throttled (the light
  push drain keeps messages flowing), which also speeds the transfer up.

### Fixed
- An adversarial review pass before the release found five defects, now
  fixed: a download into a deep drawer with a long attachment name could
  write past the end of the path buffer (the file name is now shortened,
  extension kept, and the drawer is never touched); an underscore or
  backtick inside a URL was swallowed from the drawn address and left the
  rest of the message in italic; the shortest addresses were underlined
  but not clickable; Cut/Paste in the sidebar search box did not refresh
  the filtered list; and unhiding a chat rewrote the hidden-chats file
  through a 128-entry buffer, resurfacing older hidden chats on accounts
  past that many.
- Repeated GUI resize events could free, rebuild and repaint the double buffer
  for every intermediate size, freezing some AmiKit/RTG systems. Resize events
  are now coalesced before one rebuild, buffer release waits for the blitter,
  and Intuition redraws the final window frame.
- AmiKit setups: the GUI froze the machine inside its very first paint on
  systems running AfA_OS 4.8, whose Text() cannot render into a layerless
  off-screen RastPort (our flicker-free double buffer). When AfA is loaded
  the client now draws bitmap text into the buffer itself via BltTemplate;
  layout and caret placement use those same bitmap-font metrics, and ordinary
  typing copies only the input strip instead of the complete window. Every
  other system keeps the native Text() path. (While hunting this, an
  AmiKit system-killer NOT caused by the client was also isolated: its bundled
  icon.library 51.4.533 can corrupt SysBase under
  Directory Opus; updating that library fixes crashes that happen with or
  without Telegram running.)
- A wall clock stepped BACKWARDS while a query waited (AmiKit syncs time
  right after networking comes up) made the reply budget expire instantly:
  the budget now re-origins instead.
- A stale rpc result left on the stream by an aborted query now surfaces as
  a clean soft-fail and reconnect, instead of ambiguous stream state on
  slow bsdsocket stacks.
- The right-click popup was too narrow for its widest labels: the width is
  now measured from the actual items with the platform's own font (issue
  #11). Same report, same conclusion: "Download drawer..." moved out of the
  popup into the menu bar only -- it is a preference, not a message action.
- Right-clicking OUTSIDE the window while it still had focus could leave you
  with no menu at all: the pointer tracking never checked whether the pointer
  had left the window, so the right-button trap stayed armed and suppressed
  the classic menu bar.
- Double-clicking a search result opened the chat BELOW it: the first click
  already opens the result and replaces the sidebar, so the second landed on
  a different list. The second half of the double click is now ignored.
- Pasting a text file kept its layout here but arrived as one paragraph on
  other clients: line breaks are now preserved (CR and CRLF normalised),
  instead of being flattened into spaces. The sidebar search box still takes
  one line.
- Long pasted text with accented characters reached other clients as
  replacement characters (the UTF-8 conversion buffer had stayed at 1 KB
  while the composer grew).
- Transfer percentage on files over ~41 MB: it wrapped back to 0 mid-file
  and climbed again (a 32-bit overflow in the percentage itself; the
  transfer was always fine).
- Accounts whose first login predates the paged dialog bootstrap were stuck
  with a handful of chats in the sidebar: the Reload chat list menu item
  fetches the full (paged) list on demand.
- Aminet only: the 0.0.7 AmigaOS 3.x archive shipped the wrong (AmigaOS 4)
  binary due to a case-insensitive filename collision in the packaging and
  was republished as 0.0.7a (same program, correct 68k binary). The GitHub
  zips were never affected. The packaging now checks the architecture of the
  binary inside every archive.

## [0.0.7] - 2026-07-24

### Added
- Live transfer percentage in the status bar; downloads and uploads are
  cancellable from the close gadget or ESC.
- Reply on double-click of a message bubble.
- Clipboard support: Copy/Cut/Paste in a proper Edit menu (Amiga+C/X/V),
  with mouse or Shift+arrow text selection in the composer.
- Live updates for messages edited on another device, even while typing.
- TUI: file send/download, including Workbench drag-and-drop.
- `TUI_MODE`/`GUI_MODE` icon tooltype to force the client flavour.

### Changed
- Big-file transfers hardened: lost chunks and parts are retried
  automatically at the same offset, stalled links hit a send timeout instead
  of hanging, wedged sockets reconnect (152 MB tested on PPC lanes).
- Upload limit raised (chunked saveBigFilePart): 250 MiB on PPC/AROS,
  125 MiB on m68k.

### Fixed
- Search with accented names.
- AROS x86_64: crash on relaunch after closing the GUI (shared socket
  library was closed per-connection).
- MorphOS: closing the GUI while the link was busy could freeze the machine
  (connection settle before bsdsocket teardown).

## [0.0.6] - 2026-07-14

### Added
- File sharing: download any received file (right-click, Download) and send
  files to the open chat (right-click, Send file...), up to 10 MB.
- Saved Messages pinned self-chat: Telegram cloud as a transfer drawer
  between the Amiga and your phone/PC.
- Iconify (menu item or OS4 titlebar gadget) parks the client on a
  Workbench AppIcon.
- Click places the text caret in the composer and search box; Del
  forward-deletes.

### Changed
- Script-free launch: two icons start the program directly (TelegramAmiga =
  GUI, TelegramAmiga-TUI = console); the IconX launcher scripts are gone.
- The binary is now called TelegramAmiga (was telegram-test).
- Truer avatar colours, rich on RTG screens.

## [0.0.5] - 2026-07-07

### Added
- Real profile-picture avatars in the chat list (instant blurred previews,
  crisp after opening a chat, cached on disk).
- @username autocomplete in groups (type @ in the composer).
- The window remembers its position and size across restarts.
- Own-screen mode (opt-in via `data/telegram-gui-win.txt`).
- `$VER` version tag in every binary.

### Changed
- Tidy program drawer: auxiliary files in `data/`, avatar photos in
  `avatars/`; old installs migrate automatically.
- Stronger first-login randomness (keyboard and mouse feed the RNG).
- Message line breaks and bullet lists render properly.

### Fixed
- A right-click while the client was busy could freeze the whole system
  (IDCMP_MENUVERIFY removed in favour of a dynamic RMBTRAP).
- More robust chat removal.

## [0.0.4] - 2026-07-02

### Added
- Edit and delete your own messages from the right-click context menu
  (with hover highlighting).
- Multi-device sync: messages sent from another device appear live in the
  open chat.

### Changed
- Live read receipts: the two blue ticks flip in real time.
- Message times follow the Amiga system clock, DST included.
- Clearer 2FA login: no cloud password, just press Enter.

## [0.0.3] - 2026-06-27

### Added
- Reply to a message (tap a bubble or right-click, Reply); the quoted line
  shows above your message.
- Real drawn delivery checkmarks: one tick sent, two blue ticks read.
- Floating scroll-to-newest button.

### Changed
- Flicker-free drawing (off-screen double buffering).

## [0.0.2] - 2026-06-24

### Added
- Scroll-to-top history paging (load older messages on demand).
- Online chat search (find and add chats not in the list).
- Persistent unread badges.
- Drag-and-drop chat reorder and removal (persistent).
- Group "is typing" indicator.
- Full chat list fetched on first login.

### Changed
- Long and multi-line messages supported end to end.
- Flashless Workbench launch (no console window flash).

## [0.0.1] - 2026-06-19

First public alphas: AmigaOS 3.x (m68k), AmigaOS 4.x, MorphOS, AROS i386
and AROS x86_64. Native Intuition GUI (chat list, conversation, live
send/receive, typing indicator, read receipts, in-window login) plus the
text-mode TUI, on a shared from-scratch MTProto core with all cryptography
built in (RSA, Diffie-Hellman, SRP/2FA, AES, SHA). In-place updates during
the 0.0.1 window added full-length messages, accented-character send,
online search, emoji-to-emoticon text, unread clearing and media
placeholders, and cured the OS3 window flicker.
