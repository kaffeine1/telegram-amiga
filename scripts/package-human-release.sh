#!/bin/sh
#
# Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Build the human-facing release packages for Amigram.
# Version comes from include/tg_version.h (override with VERSION=... if needed).
#
# Each package contains ONLY the program (one binary), its self-launching icon
# (plus the Amigram-TUI console icon on the 68k line only; no scripts),
# the PUBLIC Telegram API app credentials and per-architecture IT/EN manuals.
# No user session is ever bundled: telegram-auth.bin and the peer cache are
# created locally by the user on first login (see the manual).

set -eu

ROOT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
PACKAGE_ROOT=${PACKAGE_ROOT:-"$ROOT_DIR/build/human-releases"}
# A relative root stopped the 0.0.96 run silently after the first zip: some
# steps run from inside other directories. Anchor it where it was given.
case $PACKAGE_ROOT in
    /*) ;;
    *) PACKAGE_ROOT="$(pwd)/$PACKAGE_ROOT" ;;
esac
DATE_STAMP=${DATE_STAMP:-$(date +%Y%m%d)}
COMMIT_ID=${COMMIT_ID:-$(git -C "$ROOT_DIR" rev-parse --short HEAD 2>/dev/null || echo unknown)}
# Single source of truth: the version the binary itself reports (About box /
# startup banner) comes from include/tg_version.h, so the package always matches.
VERSION=${VERSION:-$(sed -n 's/.*define TG_VERSION "\([^"]*\)".*/\1/p' "$ROOT_DIR/include/tg_version.h" 2>/dev/null)}
VERSION=${VERSION:-0.0.0}
# "alpha" for 0.0.x, "beta" from 0.1 to 0.9,
# and no word from 1.0 on. Derived rather than written down, so the day the
# number loses a dot nothing keeps saying alpha.
# The channel word comes from the header, the same one the About box and the
# banner print (TG_VERSION_CHANNEL), so the binary and the packaging cannot
# disagree; the dot count is only a fallback for a tree without that macro.
CHANNEL=${CHANNEL:-$(sed -n 's/.*define TG_VERSION_CHANNEL "\([^"]*\)".*/\1/p' "$ROOT_DIR/include/tg_version.h" 2>/dev/null)}
# The update notice reads the public Telegram channels named in the same
# header (usernames with commas between them). While that list is empty the
# client never looks, its line in the settings is greyed, and the manuals
# say nothing about it.
UPDATE_CHANNELS=$(sed -n 's/.*define TG_UPDATE_CHANNELS "\([^"]*\)".*/\1/p' "$ROOT_DIR/include/tg_version.h" 2>/dev/null)
# "first, @second" -> "@first, @second", as the manuals show them
UPDATE_SHOWN=$(printf '%s' "$UPDATE_CHANNELS" | tr ',;' '  ' | tr -s ' ' '\n' | sed -e 's/^@//' -e '/^$/d' -e 's/^/@/' | tr '\n' ' ' | sed -e 's/ $//' -e 's/ /, /g')
update_manual_en=""
update_manual_it=""
if [ -n "$UPDATE_SHOWN" ]; then
    update_manual_en="
- \"Settings > Check for updates\": once a day the program reads, on
  Telegram, where new versions are announced: $UPDATE_SHOWN.
  When one is newer than yours the status line says so, once, and About
  keeps saying it. It then offers to install it: Update fetches the new
  program from that channel, checks that its author signed it and keeps
  your version as Amigram.old; Restart starts the new one, which waits
  for this one to close (Later: the next start uses it). Nothing
  is installed unless you choose Update, or switch on \"Install updates
  by themselves\" (off until you do): then a newer version is fetched,
  checked and installed without the question, only when its author
  signed it, and the program asks the same Restart or Later, never
  restarting on its own. Switch \"Check for updates\" off and the program never looks."
    update_manual_it="
- \"Settings > Check for updates\": una volta al giorno il programma
  legge, su Telegram, dove vengono annunciate le versioni nuove:
  $UPDATE_SHOWN. Quando ce n'e' una piu' nuova della tua la riga di
  stato lo dice, una volta sola, e About continua a dirlo. Poi propone
  di installarla: Update prende il programma nuovo da quel canale,
  controlla che sia firmato dal suo autore e tiene la tua versione come
  Amigram.old; Riavvia avvia quella nuova, che aspetta che questa si
  chiuda (Piu' tardi: la usa il prossimo avvio). Non si installa niente se
  non scegli Update, o se non accendi \"Installa da solo gli
  aggiornamenti\" (spenta finche' non la accendi): allora una versione
  piu' nuova viene presa, controllata e installata senza la domanda,
  solo se firmata dal suo autore, e il programma chiede lo stesso
  Riavvia o Piu' tardi, senza mai riavviarsi da solo. Spegni \"Check for updates\" e il programma non
  guarda piu'."
fi
if [ -z "$CHANNEL" ]; then
    case $VERSION in
        0.0.*) CHANNEL=alpha ;;
        0.*)   CHANNEL=beta ;;
        *)     CHANNEL= ;; # from 1.0 the number stands alone
    esac
fi
# "beta " in titles, nothing from 1.0 on.
CHANNEL_SHOWN=${CHANNEL:+$CHANNEL }
# The client offers to fetch its own WEBP datatype from a Telegram channel
# and to install it (AmigaOS 3, AmigaOS 4, MorphOS), but only a build whose
# header pins the hashes of the datatype's files makes the offer. While
# they are empty the manuals say, as before, that a datatype must be
# installed; fill_platform_text adds the paragraph where it applies.
WEBP_DT_PINNED=$(sed -n 's/.*define TG_WEBP_DT_DESC_SHA256 "\([0-9a-f]\{64\}\)".*/\1/p' "$ROOT_DIR/include/tg_version.h" 2>/dev/null)
WEBP_DT_CHANNEL=$(sed -n 's/.*define TG_WEBP_DT_CHANNEL "\([^"]*\)".*/\1/p' "$ROOT_DIR/include/tg_version.h" 2>/dev/null)

md5of() { if command -v md5 >/dev/null 2>&1; then md5 -q "$1"; else md5sum "$1" | awk '{print $1}'; fi; }

AMIGAOS3_BINARY=${AMIGAOS3_BINARY:-"$ROOT_DIR/build/amigaos3-clib2/Amigram"}
# Plain-68000 variant (A500/A600/A1000/CDTV class): the text client with the
# LOWMEM caps, built by scripts/build-68000-lowmem.sh into its own folder
# (build/amigaos3-68000/ is where any other 68000 build lands). Packaged only
# when that binary exists, and refused below unless it is that recipe.
AMIGAOS3_68000_BINARY=${AMIGAOS3_68000_BINARY:-"$ROOT_DIR/build/amigaos3-68000-lowmem/Amigram"}
MORPHOS_BINARY=${MORPHOS_BINARY:-"$ROOT_DIR/build/morphos-cross/Amigram"}
AMIGAOS4_BINARY=${AMIGAOS4_BINARY:-"$ROOT_DIR/build/amigaos4/Amigram"}
AROS_I386_BINARY=${AROS_I386_BINARY:-"$ROOT_DIR/build/aros-i386-abiv0/Amigram"}
AROS_X86_64_BINARY=${AROS_X86_64_BINARY:-"$ROOT_DIR/build/aros-x86_64/Amigram"}
# aarch64 (Raspberry Pi, ABIv1): built on the bench like the x86_64 lane, from
# 6fbf9d0 straight out of make (no relink). Sixth package since 0.0.94.
AROS_AARCH64_BINARY=${AROS_AARCH64_BINARY:-"$ROOT_DIR/build/aros-aarch64/Amigram"}
# The same lane for the ARM systems built on 2026-11-24 or later: that day
# AROS took tc_SpinLock out of struct Task and every program has to be
# built again on the new headers (SYSROOT of an AROS of that date or
# newer; see RELEASE_PROCEDURE). Seventh package since 0.9.
AROS_ARM64_NEW_BINARY=${AROS_ARM64_NEW_BINARY:-"$ROOT_DIR/build/aros-arm64-new/Amigram"}
# x86_64 of the ABIv1 line (AROS master: the nightlies, AROS.games), built
# on the bench with SYSROOT of an AROS of 2026-11-24 or newer. The ABIv11
# line (AROS One x86_64) keeps AROS_X86_64_BINARY. Eighth package.
AROS_X86_64_V1_BINARY=${AROS_X86_64_V1_BINARY:-"$ROOT_DIR/build/aros-x86_64-v1/Amigram"}

# --- Aminet artifacts (.lha + .readme) --------------------------------------
# Aminet requires a real LhA ENCODER (the Mac's lhasa is extract-only); we use
# Koji Arai's lha. Set AMINET=0 to skip the Aminet pass. See the verified
# procedure in memory/aminet-publishing.md (Type comm/tcp, 6 per-arch uploads,
# version in the .readme NOT the filename, FTP upload to /new by Michele).
AMINET=${AMINET:-1}
LHA_BIN=${LHA_BIN:-"$HOME/amiga-dev/tools/lha-src/src/lha"}
AMINET_ROOT=${AMINET_ROOT:-"$PACKAGE_ROOT/aminet"}
# The AROS ABIv1 snapshot the ABIv1 builds are made and tried on: AROS
# Archives wants it at the end of their names (x86_64-aros-202612).
AROS_ABIV1_SNAPSHOT=${AROS_ABIV1_SNAPSHOT:-202612}
AROS_ABIV1_SNAPSHOT_NAME=${AROS_ABIV1_SNAPSHOT_NAME:-2026.12}
# The older aarch64 line (AROS built 2026-08-22 to 2026-11-23) keeps the
# snapshot it was made for: the 2026-08-22 Raspberry nightly.
AROS_ARM_OLD_SNAPSHOT=${AROS_ARM_OLD_SNAPSHOT:-202608}
AROS_ARM_OLD_SNAPSHOT_NAME=${AROS_ARM_OLD_SNAPSHOT_NAME:-2026.08}
AROSARCHIVES_ROOT=${AROSARCHIVES_ROOT:-"$PACKAGE_ROOT/arosarchives"} # set here: package_one stages the aarch64 lha there
# The program's name, and the name its archives had in the release before.
# The first Amigram release (0.1) replaced the TelegramAmiga archives on
# every channel through their Replaces fields (PREV_NAME=TelegramAmiga);
# from 0.5 each release replaces the last one's archives, of the same name.
APP_NAME=Amigram
PREV_NAME=${PREV_NAME:-Amigram}
prev_lower=$(printf '%s' "$PREV_NAME" | tr 'A-Z' 'a-z')
app_lower=$(printf '%s' "$APP_NAME" | tr 'A-Z' 'a-z')
# A line after the name in every title (readmes, manuals, Aminet Short,
# OS4Depot and AROS Archives descriptions). Up to 0.5 it was "Unofficial
# Telegram Amiga Client", so that whoever knew the old name still recognised
# the program; by then the name was known and it went: empty, every title is
# the name alone. Telegram's terms (2.3) allow the word Telegram in a title
# only after "Unofficial", so a line set here again must say it.
TAGLINE=${TAGLINE-}
# What the program is, where the channels take one short line: Aminet's
# Short: (at most 40 characters), the OS4Depot and AROS Archives
# descriptions. The texts open with the long form, "The first native
# Telegram client for the Amiga". Not a title, so the word Telegram is free.
SHORT_DESC="First native Telegram client for Amiga"
if [ -n "$TAGLINE" ]; then
    APP_TITLE="$APP_NAME - $TAGLINE"
else
    APP_TITLE="$APP_NAME"
fi
AMINET_DRAWER=${AMINET_DRAWER:-$APP_NAME}
AMINET_UPLOADER=${AMINET_UPLOADER:-"michele.dipace@kaffeine.net (Michele Dipace)"}
AMINET_AUTHOR=${AMINET_AUTHOR:-"Michele Dipace <michele.dipace@kaffeine.net>"}
DIARY_URL="https://androidlab.it/en/telegram-amiga-mtproto-client-development-diary/"
REPO_URL="https://github.com/kaffeine1/telegram-amiga"
# Voluntary support links, all three named in the texts and in the
# program (Support development... and the text client's /help).
SUPPORT_URL="https://www.patreon.com/c/kaffeine1"
# One-time tips. OS4Depot and the AROS Archives turn their donateurl:
# header key into a "Donate" button on the file page, which takes one
# link only: a donation is a one-time thing, so the button goes to Ko-fi.
KOFI_URL="https://ko-fi.com/kaffeine1"
# GitHub Sponsors, the third link.
SPONSORS_URL="https://github.com/sponsors/kaffeine1"

sha_cmd() { if command -v shasum >/dev/null 2>&1; then shasum -a 256 "$@"; else sha256sum "$@"; fi; }

mkdir -p "$PACKAGE_ROOT"
rm -f "$PACKAGE_ROOT"/"$APP_NAME"-*-"$DATE_STAMP".zip "$PACKAGE_ROOT"/"$APP_NAME"-*-"$DATE_STAMP".info
rm -rf "$PACKAGE_ROOT"/"$APP_NAME"-*-"$DATE_STAMP"
if [ "$AMINET" = "1" ]; then rm -rf "$AMINET_ROOT"; mkdir -p "$AMINET_ROOT"; fi

# Which assets/icons/<lane>/ set a platform ships (scripts/build-icons.sh
# regenerates them from Carlo Spadoni's versions of our icon in assets/icons/carlo-spadoni).
icon_lane() {
    case "$1" in
    "AmigaOS 3.x (68000)") echo amigaos3-68000 ;;
    "AmigaOS 3.x") echo amigaos3 ;;
    "AmigaOS 4"*) echo amigaos4 ;;
    "MorphOS") echo morphos ;;
    AROS*) echo aros ;;
    *) echo "icon_lane: unknown platform $1" >&2; exit 1 ;;
    esac
}

# --- per-architecture text blocks -------------------------------------------
# requirements_en / requirements_it / notes_en / notes_it are filled per
# platform; the rest of each manual is shared.
fill_platform_text() {
    # From 0.0.9 the TUI icon ships only with the 68k package; elsewhere the
    # same binary starts the text client from the Shell, and the manuals say
    # how. tui_icon drives both the packaging and the manual wording.
    case "$1" in
    "AmigaOS 3.x (68000)") tui_icon=1; gui_icon=0 ;;
    "AmigaOS 3.x") tui_icon=1; gui_icon=1 ;;
    *) tui_icon=0; gui_icon=1 ;;
    esac
    # 1.0: voice messages heard in the window, only where opusfile.library
    # exists (68k); a sentence of the manuals' Play item.
    voice_en=""
    voice_it=""
    if [ "$1" = "AmigaOS 3.x" ]; then
        voice_en="
  On this Amiga a voice message plays in the window itself when
  opusfile.library (Aminet util/libs/opusfile.lha: the build for your
  processor goes in LIBS:) and AHI are installed. A 68040, a 68060 or a
  Vampire starts it within a second; a 68020 or a 68030 gets it ready
  first, the status line counting, and plays a long one in parts. Play,
  which then reads Stop, ends it, and so does opening another chat.
  Without the library Play hands it on as above. To time your machine,
  from a Shell: Amigram --voice-play <file.ogg>."
        voice_it="
  Su questo Amiga un messaggio vocale suona nella finestra stessa se
  sono installati opusfile.library (Aminet util/libs/opusfile.lha: la
  versione per il tuo processore va in LIBS:) e AHI. Un 68040, un 68060
  o un Vampire lo fanno partire entro un secondo; un 68020 o un 68030
  lo preparano prima, con la riga di stato che conta, e ne suonano uno
  lungo a pezzi. Play, che allora diventa Stop, lo ferma, e cosi'
  aprire un'altra chat. Senza la libreria Play lo passa come sopra. Per
  misurare la tua macchina, da Shell: Amigram --voice-play <file.ogg>."
    fi
    # The two ARM packages explain themselves in README.txt and in the
    # Aminet / AROS Archives readme; empty on every other platform.
    arm_block_en=""
    # The WEBP datatype offered from the settings: on the systems it is
    # built for, and only when this release pins its files.
    webp_manual_en=""
    webp_manual_it=""
    case "$1" in
    "AmigaOS 3.x"|"AmigaOS 4"*|"MorphOS")
        if [ -n "$WEBP_DT_PINNED" ] && [ -n "$WEBP_DT_CHANNEL" ]; then
            webp_manual_en="
- Where the system has no WEBP datatype, \"Settings > Sticker pictures\"
  offers to fetch $APP_NAME's own (webp.datatype, from @$WEBP_DT_CHANNEL on
  Telegram) and to install it. A requester says which two files are
  written and where before anything is fetched. No file already there
  is replaced, and what is fetched is kept only if it is exactly the
  file this release expects. It needs picture.datatype V43 or later."
            webp_manual_it="
- Dove il sistema non ha un datatype WEBP, \"Settings > Sticker
  pictures\" propone di scaricare quello di $APP_NAME (webp.datatype, da
  @$WEBP_DT_CHANNEL su Telegram) e di installarlo. Un requester dice
  quali due file vengono scritti e dove prima di scaricare qualsiasi
  cosa. Nessun file gia' presente viene sostituito, e cio' che arriva
  viene tenuto solo se e' esattamente il file che questa versione si
  aspetta. Serve picture.datatype V43 o successivo."
        fi ;;
    esac
    # Wanderer hands a window only the icon under the pointer, even with
    # several selected (seen on AROS One i386, 2026-11-21): on AROS the
    # requester is the way to send several files at once.
    case "$1" in
    "AROS"*)
        drop_note_en="
  On AROS, Wanderer gives the window only the icon you drag, even when
  several are selected: to send several files at once, pick them in
  the requester."
        drop_note_it="
  Su AROS Wanderer passa alla finestra solo l'icona che trascini, anche
  se ne hai selezionate piu' di una: per mandare piu' file insieme
  sceglili nel requester." ;;
    *)
        drop_note_en=""
        drop_note_it="" ;;
    esac
    # The plain-68000 package thanks the tester who made it possible. Empty
    # elsewhere.
    if [ "$1" = "AmigaOS 3.x (68000)" ]; then
        thanks68k_line_en="Thanks to Paolo Arus (DaRkHoRaCe): without his tenacity in testing, round
after round on an A600, the 68000 version would never have come out.
"
        thanks68k_para_en="$thanks68k_line_en
"
        thanks68k_line_it="Grazie a Paolo Arus (DaRkHoRaCe): senza la sua tenacia nei test, giro
dopo giro sul suo A600, la versione 68000 non sarebbe mai uscita.
"
    else
        thanks68k_line_en=""
        thanks68k_para_en=""
        thanks68k_line_it=""
    fi
    # Every package thanks Enrico Vidale for his testing (Michele,
    # 2026-11-19): wherever the credits thank anyone.
    thanks_ev_line_en="Thanks to Enrico Vidale of ACube Systems for his tireless and fruitful
testing.
"
    thanks_ev_para_en="$thanks_ev_line_en
"
    thanks_ev_line_it="Grazie a Enrico Vidale di ACube Systems per i suoi test incessanti e
fruttuosi.
"
    gui_entry_en="- Amigram: the window client (Intuition/GadTools). Double-click it.
"
    gui_entry_it="- Amigram: il client a finestra (Intuition/GadTools). Doppio click.
"
    account_en="You need a Telegram account. The official app on a phone is the
surest way to make one. Amigram can make it too: type a number with
no account and the code Telegram sends it, accept Telegram's terms
and give a name. Telegram does not always send that code to clients
other than its own apps, and it watches new accounts made from them."
    account_it="Ti serve un account Telegram. Il modo piu' sicuro per farlo e' l'app
ufficiale su un telefono. Amigram sa crearlo anche lui: scrivi un
numero senza account e il codice che Telegram gli manda, accetta i
termini di Telegram e dai un nome. Telegram non sempre manda quel
codice ai client che non sono le sue app, e tiene d'occhio gli
account nuovi fatti da questi."
    login_steps_en="2. The window shows a QR code (the text client shows it in a small
   window of its own on the Workbench screen). On your phone open
   Telegram, go to Settings > Devices > Link Desktop Device and point the
   phone at the code: the login goes through by itself, with no code to
   wait for. It needs Telegram signed in on that phone. Press P to use
   your phone number instead (in the text client P and Return): enter it
   in international form (for example +39 333 1234567), then the code
   Telegram sends. If you are signed in to Telegram elsewhere, the code
   arrives there, in the Telegram service chat, not by SMS; the client
   says where it went. If nothing comes, wait until the code screen
   offers another way and press S to have it sent again, usually by SMS.
3. If your account has a cloud password (2FA), type it. If not, press
   Enter. Forgotten it? In the window press TAB on that screen, in the
   text client type /recover: Telegram mails a code to the account's
   recovery email, and with that code you are signed in and the cloud
   password is removed (set a new one in Telegram's settings). Without
   a recovery email only Telegram's apps can reset it, after a week.
4. The client saves the login in telegram-auth.bin, in this drawer, and
   does not ask again."
    login_steps_it="2. La finestra mostra un codice QR (il client testuale lo mostra in
   una piccola finestra sua sullo schermo del Workbench). Sul telefono
   apri Telegram, vai in Impostazioni > Dispositivi > Collega dispositivo
   desktop (Link Desktop Device) e inquadra il codice: l'accesso si
   completa da solo, senza aspettare nessun codice. Serve Telegram
   collegato su quel telefono. Premi P per usare invece il numero di
   telefono (nel client testuale P e Invio): scrivilo in
   formato internazionale (per esempio +39 333 1234567), poi il codice
   che Telegram ti manda. Se sei collegato a Telegram altrove, il codice
   arriva li', nella chat di servizio di Telegram, non via SMS; il client
   ti dice dove l'ha spedito. Se non arriva niente, aspetta che la
   schermata del codice proponga un'altra via e premi S per fartelo
   rimandare, di solito via SMS.
3. Se il tuo account ha una password cloud (2FA), scrivila. Se no, premi
   Invio. L'hai dimenticata? Nella finestra premi TAB in quella
   schermata, nel client testuale scrivi /recover: Telegram manda un
   codice all'email di recupero dell'account, e con quel codice entri e
   la password cloud viene tolta (impostane una nuova nelle impostazioni
   di Telegram). Senza email di recupero solo le app di Telegram la
   azzerano, dopo una settimana.
4. Il client salva l'accesso in telegram-auth.bin, in questo cassetto, e
   non te lo chiede piu'."
    shell_cmd="      Amigram --mtproto-start-file data/telegram-api.txt
        telegram-auth.bin data/phone-code-hash.txt data/telegram-peers.txt"
    if [ "$tui_icon" = "1" ]; then
        launchers_title_en="Two icons
---------"
        launchers_title_it="Due icone
---------"
        tui_entry_en="- Amigram-TUI: the text client, full screen, for slow machines
  or setups without a mouse. Both use the same login."
        tui_entry_it="- Amigram-TUI: il client testuale a schermo intero, per macchine
  lente o senza mouse. Usano lo stesso accesso."
        first_start_en="$account_en

1. Copy the drawer to a writable volume and double-click Amigram
   (or Amigram-TUI).
$login_steps_en"
        first_start_it="$account_it

1. Copia il cassetto su un volume scrivibile e fai doppio click su
   Amigram (o Amigram-TUI).
$login_steps_it"
        readme_programs="  Amigram      the window client
  Amigram-TUI  the text client"
        readme_start="Copy this drawer to a writable volume and double-click Amigram
(or Amigram-TUI). The first run signs you in with a QR code that
Telegram on your phone scans, or with phone number and code (P)."
        aminet_programs="Two clients share one engine and one login:

  Amigram      the window client (Intuition/GadTools): chat list
                     with avatars, bubbles, photos, emoji, menus.
  Amigram-TUI  the text client, for slow machines, a serial
                     console or an ssh session."
        aminet_tui_hint=" (or Amigram-TUI for the text client)"
        if [ "$gui_icon" = "0" ]; then
            launchers_title_en="The icon
--------"
            launchers_title_it="L'icona
-------"
            tui_entry_en="- Amigram-TUI: the text client, full screen. It is the only
  icon here: the window client needs a 68020 or better and is not in
  this build.
- From a Shell: Amigram-TUI is an empty marker file, not a
  program (running it says \"file is not executable\"). Inside the
  drawer type:
      stack 393216
$shell_cmd
  The second command is one line. The stack is needed once per Shell (a
  Shell gives 4096 bytes, and the program says so). If the Shell refuses
  to run it, type \"Protect Amigram +e\" once."
            tui_entry_it="- Amigram-TUI: il client testuale a schermo intero. E' l'unica
  icona: il client a finestra vuole un 68020 o superiore e in questa
  build non c'e'.
- Da Shell: Amigram-TUI e' un file segnaposto vuoto, non un
  programma (lanciarlo da' \"file is not executable\"). Dentro il
  cassetto scrivi:
      stack 393216
$shell_cmd
  Il secondo comando sta su una riga sola. Lo stack serve una volta per
  Shell (una Shell ne da' 4096 byte, e il programma lo dice). Se la
  Shell si rifiuta di eseguirlo, scrivi una volta
  \"Protect Amigram +e\"."
            first_start_en="$account_en

The first login is too heavy for a 68000 (a Diffie-Hellman key
exchange), so it is made elsewhere:

1. On a 68020 or better, or in an emulator (WinUAE, FS-UAE, vAmiga),
   install the standard AmigaOS 3.x package and log in there.
2. Copy telegram-auth.bin from that drawer into this one, next to
   Amigram-TUI, and data/telegram-peers.txt too if you want the
   chat list ready. Never share telegram-auth.bin.
3. Copy this drawer to a writable volume and double-click
   Amigram-TUI. The account stays usable on both machines, one at a
   time: Telegram closes for good a session it sees in two places at
   once.

With a cloud password (2FA), checking it takes about 35 minutes on a
stock A1200 and much less on faster machines. The dots show it working,
and the login then completes.

The program lets you try the login on the 68000 anyway, but the route
above is the supported one."
            first_start_it="$account_it

Il primo accesso e' troppo pesante per un 68000 (uno scambio di chiavi
Diffie-Hellman), quindi si fa altrove:

1. Su un 68020 o superiore, o in un emulatore (WinUAE, FS-UAE, vAmiga),
   installa il pacchetto AmigaOS 3.x standard e accedi li'.
2. Copia telegram-auth.bin da quel cassetto in questo, accanto a
   Amigram-TUI, e anche data/telegram-peers.txt se vuoi la lista
   chat gia' pronta. Non condividere mai telegram-auth.bin.
3. Copia questo cassetto su un volume scrivibile e fai doppio click su
   Amigram-TUI. L'account resta usabile su tutte e due le
   macchine, una alla volta: Telegram chiude per sempre una sessione
   che vede in due posti insieme.

Con una password cloud (2FA), il controllo richiede circa 35 minuti su
un A1200 liscio e molto meno sulle macchine piu' veloci. I puntini
mostrano che sta lavorando, poi l'accesso si completa.

Il programma ti lascia comunque provare l'accesso sul 68000, ma la via
sopra e' quella supportata."
            readme_programs="  Amigram-TUI  the text client (the window client needs a 68020)"
            readme_start="Copy this drawer to a writable volume. Log in first on a faster Amiga
or in an emulator and copy telegram-auth.bin here (see the manual), then
double-click Amigram-TUI."
            gui_entry_en=""
            gui_entry_it=""
            aminet_programs="  Amigram-TUI  the full-screen text client."
            aminet_tui_hint=""
        fi
    else
        launchers_title_en="One icon, two clients
---------------------"
        launchers_title_it="Un'icona, due client
--------------------"
        tui_entry_en="- The text client is the same program. This package has only the
  window icon; to start the text client, type in a Shell, inside the
  drawer:
$shell_cmd
  (one line). If the Shell refuses to run it, type
  \"Protect Amigram +e\" once. Both use the same login."
        tui_entry_it="- Il client testuale e' lo stesso programma. Questo pacchetto ha solo
  l'icona della finestra; per il client testuale scrivi in una Shell,
  dentro il cassetto:
$shell_cmd
  (su una riga sola). Se la Shell si rifiuta di eseguirlo, scrivi una
  volta \"Protect Amigram +e\". L'accesso e' lo stesso."
        first_start_en="$account_en

1. Copy the drawer to a writable volume and double-click Amigram.
$login_steps_en"
        first_start_it="$account_it

1. Copia il cassetto su un volume scrivibile e fai doppio click su
   Amigram.
$login_steps_it"
        readme_programs="  Amigram  the window client. The same program runs the text
                 client from a Shell (see the manual)."
        readme_start="Copy this drawer to a writable volume and double-click Amigram.
The first run signs you in with a QR code that Telegram on your phone
scans, or with phone number and code (press P)."
        aminet_programs="  Amigram  the window client (Intuition/GadTools): chat list with
                 avatars, bubbles, photos, emoji, menus. The same
                 program runs a text client from a Shell; the manual
                 gives the command."
        aminet_tui_hint=""
    fi
    # The first Amigram release tells TelegramAmiga users what to bring along.
    if [ "$PREV_NAME" != "$APP_NAME" ]; then
        coming_en="Coming from $PREV_NAME
$(printf '%s' "Coming from $PREV_NAME" | tr -c '\n' '-')
Until 0.0.99 this program was called $PREV_NAME. To keep your session,
chats and settings, copy from the old drawer into this one:
telegram-auth.bin and the data drawer, and avatars, photos and downloads
if you want them. Do not copy the old program or its icons; the old
drawer can go afterwards.

"
        coming_it="Chi arriva da $PREV_NAME
$(printf '%s' "Chi arriva da $PREV_NAME" | tr -c '\n' '-')
Fino alla 0.0.99 questo programma si chiamava $PREV_NAME. Per tenere
sessione, chat e impostazioni, copia dal vecchio cassetto in questo:
telegram-auth.bin e il cassetto data, e avatars, photos e downloads se
li vuoi. Non copiare il vecchio programma ne' le sue icone; poi il
vecchio cassetto si puo' togliere.

"
    else
        coming_en=""
        coming_it=""
    fi
    notes_title_en="Notes for $1"
    notes_title_it="Note per $1"
    case "$1" in
    "AmigaOS 3.x (68000)")
        upload_limit="125 MiB"
        notes_title_en="Notes for the plain 68000"
        notes_title_it="Note per il 68000 liscio"
        req_en="- A plain 68000 Amiga (A500, A600, A1000, A2000, CDTV) with AmigaOS
  2.x or 3.x, a TCP/IP stack with bsdsocket.library (Roadshow, AmiTCP,
  Miami) and an internet connection.
- At least 4 MB of fast RAM.
- A first login made on a faster Amiga or in an emulator (see below)."
        req_it="- Un Amiga con 68000 liscio (A500, A600, A1000, A2000, CDTV) con
  AmigaOS 2.x o 3.x, uno stack TCP/IP con bsdsocket.library (Roadshow,
  AmiTCP, Miami) e una connessione internet.
- Almeno 4 MB di fast RAM.
- Un primo accesso fatto su un Amiga piu' veloce o in un emulatore
  (vedi sotto)."
        notes_en="- This build leaves out the window, the renderer and the JPEG decoder,
  which is where the memory saving comes from. On a 68020 or better use
  the standard AmigaOS 3.x package.
- Limits: 12 chats in the list, 8 messages per page, message text up to
  2 KB, downloads in 16 KB pieces. The rest works as elsewhere: sending
  and receiving, files, replies, edits, read receipts.
- Type a message and press Enter to send it. The line under the top one
  shows your first chats on F1 to F10, with a star for new messages. A
  chat number opens a chat too, 0 opens Saved Messages, Tab the chat
  before. /move 5 1 puts chat 5 under F1, /list shows the chats and
  /help (or the Help key) the other commands. Messages from chats not in
  your list are counted in the top line: \"(+3 elsewhere)\"."
        notes_it="- Questa build lascia fuori la finestra, il renderer e il decoder JPEG,
  ed e' da li' che viene il risparmio di memoria. Su un 68020 o
  superiore usa il pacchetto AmigaOS 3.x standard.
- Limiti: 12 chat in lista, 8 messaggi per pagina, testo fino a 2 KB per
  messaggio, download a pezzi da 16 KB. Il resto funziona come altrove:
  invio e ricezione, file, risposte, modifiche, conferme di lettura.
- Scrivi un messaggio e premi Invio per mandarlo. La riga sotto quella
  in alto mostra le prime chat sui tasti da F1 a F10, con un asterisco
  per i messaggi nuovi. Anche il numero di una chat la apre, 0 apre i
  Messaggi salvati, Tab la chat di prima. /move 5 1 mette la chat 5
  sotto F1, /list mostra le chat e /help (o il tasto Help) gli altri
  comandi. I messaggi delle chat fuori lista si contano nella riga in
  alto: \"(+3 elsewhere)\"."
        ;;
    "AmigaOS 3.x")
        # = 32 KiB part x 4000 parts. KEEP IN SYNC with TG_GUI_DL_CHUNK
        # (core/tg_mtproto_probe.c): this said "31 MiB" long after the m68k
        # chunk grew, so the 0.0.7 OS3 package shipped manuals understating
        # the real limit (the binary itself computes and reports 125).
        upload_limit="125 MiB"
        req_en="- AmigaOS 3.1, 3.1.4 or 3.2 with a TCP/IP stack providing
  bsdsocket.library (Roadshow, AmiTCP, Miami/MiamiDx) and an internet
  connection.
- A 68020 or better. A plain 68000 has its own package.
- 8 MB of fast RAM: an A1200 with 4 MB is not enough for the window.
  With 4 MB of fast RAM, the package for the plain 68000 (the text
  client only) runs on these machines too.
- No ixemul.library, no AmiSSL."
        req_it="- AmigaOS 3.1, 3.1.4 o 3.2 con uno stack TCP/IP che fornisca
  bsdsocket.library (Roadshow, AmiTCP, Miami/MiamiDx) e una connessione
  internet.
- Un 68020 o superiore. Il 68000 liscio ha un pacchetto suo.
- 8 MB di fast RAM: un A1200 con 4 MB non basta per la finestra. Con 4
  MB di fast RAM, il pacchetto per il 68000 liscio (solo il client
  testuale) gira anche su queste macchine.
- Non servono ixemul.library ne' AmiSSL."
        notes_en="- The first login (a Diffie-Hellman key exchange) takes a while on a
  68k. It happens once.
- With a cloud password (2FA), checking it takes about 35 minutes on a
  stock A1200. The dots show it working, and the login completes.
- To change the Workbench screen mode or colours with the window open,
  install screennotify.library in LIBS: (Aminet util/libs/ScreenNotify10):
  the window then closes when asked and comes back on the new screen.
  Without it, use Settings > Use own screen, or quit first.
- On an A1200 with 8 MB of fast RAM, start Amigram soon after the
  machine starts, before other programs that use the network: the
  memory they leave behind can split it so that Amigram no longer
  loads (\"not enough memory available\"). A reset makes room again.
- Text client (Amigram-TUI): Enter sends. The tabs under the top
  line show the chats on F1 to F10 (/move 5 1 puts chat 5 under F1); a
  chat number opens one, 0 Saved Messages, Tab the chat before, /list
  the chats, /help the commands."
        notes_it="- Il primo accesso (uno scambio di chiavi Diffie-Hellman) richiede un
  po' di tempo su un 68k. Succede una volta sola.
- Con una password cloud (2FA), il controllo richiede circa 35 minuti su
  un A1200 liscio. I puntini mostrano che sta lavorando, e l'accesso si
  completa.
- Per cambiare modo schermo o colori del Workbench con la finestra
  aperta, installa screennotify.library in LIBS: (Aminet
  util/libs/ScreenNotify10): la finestra si chiude quando il sistema lo
  chiede e torna sul nuovo schermo. Senza, usa Settings > Use own screen
  oppure esci prima.
- Su un A1200 con 8 MB di fast RAM, avvia Amigram poco dopo
  l'accensione, prima di altri programmi che usano la rete: la memoria
  che lasciano indietro puo' frammentarla tanto che Amigram non si
  carica piu' (\"non c'e' abbastanza memoria disponibile\"). Un reset fa
  di nuovo spazio.
- Client testuale (Amigram-TUI): Invio manda. Le schede sotto la
  riga in alto mostrano le chat sui tasti da F1 a F10 (/move 5 1 mette la
  chat 5 sotto F1); il numero di una chat la apre, 0 i Messaggi salvati,
  Tab la chat di prima, /list le chat, /help i comandi."
        ;;
    "MorphOS")
        upload_limit="250 MiB"
        req_en="- MorphOS 3.x with its TCP/IP stack and an internet connection.
- A few MB of free RAM."
        req_it="- MorphOS 3.x con il suo stack TCP/IP e una connessione internet.
- Qualche MB di RAM libera."
        notes_en="- The chat list is not fetched at the first login: use \"Reload chat
  list\" in the Chats menu, or find chats with the search box.
- Own screen: MorphOS 3.16 or newer is recommended."
        notes_it="- La lista chat non viene scaricata al primo accesso: usa \"Reload chat
  list\" nel menu Chats, oppure cerca le chat con la casella di
  ricerca.
- Schermo proprio: consigliato MorphOS 3.16 o piu' recente."
        ;;
    "AROS aarch64"|"AROS aarch64 (new systems)")
        upload_limit="250 MiB"
        if [ "$1" = "AROS aarch64" ]; then
            req_en="- AROS for ARM64 (aarch64, ABIv1) on a Raspberry Pi 4, 400 or 5,
  built from 2026-08-22 to 2026-11-23, with its TCP/IP stack (AROSTCP)
  running. For an AROS built on 2026-11-24 or later take the other ARM
  package, Amigram-ARM64-New (see below).
- A few MB of free RAM."
            req_it="- AROS per ARM64 (aarch64, ABIv1) su un Raspberry Pi 4, 400 o 5,
  compilato fra il 2026-08-22 e il 2026-11-23, con il suo stack TCP/IP
  (AROSTCP) attivo. Per un AROS compilato dal 2026-11-24 in poi serve
  l'altro pacchetto ARM, Amigram-ARM64-New (vedi sotto).
- Qualche MB di RAM libera."
            tested_en="- Tested on a Raspberry Pi 400 and in QEMU (raspi3b)."
            tested_it="- Provato su un Raspberry Pi 400 e in QEMU (raspi3b)."
            arm_this="Amigram-ARM64, for AROS built from 2026-08-22 to 2026-11-23"
        else
            req_en="- AROS for ARM64 (aarch64, ABIv1) on a Raspberry Pi 4, 400 or 5,
  built on 2026-11-24 or later, with its TCP/IP stack (AROSTCP)
  running. For an AROS built from 2026-08-22 to 2026-11-23 take the
  other ARM package, Amigram-ARM64 (see below).
- A few MB of free RAM."
            req_it="- AROS per ARM64 (aarch64, ABIv1) su un Raspberry Pi 4, 400 o 5,
  compilato dal 2026-11-24 in poi, con il suo stack TCP/IP (AROSTCP)
  attivo. Per un AROS compilato fra il 2026-08-22 e il 2026-11-23 serve
  l'altro pacchetto ARM, Amigram-ARM64 (vedi sotto).
- Qualche MB di RAM libera."
            tested_en="- Tested in QEMU (raspi3b) on an AROS built from the sources of
  2026-12-13. The older package was tested on a Raspberry Pi 400."
            tested_it="- Provato in QEMU (raspi3b) su un AROS compilato dai sorgenti del
  2026-12-13. Il pacchetto per i sistemi di prima e' stato provato su
  un Raspberry Pi 400."
            arm_this="Amigram-ARM64-New, for AROS built on 2026-11-24 or later"
        fi
        arm_block_en="WHICH ARM PACKAGE?
------------------
Amigram for AROS on ARM comes in two packages made from the same
sources, Amigram-ARM64 and Amigram-ARM64-New. On 2026-11-24 AROS for
ARM changed a structure of the system that every program uses: struct
Task lost a field, and everything after it moved. A program built for
an AROS of before that date stops with a Software Failure on a newer
one, and a program built for a newer AROS can damage memory on an
older one. Nothing else differs between the two packages.

To see which one you need, type Version exec.library FULL in a Shell.
The date in brackets (month/day/year) is the day your AROS was built:
- before 11/24/26, for example the Raspberry Pi image of 2026-08-22:
  Amigram-ARM64;
- 11/24/26 or later, a nightly or an AROS built from the current
  sources: Amigram-ARM64-New.

This archive: $arm_this.
The update from inside Amigram keeps each program on its own package.

"
        which_en="- Two ARM packages. On 2026-11-24 AROS for ARM changed a structure
  of the system that every program uses (struct Task lost a field, so
  everything after it moved). A program built before that date does
  not start on a newer AROS and stops with a Software Failure, and a
  program built after it can damage memory on an older AROS. Amigram
  therefore comes twice: Amigram-ARM64 for AROS built from 2026-08-22
  to 2026-11-23, Amigram-ARM64-New for AROS built on 2026-11-24 or
  later. Nothing else differs between the two.
- Which one you need: type Version exec.library FULL in a Shell. The
  date in brackets is the day your AROS was built: before 11/24/26 take
  Amigram-ARM64, 11/24/26 or later take Amigram-ARM64-New.
- The update from inside Amigram keeps to the same package: each
  program asks for the one built for its system."
        which_it="- Due pacchetti ARM. Il 2026-11-24 AROS per ARM ha cambiato una
  struttura del sistema che ogni programma usa (a struct Task e' stato
  tolto un campo, e tutto quello che viene dopo si e' spostato). Un
  programma compilato prima di quella data non parte su un AROS piu'
  nuovo e si ferma con un Software Failure, e uno compilato dopo puo'
  rovinare la memoria su un AROS piu' vecchio. Per questo Amigram esce
  due volte: Amigram-ARM64 per AROS compilato fra il 2026-08-22 e il
  2026-11-23, Amigram-ARM64-New per AROS compilato dal 2026-11-24 in
  poi. Per il resto i due sono uguali.
- Quale serve: scrivi Version exec.library FULL in una Shell. La data
  fra parentesi e' il giorno in cui e' stato compilato il tuo AROS
  (mese/giorno/anno): prima di 11/24/26 prendi Amigram-ARM64, da
  11/24/26 in poi Amigram-ARM64-New.
- L'aggiornamento da dentro Amigram resta sullo stesso pacchetto: ogni
  programma chiede quello fatto per il suo sistema."
        notes_en="- Start the network before the client: the AROSTCP start script from a
  Shell or from S:User-Startup works better on the Pi images than the
  boot switch in the network preferences.
- The stock image has no wget: copy the drawer onto the SD card from
  another computer, into any drawer on SYS:.
- The client deletes and recreates each file it saves instead of
  rewriting it: the AROS FAT handler leaves a rewritten file empty.
$tested_en"
        notes_en="$which_en
$notes_en"
        notes_it="- Avvia la rete prima del client: sulle immagini per Pi lo script di
  avvio di AROSTCP, da una Shell o da S:User-Startup, funziona meglio
  dell'interruttore di avvio nelle preferenze di rete.
- L'immagine di serie non ha wget: copia il cassetto sulla scheda SD da
  un altro computer, in un cassetto qualsiasi di SYS:.
- Il client cancella e ricrea ogni file che salva invece di riscriverlo:
  il gestore FAT di AROS lascia vuoto un file riscritto.
$tested_it"
        notes_it="$which_it
$notes_it"
        ;;
    "AROS x86_64"|"AROS x86_64 (ABIv1)")
        upload_limit="250 MiB"
        if [ "$1" = "AROS x86_64" ]; then
            req_en="- AROS for x86_64 of the ABIv11 line, such as AROS One x86_64, with
  its TCP/IP stack (AROSTCP) running. For AROS of the ABIv1 line
  (AROS.games, the nightlies) take Amigram-AROS64-ABIv1 (see below).
- A few MB of free RAM."
            req_it="- AROS per x86_64 della linea ABIv11, come AROS One x86_64, con il suo
  stack TCP/IP (AROSTCP) attivo. Per un AROS della linea ABIv1
  (AROS.games, le nightly) serve Amigram-AROS64-ABIv1 (vedi sotto).
- Qualche MB di RAM libera."
            x64_this="Amigram-AROS64, for the ABIv11 line (AROS One x86_64)"
            tested_en=""
            tested_it=""
        else
            req_en="- AROS for x86_64 of the ABIv1 line built on 2026-11-24 or later,
  such as AROS.games or a nightly, with its TCP/IP stack (AROSTCP)
  running. For AROS One x86_64 (ABIv11) take Amigram-AROS64 (see
  below).
- A few MB of free RAM."
            req_it="- AROS per x86_64 della linea ABIv1 compilato dal 2026-11-24 in poi,
  come AROS.games o una nightly, con il suo stack TCP/IP (AROSTCP)
  attivo. Per AROS One x86_64 (ABIv11) serve Amigram-AROS64 (vedi
  sotto).
- Qualche MB di RAM libera."
            x64_this="Amigram-AROS64-ABIv1, ABIv1 built on 2026-11-24 or later"
            tested_en="- Tested in QEMU on an AROS pc-x86_64 built from the sources of
  2026-12-13.
"
            tested_it="- Provato in QEMU su un AROS pc-x86_64 compilato dai sorgenti del
  2026-12-13.
"
        fi
        arm_block_en="WHICH X86_64 PACKAGE?
---------------------
AROS for x86_64 comes in two lines whose programs do not mix: ABIv11,
the base of AROS One x86_64, and ABIv1, built from the current AROS
sources: the nightlies and new distributions such as AROS.games. Some
structures of the system that every program uses differ between the
two, so Amigram comes in two packages made from the same sources:
- Amigram-AROS64 for the ABIv11 line (AROS One x86_64);
- Amigram-AROS64-ABIv1 for the ABIv1 line built on 2026-11-24 or
  later. That day struct Task changed once more, so an ABIv1 AROS
  built before it needs updating first.
A program of one line stops with a Software Failure on the other, or
damages memory. To see the date your AROS was built, type
Version exec.library FULL in a Shell (month/day/year).

This archive: $x64_this.
The update from inside Amigram keeps each program on its own package.

"
        which_en="- Two x86_64 packages. AROS for x86_64 comes in two lines whose
  programs do not mix: ABIv11 (AROS One x86_64) and ABIv1, the current
  AROS sources (the nightlies, AROS.games). Amigram-AROS64 is for
  ABIv11, Amigram-AROS64-ABIv1 for ABIv1 built on 2026-11-24 or later.
  A program of one line stops with a Software Failure on the other.
- The update from inside Amigram keeps to the same package: each
  program asks for the one built for its system."
        which_it="- Due pacchetti x86_64. AROS per x86_64 esiste in due linee i cui
  programmi non si mescolano: ABIv11 (AROS One x86_64) e ABIv1, i
  sorgenti attuali di AROS (le nightly, AROS.games). Amigram-AROS64 e'
  per ABIv11, Amigram-AROS64-ABIv1 per ABIv1 compilato dal 2026-11-24 in
  poi. Un programma di una linea si ferma con un Software Failure
  sull'altra.
- L'aggiornamento da dentro Amigram resta sullo stesso pacchetto: ogni
  programma chiede quello fatto per il suo sistema."
        notes_en="$which_en
${tested_en}- Start the network (AROSTCP) before the client."
        notes_it="$which_it
${tested_it}- Avvia la rete (AROSTCP) prima del client."
        ;;
    *)
        upload_limit="250 MiB"
        req_en="- $1 with a TCP/IP stack (bsdsocket) and an internet connection.
- A few MB of free RAM."
        req_it="- $1 con uno stack TCP/IP (bsdsocket) e una connessione internet.
- Qualche MB di RAM libera."
        notes_en="- Nothing specific: everything in this manual applies."
        notes_it="- Niente di particolare: vale tutto quello che dice il manuale."
        ;;
    esac
    notes_en="$notes_title_en
$(printf '%s' "$notes_title_en" | tr -c '\n' '-')
$notes_en"
    notes_it="$notes_title_it
$(printf '%s' "$notes_title_it" | tr -c '\n' '-')
$notes_it"
}

write_readme() {
    cat > "$1" <<EOF
$APP_TITLE
$(printf '%s' "$APP_TITLE" | tr -c '\n' '=')
$2 - $CHANNEL_SHOWN$VERSION

The first native Telegram client for the Amiga, written from scratch. No
MUI, no ixemul, no AmiSSL. It uses the Telegram API and is part of the
Telegram ecosystem, but it is not made by Telegram.

$readme_programs

$readme_start

${arm_block_en}${coming_en}Manuals: Manual-EN.txt (English), Manuale-IT.txt (Italiano), and the
same as AmigaGuide, Manual-EN.guide and Manuale-IT.guide (Help in the
Amigram menu opens the one of your language).
Changes: CHANGELOG.txt.

Never share telegram-auth.bin: after the first login it holds your
Telegram session.

${thanks68k_para_en}${thanks_ev_para_en}The icon is our own design. Carlo Spadoni optimised it for each system, put
it on a standard drawer for the drawer icon, and let me ship his versions.

Version: $VERSION   Build: $COMMIT_ID
Author: Michele Dipace <michele.dipace@kaffeine.net>
License: GNU GPL version 3 or later, text in LICENSE
EOF
}

# The window section of the manuals; the plain-68000 build has no window.
manual_window_en() {
    [ "$gui_icon" = "1" ] || return 0
    cat <<EOT
Using the window
----------------
Chats
- The chat list is on the left, the open chat on the right. F1 to F10
  open chats 1 to 10, Shift+F1 to F10 chats 11 to 20.
- Each chat shows its unread count until you open it, here or on
  another device.
- Under a chat's name is its last message, with the name of who wrote
  it in a group and "You:" before your own. "Settings > Previews in
  the chat list" takes those lines away.
- Under the name of a person, the header of the open chat says when
  they were last here ("online", "last seen at 14:05", "last seen
  recently"), as far as their privacy settings let Telegram tell.
- The search box at the top left finds a chat on Telegram when you press
  Enter, and adds it to the list.
- Del, Right-Amiga+R or "Remove chat from list" removes a chat. Search
  still finds it, marked (hidden), and opening it puts it back. Drag
  chats to reorder them. Pinned chats stay at the top: drag one among
  the others to change the order of your pins, on Telegram too.
- The right mouse button on a chat in the list opens its menu: Pin,
  Archive, Mark as read or unread, Remove chat, Mute... or Unmute,
  Enable ring (groups and channels), Sound..., Show hidden messages,
  Block... (a chat with one person), and Leave... or Delete chat...
  Saved Messages can be pinned too.
- An archived chat leaves the list for the Archive, which Chats >
  Archived chats (Amiga+A) shows, and so does a click on the line
  "Archived chats" at the top of the list. That line says how many
  archived chats have something unread, in grey while they are all
  muted. In the Archive the line at the top reads "Back to chats": a
  click on it, or ESC, goes back to the chats. A large Archive shows its
  most recent chats and ends with "More archived chats...": a click
  lists the rest, a click on one opens it, ESC goes back to the Archive.
- Chat folders made on Telegram (on the phone) show as a line over the
  list, "Folder: All chats" or the folder's name: a click on it lists
  the folders, and Chats > Next folder (Amiga+.) and Previous folder
  (Amiga+,) go through them. A folder shows its own chats, its pinned
  ones first; the choice stays for the next start. A chat the folder
  names but the list does not hold yet comes with Reload chat list or
  a search. The text client has /folders and /folder n.
- Chats > Contacts... lists your address book in the sidebar, by name;
  a click opens the chat with that person, even one you never wrote to,
  and ESC goes back to the chats. A right click on a name gives its own
  menu: Open chat, Contact... (rename or remove) and Block.... A contact
  whose account was deleted reads "Deleted account". A big address book
  shows its first
  names (the status line says how many of how many): Find in all chats
  (Amiga+G) finds the others. The text client has /contacts: type the
  number of a name to open the chat.
- Members... in the menu of a group's or channel's row asks which: All,
  Admins, Removed (those an admin took out, for an admin to see) or
  Find... (part of a name). They stand in the sidebar as the contacts
  do, an owner, admin, restricted or removed one marked under the name;
  a click opens the chat with that person, ESC goes back. Groups in
  common... in a person's row menu lists the groups and channels you
  share with them. The text client has /members (/members admins,
  /members removed, /members name) and /common.
- In a group or channel you run, a member's row menu has what an admin
  does: Remove..., Keep out for a time... (a day, a week, a month),
  Restrict... (switches for what they may still send, then for how
  long), Let back in or Lift restrictions, Make admin... or Admin
  rights... (switches for the rights you hold yourself, and in a group
  a title shown beside the name) and Dismiss admin... Each asks first,
  then the list is read again. In the window only.
- Where you may change a group or channel, its row menu has Edit
  group... (or Edit channel...): Name, Description or Picture. The name
  and the description come up to be changed; the picture is a new one
  from a file (a JPEG or PNG, 10 MiB at most), the one before (as it
  was) or taken away. Settings... shows how it is set and changes it:
  the public link (t.me/name, empty for private), what every member
  may do, slow mode, which reactions may be used, after how long
  messages delete themselves, and for a channel its discussion group
  and whether posts carry the admin's name. Invites... lists your
  invite links: New... makes one (for always, a day, a week or a
  month; straight in, for anyone or 1, 10 or 100 people, or asking an
  admin first), Show... draws a link as a QR code to scan with a phone
  (Copy puts it on the clipboard), Revoke... stops one, Requests...
  shows who asks to come in: let them all in, turn them all away, or
  see them in the list and answer each from its menu (Accept,
  Decline). In the window only.
- In a group or channel you run, the row menu has Recent actions...:
  what the admins and members did there in the last two days, fifteen
  at a time, newest first (Older for more). Filters... shows only some
  kinds (who came and went, removed and restricted members, admins,
  name and picture, settings, pinned, edited and deleted messages,
  invite links, calls), Search... only what holds some words. In the
  window only.
- Chats > New group... and New channel... make one of yours: a name
  (and for a channel a description), then your contacts come up in the
  left column, and each contact's menu has Add to <name>; ESC when you
  are done. Add members... in a group's row menu does the same later.
  Someone who lets only some people add them is better sent an invite
  link. In the window only.
- Amigram > Privacy... shows who may see your number, last seen,
  picture, bio and birthday, forward your messages, call you, add you
  to groups and send you voice messages, each with its exceptions
  ("Nobody (+8)" means nobody but eight people), and after how long an
  unused account is deleted. Change... picks one and sets it to
  Everybody, My contacts or Nobody; then the people always or never
  allowed are listed, Allow... and Never allow... add more from your
  contacts (their menu in the left column; ESC when done) and Remove
  exceptions clears them. Blocked... lists whom you blocked and
  unblocks one; Websites... lists the sites you logged in to with
  Telegram and logs you out of one or all. In the window only.
- Amigram > Security... shows whether your account has a two-step
  password (asked when you log in on a new device), its hint and
  recovery email. Password... sets one, changes it, adds a recovery
  email or takes it away; making the key takes a while on a 68k.
  Passcode... makes Amigram ask for a code of yours each time it
  starts, before it shows any chat. It locks the window only: it does
  not encrypt your files. Forgotten, delete data/telegram-passcode.txt.
  In the window only.
- Amigram > My profile... shows your names, bio, username, birthday
  and personal channel. Change... changes one of them, or the colour of
  your name. Picture... sends a new picture of you: any picture your
  datatypes read; one that is not square asks which part to keep. In
  the window only.
- Settings > Skin changes the colours of the window: Dark, Light,
  Workbench, MagicWB, the colours of your screen, or a skin of the
  Skins drawer (Example.skin says how to make one). Settings > Font
  picks the font of the lists and messages. Settings > Chat
  background... puts a picture of yours behind the messages: a small
  one is repeated, a large one fills the chat. In the window only.
- Ctrl+Tab opens the next chat, Ctrl+Shift+Tab the one before. Ctrl+S
  puts what you are writing aside and brings it back, here or in
  another chat.
- Edit > Media of the chat... lists the photos, videos, files, links,
  voice messages, music or GIFs of the open chat, and Edit > Pinned
  messages its pinned messages: a click shows the chat there, ESC
  brings the chats back. Chats > Calls lists your calls the same way.
- The paperclip's Dice... throws dice, darts, a ball or a slot machine
  (Telegram throws, everyone sees the same result); Contact... sends a
  name and phone number as a contact card.
- Edit > Go to date... opens a calendar: click a day (the arrows
  change the month) and the chat is shown from that day on.
- A picture copied to the clipboard (MultiView's Copy, for one) is
  sent with Paste (Amiga+V) in a chat: the send-photo window opens.
- In Saved Messages, Edit > Saved by origin... lists the chats the
  saved messages came from; pick one to see only what came from it.
- In a bot's chat the "/" after the paperclip lists the bot's
  commands: the one you pick is sent to the bot.
- After the link was down, or when many messages come at once, the open
  chat catches up without holes, and a channel or group also gets the
  edits and deletions it missed.
- The small arrow beside a channel's post forwards it: click it and
  pick the chat.
- Settings > Menu keys... gives a menu item the Amiga key you like:
  pick the menu, the item, then type a letter, a digit or a sign
  (empty for none, * for the one it came with).
- What you leave typed in a chat stays there as its draft, on Telegram
  too, with the message it replies to, and the chat list shows it.
  Saved Messages keeps one as well.
- Mute... asks for how long: an hour, eight hours, or until you unmute.
  The mute goes to Telegram, so your other devices follow it.
- The text client does the same for the open chat with /mute (for
  good, or /mute 1h, /mute 8h, /mute 2d), /unmute, /markread and
  /markunread.
- Leave... and Delete chat... take the chat off your account on
  Telegram, after a question. For a chat with one person the question
  is whether its messages go for both of you or for you only. Neither
  can be undone.
- Block... stops a person from writing to you, on all your devices,
  after a question. Telegram is asked first whether they are blocked
  already, and from then on the menu reads Unblock. The text client
  has /block and /unblock for the open chat.
- A chat muted on Telegram shows it in the list: its unread count is
  grey instead of blue, and with nothing unread a small crossed
  loudspeaker sits at the right of its row. The marks fill in during
  the first moments after the start.
- Saved Messages, the last chat, is your own cloud: send files or notes
  to it from a phone or PC and pick them up on the Amiga, or the other
  way round. It cannot be removed.

Messages
- Scroll with the wheel, the scrollbar or the arrow keys. At the top,
  older messages load and your place is kept.
- Click the input line to write; a click inside the text moves the
  cursor. Enter sends, Shift+Enter starts a new line. A message that
  cannot be sent stays in the input line, and the status line says why.
- A text longer than one message, a long paste for instance, goes as
  several messages, each cut where a line or a word ends. If one of them
  does not go, the rest stays in the input line.
- Click a message to reply to it. The right mouse button on a message
  opens its menu: React..., Reply, Forward to Saved, Forward to..., and
  on your own messages Edit and Delete (for everyone).
- In a chat with one person Delete is on every message, theirs too, and
  asks how: for you and for them, or for you only.
- A forwarded message says where it comes from, "Forwarded from ...",
  in a line above it. An edited one has "edited" beside its time. A
  channel's post shows how many have seen it, beside a small eye.
- Alt+Enter, or Shift held while you click Send, sends the message
  without a sound for the others. The text client has /silent text.
- "Settings > Show others when I type" tells the people of the chat
  that you are writing, as the other clients do. On a 68k machine it
  is off until you turn it on.
- On your own message in a group the menu has "Who read...": who read
  it and when. Telegram tells it in small groups, for a week.
- On a message with reactions the menu has "Who reacted...": who left
  each reaction. Telegram tells it in chats with a person and in
  groups; a channel's reactions are counts alone.
- A bot's buttons stand under its message, a row a line: [Yes] [No].
  "Buttons..." in the message's menu puts them in the menu's place;
  click one to press it. The bot's answer shows on the status line, or
  in a requester; a button that opens a link asks first, and shows the
  link. Buttons that need Telegram's own app (web apps, payments,
  games) say so. In the text client /press lists the buttons of the
  last message that has some, and /press 2 presses the second.
- A channel's post that takes comments says how many it has beside its
  views, and "Comments..." in its menu opens them. What you write
  there is a comment on the post; Esc goes back to the channel.
- A click on a link to a public chat on Telegram (t.me/name) opens
  that chat in Amigram, at the message the link names; other links go
  to the browser as before.
- "Translate", in the menu of a message somebody else wrote, asks
  Telegram for its text in the language Amigram speaks and shows it in
  a requester. In the text client /translate does it for the last
  message received.
- A chat with pinned messages shows the latest under its header,
  "Pinned:" and how it starts; a click shows the chat around it, and
  the next click the one pinned before. Pin and Unpin are in a
  message's menu. Pin asks how: in a chat with one person for both of
  you or for you only; in a group or a channel, where only those who
  may pin can, telling the members or quietly.
- In a group or a channel, someone else's message offers Hide message:
  it leaves the chat and stays out. "Show hidden messages" in the chat's
  menu brings it back. In a basic group Telegram also deletes it for
  you on every device, and that cannot be undone. The text client has
  /hide (the last message received, or /hide <id>) and /unhide.
- In a group, the menu of someone else's message has Message <name>:
  it opens a private chat with them. The chat joins the list if it was
  not there, and nothing is sent until you write.
- One tick means sent, two blue ticks read.
- In groups, "<name> is typing..." shows who is writing. While the
  window is in front your account shows as online, as with the official
  apps (Telegram tells who is typing only to an account that is online);
  iconified, behind other windows or closed, it no longer does.
- To mention someone in a group, type @ in the input line: a list of
  people opens, those who wrote lately first; go on typing to narrow it
  by name or username (from three letters on Telegram is asked for the
  members that match). The list shows eight people at a time and
  scrolls: Up/Down or the mouse wheel move through it, Enter, Tab or a
  click inserts, Esc closes. Someone with a username is written as
  @username; someone without is written by first name, and the message
  still reaches them as a mention as long as the name is left as it was
  inserted.
- Formatting can be typed: **bold**, __italic__, ++underline++,
  \`code\`, ~~strike~~, ||spoiler||, and three backticks before and
  after a block of code. When the message is sent the markers leave the
  text and the other clients show the styles. A spoiler, sent or received, is
  covered by a bar until its message is clicked. Words become a link
  with [words](https://address), and a block of code names its
  language right after its opening marker (\`\`\`c, the code from the
  next line). A link with words of its own, sent or received, shows
  them underlined with a number, and its address on a line under the
  text: a click on the words or on the address opens it. A
  marker counts only at the start and at the end of a word, and a style
  of one line ends on that line, so that 2 ** 3, a || b or __init__.py
  go as they are. "Settings > Markdown formatting" switches it off, and
  then everything goes as typed.
- Edit brings a message back into the input line with its formatting
  written as those markers, so that saving it keeps the styles. Where
  that cannot be done (bold in the middle of a word, for one) the plain
  text comes back and the status line says that saving changes the
  formatting. ENTER on a text you did not change sends nothing; if an
  edit cannot be saved the text stays in the input line.
- Drag across text to select it. Right-Amiga+C copies, Right-Amiga+X
  cuts from the input line, Right-Amiga+V pastes; the Edit menu has the
  same. Reply on a message with part of it selected quotes that part:
  the reply shows it above your text, on every device. A part Telegram
  does not find as it has the message (a sign the Amiga cannot show)
  goes without the quote, and the status line says so.
- Reactions show under a message with their count, yours highlighted.
  React... opens a grid of the reactions the chat allows: a click adds
  one, a click on yours takes it back. When the chat allows more than
  ten, the last cell is an arrow that opens them all. In the text client
  /react <name> reacts to the last message received, /reactions lists
  the names and /ids shows the message numbers that /react <id> <name>,
  /forward and /forwardto take.
- Messages edited on another device change here too.
- Find in chat (Edit menu, Amiga+S) searches the messages of the open
  chat on Telegram: type the words in the search box and press Enter.
  The messages found take the chat list's place, newest first; a click
  or Enter on one shows the chat around it. When there are more than a
  page holds, the last row, More results..., brings the older ones.
  Find in all chats (Amiga+G) searches every chat the same way. Esc
  ends the search.
- A date typed in Find in chat, 12/11/2026 or 12.11.26 or 2026-11-12,
  shows the chat from that day on.
- A group divided into topics opens on General, its main topic, with
  the list of its topics in the chat list's place: All chats first,
  which goes back, then each topic with its newest message, the time
  and what is unread. A click, Enter or an F-key opens another topic:
  the header says which is open, and what you write, attach or poll
  goes into it. Esc or All chats brings the chats back; a click on the
  group's row shows its topics again. Chats > New topic... makes a
  topic in the open group and opens it; the right button on a topic's
  row renames it (Rename topic...) or closes it (Close topic, then only
  admins write in it; Reopen topic undoes it), as far as Telegram lets
  you. Text left in a topic stays as that topic's draft, here and on
  the phone: its row shows it after "Draft:", and it comes back when
  the topic opens again. In the text client /topics lists them (a
  topic with a draft says [draft]) and /topic n reads only that one;
  /topic alone shows every topic again. /topic new <name> makes a
  topic and goes into it; /topic rename <name>, /topic close and
  /topic reopen act on the topic chosen.
- To act on several messages together, choose Select in the menu of
  one of them, or click left of its bubble: it is marked, and a click
  on any other message marks it
  or takes its mark away; Shift+click marks everything from the message
  last clicked to that one. The input line gives way to a bar that says
  how many are selected, with Forward, Delete and Cancel; Esc cancels
  too, and so does opening another chat. Forward asks for the chat and
  sends them in order. Delete asks once for all of them: in a group
  your own messages go for everyone and other people's are hidden here;
  in a chat with one person it asks whether they go for both of you or
  for you only.
- A poll shows its question and its answers, numbered. To vote, open
  the menu of the poll's message (right mouse button) and choose
  Vote...: the answers take the menu's place, and a click votes. Where
  the poll allows several answers each has a mark, a click turns it,
  and Send vote sends them. Once you have voted the message shows the
  share of each answer and the number of votes, and follows the votes
  of the others while the chat is open. Take back vote, in the same
  menu, undoes it; the answer given to a quiz stays, and the quiz then
  shows its explanation, when it has one, on a line that starts with
  "Why:". A poll whose votes are public says so next to the number of
  votes, and once you have voted its menu has "Who voted...", which
  lists the voters under each answer. In the text client
  /vote 2 votes the second answer of the last poll shown (/vote 1 3
  where several are allowed), /vote none takes the vote back and
  /voters lists who voted, where the votes are public.
- "Create poll..." in the Chats menu makes a poll in the open chat: a
  question, two to ten answers, and three switches. "Several answers"
  lets people choose more than one; "Public votes" lets everybody see
  who voted what (votes are anonymous otherwise); "Quiz" makes one
  answer the right one: pick it with the arrows beside the switch, by
  typing its number while the switch is selected, or with a click on
  the answer's label. On a screen with enough room a quiz also has a
  "Why" line, for the explanation shown to who has answered.
  TAB or the cursor keys move between the lines, ENTER goes to the next
  one and, on Create, sends. Telegram takes polls
  in groups and channels, not in a chat with one person.
- Stop poll, in the menu of a poll you made, closes it after a
  confirmation: nobody can vote any more, the message shows the final
  results, and a stopped poll cannot be opened again.

Emoji
- The smiley next to Send, or "Insert emoji..." (Amiga+E), opens the
  panel: recent emoji first, then all of them. A click inserts an
  emoji, Enter sends the message, Esc closes. From the keyboard the
  arrows show a highlight and move it, and Enter inserts the
  highlighted emoji; after that Enter sends again.
- With "Settings > Emoticons become emoji", a typed :) :D ;) :P :( :'(
  :O :* <3 or xD becomes its emoji after a space or on sending.
  Backspace right after undoes it.
- With "Settings > Enable emoji" off, emoji show as text emoticons.
- Stickers show their picture where the system has a WEBP datatype
  (AROS has one; on AmigaOS and MorphOS one must be installed), on the
  chat's background and without a bubble. Without a datatype, or with
  "Settings > Sticker pictures" off, a sticker shows the emoji it
  stands for. Below a 68040 the switch is off until you turn it on: a
  WEBP takes seconds to read there.$webp_manual_en

Photos and previews
- Photos appear in the message, blurred first, then sharp. Videos show
  a frame and links a preview, the same way.
- Click a photo for a larger view. "Settings > Full-size photos" opens
  the largest copy the screen can show. "Save photo as..." (right mouse
  button, or S in the viewer) saves it in its own format.
- An album, the photos or files sent together, shows as one block:
  its parts close together, the sender's name above the first and the
  time under the last.
- With "Settings > Show inline photos" off, photos stay [Photo] labels
  and nothing loads in the background; click a label to see that photo.
- With "Settings > Show avatars" off, chats keep their coloured initials
  and no profile pictures are downloaded.
- Photos, emoji and avatars start off on AGA/ECS/OCS screens (classic
  OS4 included) and on 68k CPUs below a 68040. A choice in the Settings
  menu overrides that and is kept.
- "Settings > Photo dithering" (Full, Light, Off) applies to paletted
  screens. RTG screens on MorphOS, AmigaOS 4 and AROS use true colour.
- "Settings > Photo cache limit" keeps photos/ within 10, 50 (the
  default) or 200 MB, or Unlimited. "Clear cache..." empties photos/ and
  leaves avatars/ alone.

Files
- A file shows as [File: name (size)]. Right mouse button > Download
  saves it in downloads/, or in the drawer chosen with "Settings >
  Download drawer..." (RAM: is much faster than a slow disk, and a
  reboot empties it). A file sent without a name gets one from its type,
  such as video_1a2b3c4d.mp4.
- Once a file is downloaded, its message's menu offers Open and Show in
  drawer in place of Download. Open hands the file to the Workbench, as
  a double click on its icon would; Show in drawer opens the drawer it
  is in, with the file's icon selected on AmigaOS 3.5 and later and on
  AmigaOS 4 (all its files shown when the file has no icon, from 3.9;
  MorphOS and AROS open the drawer without selecting). A program
  is run only after you confirm it: run one only if you trust who sent
  it. On a Workbench that cannot open files for a program (3.0, 3.1)
  Open hands what MultiView can show to MultiView, and otherwise the
  status line says where the file is. If you move or delete the file,
  the menu offers Download again.
- A video, an animation, a voice message or an audio file has Play at
  the top of its menu: it is downloaded if it is not here yet and then
  opened by itself, by the program chosen with "Settings > Media
  player..." (MPlayer, for instance, which also plays voice messages)
  or, with none chosen, by the Workbench, with whatever the system has
  for it. Once the file is here, Play takes Open's place.$voice_en
- Send a file with "Send file..." (Amiga+F), or by dropping its icon
  on the window: up to $upload_limit on this build. "Send photo..."
  (Amiga+P) sends a JPEG or PNG as a photo, and a dropped picture asks
  Photo, File or Cancel. A picture is known by its content, so its name
  needs no .jpg or .png. The paperclip left of the input line opens a
  small menu with the same two, Photo... and File..., and Poll... where
  Telegram takes polls, then Sticker..., GIF... and Location... (below),
  Send later... and Scheduled... (below); any key or a click elsewhere
  closes it.
  Telegram may re-encode photos as JPEG: send a PNG as File to keep it
  as it is. A photo over 10 MiB goes as a file.
- Send later: write the message, then choose "Send later..." under the
  paperclip and type when it goes: 21:30 (today, or tomorrow once that
  time has passed), 28/11 21:30 or 28/11/2026 21:30, up to a year ahead.
  Telegram keeps it and sends it then, even with this computer off.
  "Scheduled..." under the paperclip lists the chat's messages that
  wait, soonest first; pick one to send it now or delete it.
- Stickers, GIFs and a place: under the paperclip, Sticker... lists
  your favourite and recent stickers, each as its emoji, and GIF...
  your saved GIFs, with "From a file..." at the end for a GIF on disk
  (a file whose name ends in .gif always goes as a GIF). Pick one and
  it goes to the open chat. Location... asks for a place as latitude,
  longitude in degrees (45.4642, 9.19; south and west below zero) and
  sends it as a point on Telegram's map. A sticker or a GIF someone
  sent has "Send this sticker" or "Send this GIF" in its menu.
- Several files at once: in the file requester hold Shift and click
  more than one, thirty at most, or drop several icons on the window
  together. Photos picked together with "Send photo..." leave as an
  album: a small window asks for the caption, which goes on the first
  photo, and offers Album, Files or Cancel. Other files, or photos and
  other files together, leave as an album of files, grouped as the
  official clients group them. An album holds ten at most: more leave
  as several albums, the caption on the first.$drop_note_en
  They all go to the chat that was open when you
  picked them, even if you open another one meanwhile. The status line
  says which one is going up (2/5), and Esc stops them all; a file
  that cannot be sent is left out and the others still go.
- The status line shows progress and speed, and Esc cancels. You can
  keep chatting during a transfer.

Notifications
- "Settings > Notifications" chooses between nothing, the count in the
  window title, the count with a pop-up, and a pop-up with the text.
- With Beep on, a chat that rings plays the built-in chime or a file
  picked with "Sound file..." (IFF 8SVX, or WAV where a datatype reads
  it, up to 1 MB). The sounds/ drawer has six to start with.
- Direct chats ring; groups and channels stay quiet until you choose
  Enable ring in their menu. A chat muted in Telegram stays muted here.
  In the text client /ring on and /ring off do the same for the open
  chat.
- "Settings > Pause between sounds" keeps a chat quiet for a while after
  it rang: off (the default: every message rings), 5, 10 or 30 seconds,
  or a minute. The text client follows the same setting.

Settings
- "Settings..." in the first menu (Amiga+T) opens the settings over the
  chat: every preference is a line there. Up and Down move, SPACE,
  ENTER or a click change the line, LEFT and RIGHT step a choice back
  and on. The Close button at the top right, ESC, or a click on the chat
  list closes it. Where this manual says "Settings > ...", it is a line
  of that panel.$update_manual_en

Window and screen
- The window remembers its size and position
  (data/telegram-gui-win.txt).
- "Settings > Use own screen" opens the client on a screen of its own;
  if that screen cannot open, it falls back to a window.
- "Iconify" (Amiga+I) leaves an icon on the Workbench; double-click it
  to come back. With the tooltype ICONIFY on the icon you start
  Amigram from (Icons > Information... on Workbench), it starts that
  way: the window opens, connects and gives way to the icon.
- "Devices..." lists where your account is logged in: the program, the
  machine, the place and when it was last used, this one marked with a
  star. "End the others" logs every other device out, after one more
  question. In the text client: /devices, and /devices end yes.
- "My profile..." in the Amigram menu shows your name and bio as
  Telegram has them, and changes either: Name... asks the first and
  the last name, Bio... a few words (70 letters at most). In the text
  client: /profile, /profile name First Last, /profile bio text
  (/profile bio alone clears it).
- "Contact..." in a person's row menu asks Telegram whether they are in
  your contacts. If not, it puts them in under the name Telegram has for
  them, or one you type, and asks whether they may see your phone
  number; if they are, it renames them there or takes them out. In the
  text client: /addcontact (or /addcontact First Last) and /delcontact.
- "Log out..." ends the session at Telegram and removes what Amigram
  keeps of the account on this computer (telegram-auth.bin, chat list,
  hidden chats, avatars, cached photos; downloads and settings stay),
  then quits; the next start shows the login. When Telegram cannot be
  reached it offers to remove those files from this computer anyway
  (the session then stays among your devices until you end it from
  the phone).

ARexx
- The program has an ARexx port named AMIGRAM (AMIGRAM.1 for a second
  copy), for scripts and the Shell:
      rx "address AMIGRAM 'SHOW'"
  SHOW brings the window up, from its icon too; HIDE leaves it on its
  icon; OPEN <name> opens the chat with that name, or the first whose
  name starts with it or contains it; QUIT ends the program.
- UNREAD, CHAT and VERSION answer with a text in RESULT (the script
  needs "options results"): how many unread messages there are, the
  name of the open chat, the program's version. UNREAD <chat> counts
  those of one chat, its whole name as for SEND: UNREAD "Mario Rossi".
- CHATS answers with the chat list, a line a chat: its name, a TAB and
  its unread count (code 5 while the list shows search results or a
  forum's topics). LAST answers with the open chat's newest message:
  who wrote it, a TAB and the text on one line; empty with no chat
  open. For example:
      rx "options results; address AMIGRAM 'LAST'; say result"
- NEWS answers with the last news told, as a pop-up would: the chat's
  name, a TAB and the text ("Sender: text" in a group); empty before any.
- "Script for new messages..." in the settings picks an ARexx script
  that news runs, as a pop-up would come (not for muted chats): ARexx
  runs it with the chat's name as its argument (PARSE ARG chat) and
  AMIGRAM as its host, so 'NEWS' reads the rest. For example:
      /* news.rexx */
      options results
      parse arg chat
      'NEWS'
      parse var result . '09'x text
      f = 'RAM:news.log'
      if ~open('l', f, 'A') then call open('l', f, 'W')
      call writeln('l', chat ':' text)
      call close('l')
  ARexx must be running (RexxMast); a script still running when more
  news comes is not started again and again.
- Four more scripts can be picked under it, each run with one word as
  its argument: "Script at start..." (START) when the chats are on show,
  "Script when offline..." (OFFLINE) once each time the connection is
  lost, "Script when back online..." (ONLINE) when it comes back, "Script
  at quit..." (QUIT) when the program ends. One script can serve all
  four and look at the word. The one at quit cannot use the port, which
  is closed by then, and the program waits for it five seconds at most.
- SEND <chat> <text> sends a message: SEND "Mario Rossi" build done.
  The chat's name must be the whole name, in quotes if it has spaces.
  It is switched off until you allow it: any program on your machine
  could otherwise write as you.
- SENDFILE <chat> <file> sends a file, under the same switch and with
  the chat's name as for SEND: SENDFILE "Mario Rossi" RAM:log.txt. A
  JPEG or PNG picture goes as a photo; with DOCUMENT after its name it
  goes as a file. CAPTION and a text, last, write that text under it:
  SENDFILE "Mario Rossi" RAM:pic.jpg CAPTION My Amiga. The script goes
  on when the file has gone up, or could not.
- MARKREAD <chat> marks a chat as read without opening it, its whole
  name as for SEND. MESSAGES answers with the ten newest messages of the
  open chat, the oldest first, each as LAST has it; MESSAGES 30 with
  thirty, as far as they are in the window. MESSAGES <chat> asks
  Telegram for those of another chat, which is neither opened nor
  marked as read: MESSAGES "Mario Rossi", or MESSAGES "Mario Rossi" 5.
  At most 12 of them come on MorphOS, 30 on a 68k machine, 60 on the
  others; of a forum, those of all its topics. STATUS answers ONLINE,
  OFFLINE or LOGIN, and HELP with all the commands, one a line.
- CONTACTS answers with the names in the address book of the account, one
  a line, by name; of a large one the first 128 (64 on a 68k machine).
- The result code is 0; 5 when no chat has that name, for SENDFILE
  while another file goes up, or for CONTACTS while the list shows
  search results; 10 for an unknown command, a missing
  argument, or SEND and SENDFILE while sending is switched off; 20 when
  Telegram could not be reached or the file could not be sent.
- The two switches are in the settings: "ARexx port" and "Scripts may
  send messages". The port is on and sending is off until you change
  them.
EOT
}

manual_window_it() {
    [ "$gui_icon" = "1" ] || return 0
    cat <<EOT
Usare la finestra
-----------------
Chat
- A sinistra la lista chat, a destra la chat aperta. I tasti da F1 a F10
  aprono le chat da 1 a 10, Shift+F1..F10 quelle da 11 a 20.
- Ogni chat mostra i messaggi non letti finche' non la apri, qui o su
  un altro dispositivo.
- Sotto il nome di una chat c'e' il suo ultimo messaggio, con il nome
  di chi l'ha scritto in un gruppo e "You:" davanti ai tuoi.
  "Settings > Previews in the chat list" toglie quelle righe.
- Sotto il nome di una persona, l'intestazione della chat aperta dice
  quando e' stata qui l'ultima volta ("online", "last seen at 14:05",
  "last seen recently"), per quanto le sue impostazioni di privacy
  lasciano dire a Telegram.
- La casella di ricerca in alto a sinistra trova una chat su Telegram
  quando premi Invio, e la aggiunge alla lista.
- Del, Amiga-destro+R o "Remove chat from list" toglie una chat. La
  ricerca la trova ancora, segnata (hidden), e aprirla la rimette in
  lista. Trascina le chat per cambiarne l'ordine. Le chat fissate
  restano in cima: trascinane una fra le altre per cambiare l'ordine
  dei pin, anche su Telegram.
- Il tasto destro su una chat della lista apre il suo menu: Pin,
  Archive, Mark as read o unread, Remove chat, Mute... o Unmute, Enable
  ring (gruppi e canali), Sound..., Show hidden messages, Block... (una
  chat con una persona), e Leave... o Delete chat... Anche i Messaggi
  salvati (Saved Messages) si possono fissare.
- Una chat archiviata lascia la lista per l'Archivio, che si apre da
  Chats > Archived chats (Amiga+A) o con un clic sulla riga "Archived
  chats" in cima alla lista. Quella riga dice quante chat archiviate
  hanno qualcosa da leggere, in grigio se sono tutte silenziate.
  Nell'Archivio la riga in cima dice "Torna alle chat": un clic, o ESC,
  riporta alle chat. Un Archivio grande mostra le chat piu' recenti e
  finisce con "More archived chats...": un clic elenca le altre, un clic
  su una la apre, ESC torna all'Archivio.
- Le cartelle di chat create su Telegram (sul telefono) compaiono come
  una riga sopra la lista, "Cartella: Tutte le chat" o il nome della
  cartella: un clic elenca le cartelle, e Chat > Cartella successiva
  (Amiga+.) e Cartella precedente (Amiga+,) le scorrono. Una cartella
  mostra le sue chat, prima quelle fissate in essa; la scelta resta per
  il prossimo avvio. Una chat che la cartella nomina ma che la lista
  non ha ancora arriva con Ricarica l'elenco chat o con una ricerca. Il
  client testuale ha /folders e /folder n.
- Chat > Rubrica... mette la tua rubrica nella colonna di sinistra, per
  nome; un clic apre la chat con quella persona, anche se non le hai
  mai scritto, e ESC torna alle chat. Un clic destro su un nome da' il
  suo menu: Apri la chat, Contatto... (rinomina o togli) e Blocca.... Un
  contatto il cui account e' stato eliminato si legge "Account
  eliminato". Una rubrica grande mostra i primi
  nomi (la riga di stato dice quanti su quanti): Cerca in tutte le chat
  (Amiga+G) trova gli altri. Il client testuale ha /contacts: scrivi il
  numero di un nome per aprirne la chat.
- Membri... nel menu della riga di un gruppo o di un canale chiede
  quali: Tutti, Admin, Rimossi (chi un admin ha tolto, lo vede un
  admin) o Cerca... (parte di un nome). Stanno nella colonna di
  sinistra come la rubrica, con proprietario, admin, limitato o rimosso
  scritto sotto il nome; un clic apre la chat con quella persona, ESC
  torna. Gruppi in comune... nel menu della riga di una persona elenca
  i gruppi e i canali che avete in comune. Il client testuale ha
  /members (/members admins, /members removed, /members nome) e
  /common.
- In un gruppo o canale che gestisci, il menu della riga di un membro
  ha quello che fa un admin: Rimuovi..., Tieni fuori per un po'... (un
  giorno, una settimana, un mese), Limita... (interruttori per cio'
  che puo' ancora mandare, poi per quanto), Riammetti o Togli i
  limiti, Nomina admin... o Diritti di admin... (interruttori per i
  diritti che hai tu, e in un gruppo un titolo accanto al nome) e
  Togli da admin... Ognuno chiede prima, poi l'elenco si rilegge. Solo
  nella finestra.
- Dove puoi cambiare un gruppo o un canale, il menu della sua riga ha
  Modifica gruppo... (o Modifica canale...): Nome, Descrizione o
  Immagine. Il nome e la descrizione si presentano pronti da cambiare;
  l'immagine e' una nuova da un file (JPEG o PNG, al massimo 10 MiB),
  quella di prima (com'era) o si toglie. Impostazioni... mostra come
  e' impostato e lo cambia: il link pubblico (t.me/nome, vuoto per
  privato), cosa puo' fare ogni membro, la modalita' lenta, quali
  reazioni si possono usare, dopo quanto i messaggi si cancellano da
  soli e, per un canale, il gruppo di discussione e se i post portano
  il nome dell'admin. Inviti... elenca i tuoi link d'invito: Nuovo...
  ne crea uno (per sempre, un giorno, una settimana o un mese; si entra
  subito, chiunque o 1, 10 o 100 persone, oppure si chiede prima a un
  admin), Mostra... disegna un link come codice QR da inquadrare col
  telefono (Copia lo mette negli appunti), Revoca... ne ferma uno,
  Richieste... mostra chi chiede di entrare: farli entrare tutti,
  rifiutarli tutti, o vederli nell'elenco e rispondere a ognuno dal suo
  menu (Accetta, Rifiuta). Solo nella finestra.
- In un gruppo o canale che gestisci, il menu della riga ha Azioni
  recenti...: cosa hanno fatto li' admin e membri negli ultimi due
  giorni, quindici alla volta, le piu' recenti prima (Piu' vecchie per
  le altre). Filtri... ne mostra solo alcuni tipi (chi entra ed esce,
  membri rimossi e limitati, admin, nome e immagine, impostazioni,
  messaggi fissati, modificati ed eliminati, link d'invito, chiamate),
  Cerca... solo quelle che contengono certe parole. Solo nella
  finestra.
- Chat > Nuovo gruppo... e Nuovo canale... ne creano uno tuo: un nome
  (e per un canale una descrizione), poi i tuoi contatti compaiono
  nella colonna di sinistra e il menu di ognuno ha Aggiungi a <nome>;
  ESC quando hai finito. Aggiungi membri... nel menu della riga di un
  gruppo fa lo stesso dopo. A chi permette solo ad alcuni di
  aggiungerlo conviene mandare un link d'invito. Solo nella finestra.
- Amigram > Privacy... mostra chi puo' vedere numero, ultimo accesso,
  immagine, bio e data di nascita, inoltrare i tuoi messaggi,
  chiamarti, aggiungerti ai gruppi e mandarti vocali, ognuno con le sue
  eccezioni ("Nessuno (+8)" vuol dire nessuno tranne otto persone), e
  dopo quanto un account inattivo viene eliminato. Cambia... ne sceglie
  uno e lo mette a Tutti, I miei contatti o Nessuno; poi compaiono le
  persone a cui e' sempre o mai consentito, Consenti a... e Non
  consentire a... ne aggiungono dai tuoi contatti (il loro menu nella
  colonna di sinistra; ESC quando hai finito) e Togli le eccezioni le
  azzera. Bloccati... elenca chi hai bloccato e ne sblocca uno; Siti...
  elenca i siti in cui sei entrato con Telegram e ti scollega da uno o
  da tutti. Solo nella finestra.
- Amigram > Sicurezza... mostra se il tuo account ha una password in
  due passaggi (chiesta quando entri da un nuovo dispositivo), il suo
  suggerimento e l'email di recupero. Password... la imposta, la
  cambia, aggiunge un'email di recupero o la toglie; su un 68k il
  calcolo della chiave richiede un po'. Codice d'accesso... fa chiedere
  ad Amigram un tuo codice a ogni avvio, prima di mostrare le chat.
  Blocca solo la finestra: non cifra i tuoi file. Se lo dimentichi,
  cancella data/telegram-passcode.txt. Solo nella finestra.
- Amigram > Il mio profilo... mostra nomi, biografia, nome utente,
  compleanno e canale personale. Cambia... ne cambia uno, o il colore
  del tuo nome. Immagine... manda una tua nuova immagine: qualsiasi
  immagine leggano i tuoi datatype; se non e' quadrata chiede quale
  parte tenere. Solo nella finestra.
- Impostazioni > Tema cambia i colori della finestra: Scuro, Chiaro,
  Workbench, MagicWB, i colori del tuo schermo, o un tema del cassetto
  Skins (Example.skin spiega come farne uno). Impostazioni > Carattere
  sceglie il carattere di elenchi e messaggi. Impostazioni > Sfondo
  della chat... mette una tua immagine dietro i messaggi: una piccola
  si ripete, una grande riempie la chat. Solo nella finestra.
- Ctrl+Tab apre la chat seguente, Ctrl+Shift+Tab la precedente.
  Ctrl+S mette da parte quello che stai scrivendo e lo riprende, qui
  o in un'altra chat.
- Modifica > Media della chat... elenca foto, video, file, link,
  messaggi vocali, musica o GIF della chat aperta, e Modifica >
  Messaggi fissati i suoi messaggi fissati: un clic mostra la chat in
  quel punto, ESC riporta le chat. Chat > Chiamate elenca allo stesso
  modo le tue chiamate.
- Dadi... nella graffetta lancia un dado, le freccette, una palla o la
  slot machine (lancia Telegram, tutti vedono lo stesso risultato);
  Contatto... manda un nome e un numero come scheda contatto.
- Modifica > Vai alla data... apre un calendario: clicca un giorno (le
  frecce cambiano mese) e la chat si mostra da quel giorno in poi.
- Un'immagine copiata negli appunti (con Copia di MultiView, per
  esempio) si manda con Incolla (Amiga+V) in una chat: si apre la
  finestra di invio foto.
- Nei Messaggi salvati, Modifica > Salvati per origine... elenca le
  chat da cui vengono i messaggi; scegline una per vedere solo quelli.
- Nella chat di un bot la "/" dopo la graffetta elenca i comandi del
  bot: quello che scegli viene mandato al bot.
- Dopo che la rete e' caduta, o quando arrivano molti messaggi insieme,
  la chat aperta si rimette in pari senza buchi, e un canale o un gruppo
  riceve anche le modifiche e le cancellazioni perse.
- La piccola freccia accanto a un post di un canale lo inoltra:
  cliccala e scegli la chat.
- Impostazioni > Tasti dei menu... da' a una voce il tasto Amiga che
  vuoi: scegli il menu, la voce, poi scrivi una lettera, una cifra o un
  segno (vuoto per nessuno, * per quello di partenza).
- Quello che lasci scritto in una chat resta come sua bozza, anche su
  Telegram, con il messaggio a cui risponde, e la lista chat la mostra.
  Anche i Messaggi salvati tengono la loro.
- Mute... chiede per quanto: un'ora, otto ore, o finche' non togli il
  silenzioso. Il silenzioso va a Telegram, quindi lo seguono anche gli
  altri tuoi dispositivi.
- Il client testuale fa lo stesso per la chat aperta con /mute (per
  sempre, oppure /mute 1h, /mute 8h, /mute 2d), /unmute, /markread e
  /markunread.
- Leave... e Delete chat... tolgono la chat dal tuo account su
  Telegram, dopo una domanda. Per una chat con una persona la domanda
  e' se i messaggi spariscono per tutti e due o solo per te. Nessuna
  delle due si puo' annullare.
- Block... impedisce a una persona di scriverti, su tutti i tuoi
  dispositivi, dopo una domanda. Prima viene chiesto a Telegram se e'
  gia' bloccata, e da allora il menu dice Unblock. Il client testuale
  ha /block e /unblock per la chat aperta.
- Una chat silenziata su Telegram lo mostra nell'elenco: il numero dei
  non letti e' grigio invece che azzurro, e se non c'e' niente da
  leggere un piccolo altoparlante barrato sta a destra della sua riga.
  I segni compaiono nei primi momenti dopo l'avvio.
- I Messaggi salvati, l'ultima chat, sono il tuo cloud: mandaci file o
  appunti dal telefono o dal PC e riprendili sull'Amiga, o al contrario.
  Non si possono togliere.

Messaggi
- Scorri con la rotella, la barra o le frecce. In cima si caricano i
  messaggi piu' vecchi e il punto in cui eri resta fermo.
- Clicca la riga di input per scrivere; un click dentro il testo sposta
  il cursore. Invio manda, Shift+Invio va a capo. Un messaggio che non
  si riesce a mandare resta nella riga di input, e la riga di stato
  dice perche'.
- Un testo piu' lungo di un messaggio, per esempio un lungo incolla,
  parte come piu' messaggi, ognuno tagliato dove finisce una riga o una
  parola. Se uno non parte, il resto rimane nella riga di input.
- Clicca un messaggio per rispondere. Il tasto destro su un messaggio
  apre il suo menu: React..., Reply, Forward to Saved, Forward to..., e
  sui tuoi messaggi Edit e Delete (per tutti).
- In una chat con una persona Delete c'e' su ogni messaggio, anche sui
  suoi, e chiede come: per te e per l'altra persona, o solo per te.
- Un messaggio inoltrato dice da dove viene, "Forwarded from ...", in
  una riga sopra. Uno modificato ha "edited" accanto all'ora. Un post
  di un canale mostra quanti l'hanno visto, accanto a un piccolo
  occhio.
- Alt+Invio, o Shift tenuto mentre clicchi Send, manda il messaggio
  senza suono per gli altri. Il client testuale ha /silent testo.
- "Settings > Show others when I type" dice alle persone della chat
  che stai scrivendo, come fanno gli altri client. Su una macchina
  68k e' spento finche' non lo accendi.
- Su un tuo messaggio in un gruppo il menu ha "Who read...": chi l'ha
  letto e quando. Telegram lo dice nei gruppi piccoli, per una
  settimana.
- Su un messaggio con delle reazioni il menu ha "Who reacted...": chi
  ha lasciato ogni reazione. Telegram lo dice nelle chat con una
  persona e nei gruppi; le reazioni di un canale sono solo numeri.
- I bottoni di un bot stanno sotto il suo messaggio, una riga per
  fila: [Yes] [No]. "Buttons..." nel menu del messaggio li mette al
  posto del menu; un clic ne preme uno. La risposta del bot compare
  nella riga di stato, o in un requester; un bottone che apre un link
  prima chiede, e mostra il link. I bottoni che vogliono l'app di
  Telegram (web app, pagamenti, giochi) lo dicono. Nel client testuale
  /press elenca i bottoni dell'ultimo messaggio che ne ha, e /press 2
  preme il secondo.
- Un post di un canale che accetta commenti dice quanti ne ha accanto
  alle visualizzazioni, e "Comments..." nel suo menu li apre. Quello
  che scrivi li' e' un commento al post; Esc torna al canale.
- Un clic su un link a una chat pubblica di Telegram (t.me/nome) apre
  quella chat in Amigram, al messaggio che il link indica; gli altri
  link vanno al browser come prima.
- "Translate", nel menu di un messaggio scritto da un altro, chiede a
  Telegram il testo nella lingua che Amigram parla e lo mostra in un
  requester. Nel client testuale /translate lo fa per l'ultimo
  messaggio ricevuto.
- Una chat con messaggi fissati mostra l'ultimo sotto l'intestazione,
  "Pinned:" e come comincia; un click mostra la chat attorno a quel
  messaggio, e il click dopo quello fissato prima. Pin e Unpin sono nel
  menu di un messaggio. Pin chiede come: in una chat con una persona
  per tutti e due o solo per te; in un gruppo o in un canale, dove
  fissa solo chi puo', avvisando i membri o in silenzio.
- In un gruppo o in un canale, sul messaggio di un altro c'e' Hide
  message: esce dalla chat e resta fuori. "Show hidden messages" nel
  menu della chat lo riporta. In un gruppo semplice Telegram lo cancella
  anche per te su tutti i dispositivi, e non si torna indietro. Nel
  client testuale ci sono /hide (l'ultimo messaggio ricevuto, o
  /hide <id>) e /unhide.
- In un gruppo il menu del messaggio di un altro ha Message <nome>:
  apre una chat privata con quella persona. La chat entra nell'elenco
  se non c'era, e non parte niente finche' non scrivi.
- Una spunta vuol dire inviato, due spunte azzurre letto.
- Nei gruppi "<nome> is typing..." dice chi sta scrivendo. Mentre la
  finestra e' in primo piano il tuo account risulta online, come con le
  app ufficiali (Telegram dice chi sta scrivendo solo a un account
  online); iconificata, dietro altre finestre o chiusa, non piu'.
- Per menzionare qualcuno in un gruppo scrivi @ nella riga di input: si
  apre un elenco di persone, per primo chi ha scritto da poco; continua
  a scrivere per restringerlo per nome o username (da tre lettere in su
  Telegram cerca fra i membri quelli che corrispondono). L'elenco
  mostra otto persone alla volta e scorre: Su/Giu' o la rotella lo
  percorrono, Invio, Tab o un click inserisce, Esc chiude. Chi ha uno
  username viene scritto come @username; chi non lo ha viene scritto
  col nome, e il messaggio gli arriva lo stesso come menzione finche' il
  nome resta com'e' stato inserito.
- La formattazione si puo' scrivere: **grassetto**, __corsivo__,
  ++sottolineato++, \`codice\`, ~~barrato~~, ||spoiler||, e tre accenti
  gravi prima e dopo un blocco di codice. Quando il messaggio parte i marcatori
  escono dal testo e gli altri client mostrano gli stili. Uno spoiler,
  mandato o ricevuto, e' coperto da una barra finche' non si fa click
  sul suo messaggio. Delle parole diventano un link con
  [parole](https://indirizzo), e un blocco di codice dice il suo
  linguaggio subito dopo il marcatore di apertura (\`\`\`c, il codice
  dalla riga dopo). Un link con parole proprie, mandato o ricevuto, le
  mostra sottolineate con un numero, e l'indirizzo su una riga sotto il
  testo: un click sulle parole o sull'indirizzo lo apre. Un marcatore
  vale solo
  all'inizio e alla fine di una parola, e uno stile di una riga finisce
  su quella riga: cosi' 2 ** 3, a || b o __init__.py partono come sono.
  "Settings > Markdown formatting" lo spegne, e allora tutto parte
  com'e' scritto.
- Edit riporta un messaggio nella riga di input con la sua
  formattazione scritta con quei marcatori, cosi' salvandolo gli stili
  restano. Dove non si puo' (un grassetto in mezzo a una parola, per
  esempio) torna il testo semplice e la riga di stato dice che il
  salvataggio cambia la formattazione. INVIO su un testo che non hai
  cambiato non manda niente; se una modifica non si salva il testo
  resta nella riga di input.
- Trascina sul testo per selezionarlo. Amiga-destro+C copia,
  Amiga-destro+X taglia dalla riga di input, Amiga-destro+V incolla; il
  menu Edit fa lo stesso. Rispondi su un messaggio con una parte
  selezionata cita quella parte: la risposta la mostra sopra il tuo
  testo, su ogni dispositivo. Una parte che Telegram non ritrova nel
  messaggio (un segno che l'Amiga non sa mostrare) parte senza
  citazione, e la riga di stato lo dice.
- Le reazioni compaiono sotto un messaggio con il loro numero, la tua
  evidenziata. React... apre una griglia con le reazioni che la chat
  permette: un click ne aggiunge una, un click sulla tua la toglie. Se
  la chat ne permette piu' di dieci, l'ultima casella e' una freccia che
  le apre tutte. Nel client testuale /react <nome> reagisce all'ultimo
  messaggio ricevuto, /reactions elenca i nomi e /ids mostra i numeri
  dei messaggi che /react <id> <nome>, /forward e /forwardto accettano.
- I messaggi modificati da un altro dispositivo cambiano anche qui.
- Find in chat (menu Edit, Amiga+S) cerca nei messaggi della chat
  aperta su Telegram: scrivi le parole nella casella di ricerca e premi
  Invio. I messaggi trovati prendono il posto dell'elenco delle chat,
  dal piu' recente; un click o Invio su uno mostra la chat attorno a
  quel messaggio. Se sono piu' di una pagina, l'ultima riga, More
  results..., porta i piu' vecchi. Find in all chats (Amiga+G) cerca
  allo stesso modo in tutte le chat. Esc chiude la ricerca.
- Una data scritta in Find in chat, 12/11/2026 o 12.11.26 o 2026-11-12,
  mostra la chat da quel giorno in poi.
- Un gruppo diviso in argomenti (topic) si apre su General, il suo
  argomento principale, con l'elenco degli argomenti al posto
  dell'elenco delle chat: prima All chats, che torna indietro, poi ogni
  argomento con l'ultimo messaggio, l'ora e i non letti. Un click,
  Invio o un tasto F apre un altro argomento: l'intestazione dice quale
  e' aperto, e cio' che scrivi, alleghi o proponi come sondaggio va
  li'. Esc o All chats riporta le chat; un click sulla riga del gruppo
  mostra di nuovo i suoi argomenti. Chats > New topic... crea un
  argomento nel gruppo aperto e lo apre; il tasto destro sulla riga di
  un argomento lo rinomina (Rename topic...) o lo chiude (Close topic:
  poi ci scrivono solo gli admin; Reopen topic lo riapre), per quanto
  Telegram te lo consente. Il testo lasciato in un argomento resta come
  sua bozza, qui e sul telefono: la sua riga la mostra dopo "Draft:", e
  torna quando l'argomento si riapre. Nel client testuale /topics li
  elenca (un argomento con una bozza dice [draft]) e /topic n legge
  solo quello; /topic da solo torna a tutti. /topic new <nome> crea un
  argomento e ci entra; /topic rename <nome>, /topic close e /topic
  reopen agiscono sull'argomento scelto.
- Per agire su piu' messaggi insieme scegli Select nel menu di uno di
  loro, o fai click a sinistra della sua bolla: viene segnato, e un
  click su un altro messaggio lo segna o gli
  toglie il segno; Shift+click segna tutto dal messaggio cliccato per
  ultimo fino a quello. La riga di input lascia il posto a una barra
  che dice quanti sono selezionati, con Forward, Delete e Cancel; anche
  Esc annulla, e cosi' aprire un'altra chat. Forward chiede la chat e
  li manda in ordine. Delete chiede una volta sola per tutti: in un
  gruppo i tuoi messaggi spariscono per tutti e quelli degli altri
  vengono nascosti qui; in una chat con una persona chiede se vanno via
  per tutti e due o solo per te.
- Un sondaggio mostra la domanda e le risposte, numerate. Per votare
  apri il menu del messaggio del sondaggio (tasto destro) e scegli
  Vote...: le risposte prendono il posto del menu, e un click vota. Se
  il sondaggio permette piu' risposte ognuna ha un segno, un click lo
  cambia, e Send vote le manda. Dopo il voto il messaggio mostra la
  percentuale di ogni risposta e il numero dei voti, e segue i voti
  degli altri finche' la chat e' aperta. Take back vote, nello stesso
  menu, lo ritira; la risposta data a un quiz resta, e il quiz mostra
  allora la sua spiegazione, se ne ha una, su una riga che comincia con
  "Why:". Un sondaggio con i voti pubblici lo dice accanto al numero
  dei voti e, dopo che hai votato, il suo menu ha "Who voted...", che
  elenca chi ha votato sotto ogni risposta. Nel client testuale
  /vote 2 vota la seconda risposta dell'ultimo sondaggio mostrato
  (/vote 1 3 dove se ne possono scegliere piu' d'una), /vote none
  ritira il voto e /voters elenca chi ha votato, dove i voti sono
  pubblici.
- "Create poll..." nel menu Chats crea un sondaggio nella chat aperta:
  una domanda, da due a dieci risposte, e tre interruttori. "Several
  answers" permette di scegliere piu' risposte; "Public votes" fa
  vedere a tutti chi ha votato cosa (altrimenti i voti sono anonimi);
  "Quiz" rende giusta una sola risposta: si sceglie con le frecce
  accanto all'interruttore, scrivendo il suo numero mentre
  l'interruttore e' selezionato, o con un click sull'etichetta della
  risposta. Su uno schermo con abbastanza spazio il quiz ha anche la
  riga "Why", per la spiegazione mostrata a chi ha risposto. TAB o i
  tasti cursore passano da una riga all'altra, INVIO va alla successiva
  e, su Create, lo manda. Telegram accetta i sondaggi nei gruppi e nei
  canali, non nella chat con una persona sola.
- Stop poll, nel menu di un sondaggio fatto da te, lo chiude dopo una
  conferma: nessuno puo' piu' votare, il messaggio mostra i risultati
  finali, e un sondaggio fermato non si riapre.

Emoji
- La faccina accanto a Send, o "Insert emoji..." (Amiga+E), apre il
  pannello: prima le emoji recenti, poi tutte. Un click inserisce
  un'emoji, Invio manda il messaggio, Esc chiude. Da tastiera le
  frecce mostrano un riquadro e lo spostano, e Invio inserisce l'emoji
  nel riquadro; dopo, Invio torna a mandare.
- Con "Settings > Emoticons become emoji", un :) :D ;) :P :( :'( :O :*
  <3 o xD scritto diventa la sua emoji dopo uno spazio o all'invio.
  Backspace subito dopo lo annulla.
- Con "Settings > Enable emoji" spento, le emoji diventano emoticon
  testuali.
- Gli sticker mostrano la loro immagine dove il sistema ha un datatype
  WEBP (AROS ce l'ha; su AmigaOS e MorphOS va installato), sullo sfondo
  della chat e senza fumetto. Senza datatype, o con "Settings > Sticker
  pictures" spento, uno sticker mostra l'emoji che rappresenta. Sotto
  il 68040 l'interruttore e' spento finche' non lo accendi: li' un WEBP
  si legge in qualche secondo.$webp_manual_it

Foto e anteprime
- Le foto compaiono nel messaggio, prima sfocate, poi nitide. I video
  mostrano un fotogramma e i link un'anteprima, allo stesso modo.
- Clicca una foto per vederla piu' grande. "Settings > Full-size
  photos" apre la copia piu' grande che lo schermo puo' mostrare. "Save
  photo as..." (tasto destro, o S nel visualizzatore) la salva nel suo
  formato.
- Un album, cioe' le foto o i file mandati insieme, si vede come un
  blocco unico: le parti vicine, il nome di chi scrive sopra la prima e
  l'ora sotto l'ultima.
- Con "Settings > Show inline photos" spento, le foto restano etichette
  [Photo] e non si carica niente in sottofondo; clicca un'etichetta per
  vedere quella foto.
- Con "Settings > Show avatars" spento, le chat tengono le iniziali
  colorate e non si scaricano le foto profilo.
- Foto, emoji e avatar partono spenti sugli schermi AGA/ECS/OCS (OS4
  classic compreso) e sulle CPU 68k sotto il 68040. Una scelta nel menu
  Settings vale al posto di questa e resta memorizzata.
- "Settings > Photo dithering" (Full, Light, Off) vale per gli schermi a
  palette. Gli schermi RTG di MorphOS, AmigaOS 4 e AROS usano i colori
  veri.
- "Settings > Photo cache limit" tiene photos/ entro 10, 50 (il valore
  di partenza) o 200 MB, oppure Unlimited. "Clear cache..." svuota
  photos/ e non tocca avatars/.

File
- Un file compare come [File: nome (dimensione)]. Tasto destro >
  Download lo salva in downloads/, o nel cassetto scelto con "Settings >
  Download drawer..." (RAM: e' molto piu' veloce di un disco lento, e un
  riavvio la svuota). Un file mandato senza nome ne prende uno dal suo
  tipo, come video_1a2b3c4d.mp4.
- Quando un file e' stato scaricato, il menu del suo messaggio offre
  Open e Show in drawer al posto di Download. Open passa il file al
  Workbench, come un doppio click sulla sua icona; Show in drawer apre
  il cassetto in cui si trova, con l'icona del file selezionata su
  AmigaOS 3.5 e successivi e su AmigaOS 4 (con tutti i file in vista
  quando il file non ha un'icona, dalla 3.9; MorphOS e AROS aprono il
  cassetto senza selezionare). Un programma viene avviato solo dopo la tua
  conferma: avvialo solo se ti fidi di chi l'ha mandato. Su un Workbench
  che non sa aprire i file per conto di un programma (3.0, 3.1) Open
  passa a MultiView quello che MultiView sa mostrare, e altrimenti la
  riga di stato dice dov'e' il file. Se sposti o cancelli il file, il
  menu torna a offrire Download.
- Un video, un'animazione, un messaggio vocale o un file audio ha Play
  in cima al suo menu: viene scaricato se non c'e' ancora e poi aperto
  da solo, dal programma scelto con "Settings > Media player..."
  (MPlayer, per esempio, che suona anche i vocali) o, se non ne hai
  scelto uno, dal Workbench, con quello che il sistema usa per quel
  tipo di file. Quando il file c'e' gia', Play prende il posto di Open.$voice_it
- Manda un file con "Send file..." (Amiga+F) o trascinandone l'icona
  sulla finestra: fino a $upload_limit su questa build. "Send photo..."
  (Amiga+P) manda un JPEG o un PNG come foto, e un'immagine trascinata
  chiede Photo, File o Cancel. Un'immagine si riconosce dal contenuto:
  il nome non ha bisogno di .jpg o .png. La graffetta a sinistra della
  riga di input apre un piccolo menu con le stesse due, Photo... e
  File..., e Poll... dove Telegram accetta i sondaggi, poi Sticker...,
  GIF... e Posizione... (sotto), Invia piu' tardi... e Programmati...
  (sotto); un tasto qualsiasi o un click altrove lo chiude. Telegram puo' ricodificare le foto in JPEG: manda
  un PNG come File per tenerlo com'e'. Una foto oltre 10 MiB parte come
  file.
- Invio programmato: scrivi il messaggio, poi scegli "Invia piu'
  tardi..." sotto la graffetta e scrivi quando parte: 21:30 (oggi, o
  domani se quell'ora e' passata), 28/11 21:30 o 28/11/2026 21:30, fino
  a un anno avanti. Lo tiene Telegram e lo manda a quell'ora, anche con
  questo computer spento. "Programmati..." sotto la graffetta elenca i
  messaggi della chat in attesa, il piu' vicino per primo: sceglierne
  uno lo manda subito o lo cancella.
- Sticker, GIF e luoghi: sotto la graffetta, Sticker... elenca i tuoi
  sticker preferiti e recenti, ognuno con la sua emoji, e GIF... le tue
  GIF salvate, con "Da un file..." in fondo per una GIF sul disco (un
  file il cui nome finisce in .gif parte sempre come GIF). Scegline uno
  e va alla chat aperta. Posizione... chiede un luogo come latitudine,
  longitudine in gradi (45.4642, 9.19; sud e ovest sotto zero) e lo
  manda come punto sulla mappa di Telegram. Uno sticker o una GIF che
  ti hanno mandato hanno "Manda questo sticker" o "Manda questa GIF"
  nel loro menu.
- Piu' file insieme: nel requester tieni premuto Shift e fai click su
  piu' di uno, trenta al massimo, oppure lascia piu' icone insieme
  sulla finestra. Le foto scelte insieme con "Send photo..." partono
  come album: una finestrella chiede la didascalia, che va sulla prima
  foto, e offre Album, Files o Cancel. Gli altri file, o foto e altri
  file insieme, partono come album di file, raggruppati come fanno i
  client ufficiali. Un album ne tiene dieci al massimo: di piu'
  partono come piu' album, la didascalia sul primo.$drop_note_it
  Vanno tutti nella chat che era aperta
  quando li hai scelti, anche se nel frattempo ne apri un'altra. La
  riga di stato dice quale sta salendo (2/5), ed Esc li ferma tutti;
  un file che non si puo' mandare viene lasciato fuori e gli altri
  partono lo stesso.
- La riga di stato mostra avanzamento e velocita', ed Esc annulla.
  Durante un trasferimento puoi continuare a scrivere.

Notifiche
- "Settings > Notifications" sceglie fra niente, il numero nel titolo
  della finestra, il numero con un pop-up, e un pop-up con il testo.
- Con Beep acceso, una chat che suona fa sentire il campanello interno
  o un file scelto con "Sound file..." (IFF 8SVX, o WAV dove un datatype
  lo legge, fino a 1 MB). Il cassetto sounds/ ne ha sei per cominciare.
- Le chat dirette suonano; gruppi e canali restano zitti finche' non
  scegli Enable ring nel loro menu. Una chat silenziata in Telegram resta
  silenziata anche qui. Nel client testuale /ring on e /ring off fanno
  lo stesso per la chat aperta.
- "Settings > Pause between sounds" fa tacere una chat per un po' dopo
  che ha suonato: spenta (di serie: suona ogni messaggio), 5, 10 o 30
  secondi, oppure un minuto. Il client testuale segue la stessa
  impostazione.

Impostazioni
- "Settings..." nel primo menu (Amiga+T) apre le impostazioni sopra la
  chat: ogni preferenza e' una riga. Su e Giu' si spostano, SPAZIO,
  INVIO o un click cambiano la riga, SINISTRA e DESTRA fanno girare una
  scelta indietro e avanti. Lo chiudono il pulsante Close in alto a
  destra, ESC, o un click sull'elenco delle chat. Dove questo manuale
  dice "Settings > ...", e' una riga di quel pannello.$update_manual_it

Finestra e schermo
- La finestra ricorda dimensione e posizione
  (data/telegram-gui-win.txt).
- "Settings > Use own screen" apre il client su uno schermo suo; se lo
  schermo non si apre, torna alla finestra.
- "Iconify" (Amiga+I) lascia un'icona sul Workbench; doppio click per
  tornare. Con il tooltype ICONIFY nell'icona da cui avvii Amigram
  (Icone > Informazioni... sul Workbench) parte gia' cosi': la
  finestra si apre, si collega e lascia il posto all'icona.
- "Devices..." elenca dove e' aperto il tuo account: il programma, la
  macchina, il luogo e quando e' stato usato l'ultima volta, con una
  stella su questo. "End the others" fa uscire tutti gli altri
  dispositivi, dopo un'altra domanda. Nel client testuale: /devices, e
  /devices end yes.
- "Il mio profilo..." nel menu Amigram mostra nome e bio come li ha
  Telegram, e cambia l'uno o l'altra: Nome... chiede nome e cognome,
  Bio... due parole (al massimo 70 lettere). Nel client testuale:
  /profile, /profile name Nome Cognome, /profile bio testo (/profile bio
  da solo la cancella).
- "Contatto..." nel menu della riga di una persona chiede a Telegram se
  e' nella tua rubrica. Se non c'e' la aggiunge, col nome che Telegram
  ha per lei o con quello che scrivi, e chiede se puo' vedere il tuo
  numero; se c'e' la rinomina o la toglie. Nel client testuale:
  /addcontact (o /addcontact Nome Cognome) e /delcontact.
- "Log out..." chiude la sessione presso Telegram e toglie quello che
  Amigram tiene dell'account su questo computer (telegram-auth.bin,
  elenco chat, chat nascoste, avatar, foto in cache; download e
  impostazioni restano), poi esce; al prossimo avvio c'e' il login.
  Se Telegram non si raggiunge propone di togliere comunque quei file
  da questo computer (la sessione resta allora tra i tuoi dispositivi
  finche' non la chiudi dal telefono).

ARexx
- Il programma ha una porta ARexx di nome AMIGRAM (AMIGRAM.1 per una
  seconda copia), per gli script e la Shell:
      rx "address AMIGRAM 'SHOW'"
  SHOW porta su la finestra, anche dall'icona; HIDE la lascia sulla sua
  icona; OPEN <nome> apre la chat con quel nome, o la prima il cui nome
  comincia cosi' o lo contiene; QUIT chiude il programma.
- UNREAD, CHAT e VERSION rispondono con un testo in RESULT (allo script
  serve "options results"): quanti messaggi non letti ci sono, il nome
  della chat aperta, la versione del programma. UNREAD <chat> conta
  quelli di una chat, col nome intero come per SEND: UNREAD "Mario
  Rossi".
- CHATS risponde con la lista chat, una riga per chat: il nome, un TAB e
  i suoi non letti (codice 5 mentre la lista mostra risultati di una
  ricerca o gli argomenti di un forum). LAST risponde con il messaggio
  piu' recente della chat aperta: chi l'ha scritto, un TAB e il testo su
  una riga; vuoto senza chat aperta. Per esempio:
      rx "options results; address AMIGRAM 'LAST'; say result"
- NEWS risponde con l'ultima novita' notificata, come la mostrerebbe un
  avviso: il nome della chat, un TAB e il testo ("Mittente: testo" in un
  gruppo); vuoto prima della prima.
- "Script per i messaggi nuovi..." nelle impostazioni sceglie uno script
  ARexx che le novita' avviano, quando arriverebbe un avviso (non per le
  chat silenziate): ARexx lo avvia col nome della chat come argomento
  (PARSE ARG chat) e AMIGRAM come host, cosi' 'NEWS' legge il resto. Per
  esempio:
      /* news.rexx */
      options results
      parse arg chat
      'NEWS'
      parse var result . '09'x text
      f = 'RAM:news.log'
      if ~open('l', f, 'A') then call open('l', f, 'W')
      call writeln('l', chat ':' text)
      call close('l')
  Serve ARexx in funzione (RexxMast); uno script ancora in corso quando
  arrivano altre novita' non viene riavviato all'infinito.
- Sotto quello si possono scegliere altri quattro script, ognuno avviato
  con una parola come argomento: "Script all'avvio..." (START) quando
  compaiono le chat, "Script se cade la linea..." (OFFLINE) ogni volta
  che la connessione si perde, "Script al ritorno in linea..." (ONLINE)
  quando torna, "Script all'uscita..." (QUIT) quando il programma
  finisce. Uno stesso script puo' servire per tutti e quattro e guardare
  la parola. Quello all'uscita non puo' usare la porta, che a quel punto
  e' chiusa, e il programma lo aspetta al massimo cinque secondi.
- SEND <chat> <testo> manda un messaggio: SEND "Mario Rossi" build
  finita. Il nome della chat deve essere quello intero, tra virgolette
  se ha spazi. E' spento finche' non lo permetti tu: altrimenti
  qualunque programma sulla macchina potrebbe scrivere a tuo nome.
- SENDFILE <chat> <file> manda un file, con lo stesso interruttore e il
  nome della chat come per SEND: SENDFILE "Mario Rossi" RAM:log.txt.
  Un'immagine JPEG o PNG parte come foto; con DOCUMENT dopo il nome
  parte come file. CAPTION e un testo, per ultimi, scrivono quel testo
  sotto: SENDFILE "Mario Rossi" RAM:foto.jpg CAPTION Il mio Amiga. Lo
  script prosegue quando il file e' salito, o non ha potuto.
- MARKREAD <chat> segna una chat come letta senza aprirla, col nome
  intero come per SEND. MESSAGES risponde con i dieci messaggi piu'
  recenti della chat aperta, prima il piu' vecchio, ognuno come lo da'
  LAST; MESSAGES 30 con trenta, fin dove sono nella finestra.
  MESSAGES <chat> chiede a Telegram quelli di un'altra chat, che non
  viene ne' aperta ne' segnata come letta: MESSAGES "Mario Rossi", o
  MESSAGES "Mario Rossi" 5. Ne arrivano al massimo 12 su MorphOS, 30 su
  un 68k, 60 sugli altri; di un forum, quelli di tutti gli argomenti.
  STATUS risponde ONLINE, OFFLINE o LOGIN, e HELP con tutti i comandi,
  uno per riga.
- CONTACTS risponde con i nomi della rubrica dell'account, uno per riga,
  in ordine di nome; di una rubrica grande i primi 128 (64 su un 68k).
- Il codice di ritorno e' 0; 5 se nessuna chat ha quel nome, per
  SENDFILE mentre sale un altro file, o per CONTACTS mentre la lista
  mostra i risultati di una ricerca; 10 per un comando sconosciuto, un
  argomento mancante, o SEND e SENDFILE con l'invio spento; 20 se
  Telegram non e' raggiungibile o il file non e' partito.
- I due interruttori sono nelle impostazioni: "ARexx port" e "Scripts
  may send messages". La porta e' accesa e l'invio e' spento finche'
  non li cambi.
EOT
}

write_manual_en() {
    window_section=$(manual_window_en)
    [ -z "$window_section" ] || window_section="$window_section

"
    cat > "$1" <<EOF
$APP_TITLE
$(printf '%s' "$APP_TITLE" | tr -c '\n' '=')
User manual

Platform: $2
Version: $VERSION   Build: $COMMIT_ID

The first native Telegram client for the Amiga, written from scratch on
Telegram's MTProto protocol. You log in with a normal Telegram account.
It needs no MUI, no ixemul and no AmiSSL: the cryptography is built in.
It uses the Telegram API and is part of the Telegram ecosystem, but it is
not made by Telegram.

This manual is also an AmigaGuide, Manual-EN.guide: Help... in the
Amigram menu shows the keys and opens it.

System requirements
-------------------
$req_en

$launchers_title_en
$gui_entry_en$tui_entry_en

The text client
---------------
Long lines wrap by words and the composer grows to three rows.
Shift+Up/Down scrolls by whole messages. To send a file, type "/sendfile "
for a document or "/photo " for a JPEG or PNG (words after the path become
the caption), then drop the file's icon on the console window, or on the
"TG drop" icon on AmigaOS 4, where the system keeps window drops for
itself. The path appears in the input line and Enter sends. Quit with
/quit, Ctrl+C or the close gadget; the window stays open so you can read
the last lines, and one more click on the gadget closes it. /logout yes
logs out of Telegram on this computer (the session ends, telegram-auth.bin
and the chat list go, the client quits); /logout here removes those files
when Telegram cannot be reached.
/update says whether a newer version is out on Telegram; /update yes
installs it (signed by its author; this version is kept as Amigram.old),
and the next start uses it.
/silent text sends the text without a sound for the others. /block
stops the person of the open chat from writing to you, on all your
devices, and /unblock lets them back in.
A forwarded message starts with [Forwarded from ...], and an edited one
ends with (edited).
A bot's buttons stand under its message, [Yes] [No]: /press lists the
ones of the last message that has some, and /press 2 presses the second.
What the bot answers is printed; a button with a link prints the link.
/translate prints the last message received in the open chat, translated
by Telegram into the language of your Locale preferences. /devices lists
where your account is logged in (program, machine, system, place, when it
was last used; this one marked with *). /devices end yes logs out every
other device; this one stays.
/profile shows your name and bio; /profile name First Last changes the
name, /profile bio text the bio (70 letters at most; /profile bio alone
clears it).
In a chat with a person, /addcontact puts them in your contacts under the
name shown (or /addcontact First Last), without showing them your phone
number; /delcontact takes them out.
/contacts lists your address book by name; type a number to open the
chat with that person (a big one shows its first names: /add name finds
the others).
In a group or channel, /members lists who is in it (/members admins the
admins, /members removed those taken out, /members name a name looked
for); in a chat with a person, /common lists the groups you share with
them. Type a number to open a chat.
/folders lists the chat folders made on Telegram; /folder 2 makes /list
show only the chats of the second, /folder 1 shows all of them again.
The choice stays for the next start.
/sticker lists your favourite and recent stickers, /sticker 3 sends the
third to the open chat; /gif and /gif 2 do the same with your saved
GIFs; /location 45.4642, 9.19 sends a place (latitude, longitude).
/later 21:30 text sends the text at that time (also /later 28/11 21:30
text or /later 28/11/2026 21:30 text): Telegram keeps it until then,
even with this computer off. /later lists the chat's scheduled
messages, /later send 2 sends the second at once, /later delete 2
deletes it.
Drafts: text typed and left unsent when F1 to F10 change chat is kept
as that chat's draft, on Telegram too, so the phone shows it. A chat
with a draft, made here or elsewhere, shows it as a "Draft:" line under
its messages when it opens; a message sent there deletes it. In a
forum, the draft is the topic's chosen with /topic n.

First start
-----------
$first_start_en

${coming_en}${window_section}Language
--------
Amigram speaks the language chosen in the system's Locale preferences,
when the Catalogs drawer next to the program has it: Dansk, Deutsch,
Espanol, Francais, Italiano, Nederlands, Norsk, Polski, Portugues, Suomi
and Svenska, English everywhere else. Nothing has to be installed. A
catalog missing here comes from the update channel with "Language..."
in the Settings (in the text client, /language), and an update brings
the new catalogs of the Locale's languages. A translation is one text
file: docs/TRANSLATING.md in the sources says how to make one.

Letters
-------
Amigram writes text in the character set of the screen's font, so
Polish, Czech, Greek or Russian show with their own letters when the
font has them, and the keyboard writes them in messages. OS4, MorphOS
and AROS say which set they use (Locale preferences); on OS 3.x it is
the catalog's (ISO-8859-2 for Polish), or Latin-1. Settings > Character
set chooses another one, from the next start: ISO-8859-1, -2, -15, -9,
-7, -5, Amiga-1251, windows-1251, KOI8-R or AmigaPL (the Polish fonts
of OS 3.1 and 3.9). Choose the set of the font you use. The choice is
kept in data/telegram-charset.txt, which the text client reads too:
from a Shell, Echo >data/telegram-charset.txt ISO-8859-2, or auto for
the automatic choice. A letter the set lacks loses its accent, other
alphabets are spelled in Latin letters. One set at a time: with a
Polish font, a message in Russian reads in Latin letters.

Message times
-------------
Times follow the Amiga clock, so set it in the system preferences. If
the clock was never set (no battery clock), the client takes Telegram's
time with the time zone from the Locale preferences.

$notes_en

Privacy
-------
telegram-auth.bin is your logged-in session: never share it, and never
use someone else's. Use it on one computer at a time: Telegram closes
for good a session it sees in two places at once, and Amigram then
offers a new login (the old file is kept as telegram-auth-closed.bin).
data/telegram-future-tokens.txt is just as private. In screenshots
hide phone numbers, codes, passwords and private messages.

The client carries its own Telegram api credentials. To use yours, put
them in data/telegram-api.txt: two lines, api_id then api_hash.

Credits
-------
Contributions: Javier de las Rivas (javierdlr), and Bohun (bohunamiga),
who took the build to AROS on ARM. The icon is our own design: Carlo
Spadoni optimised it for each system, put it on a standard drawer for
the drawer icon, and let me ship his versions.
${thanks68k_line_en}${thanks_ev_line_en}Thanks to the testers who run it on real hardware and report what they
find.

The emoji pictures are Noto Emoji images (Google, Apache License 2.0)
reduced to sixteen pixels; the licence texts are in the archive.

Support my work on Patreon: $SUPPORT_URL
on GitHub Sponsors: $SPONSORS_URL
or with a one-time tip on Ko-fi: $KOFI_URL
It is voluntary: nothing is needed to use the program. All three are
also under "Support development..." in the Amigram menu and at the end
of /help in the text client.

License: GNU GPL version 3 or later; the text is in the LICENSE
file. A non-commercial community project. Diary:
https://androidlab.it/en/telegram-amiga-mtproto-client-development-diary/
EOF
}

write_manual_it() {
    window_section=$(manual_window_it)
    [ -z "$window_section" ] || window_section="$window_section

"
    cat > "$1" <<EOF
$APP_TITLE
$(printf '%s' "$APP_TITLE" | tr -c '\n' '=')
Manuale

Piattaforma: $2
Versione: $VERSION   Build: $COMMIT_ID

Il primo client Telegram nativo per Amiga, scritto da zero sul protocollo
MTProto di Telegram. Accedi con un normale account Telegram. Non servono
MUI, ixemul o AmiSSL: la crittografia e' integrata. Usa le API di
Telegram e fa parte dell'ecosistema Telegram, ma non e' fatto da
Telegram.

Questo manuale c'e' anche come AmigaGuide, Manuale-IT.guide: Aiuto...
nel menu di Amigram mostra i tasti e lo apre.

Requisiti di sistema
--------------------
$req_it

$launchers_title_it
$gui_entry_it$tui_entry_it

Il client testuale
------------------
Le righe lunghe vanno a capo per parole e il composer cresce fino a tre
righe. Shift+Su/Giu' scorre per messaggi interi. Per mandare un file
scrivi "/sendfile " per un documento o "/photo " per un JPEG o PNG (le
parole dopo il percorso diventano la didascalia), poi trascina l'icona
del file sulla finestra console, o sull'icona "TG drop" su AmigaOS 4,
dove i drop sulle finestre li tiene il sistema. Il percorso compare nella
riga di input e Invio lo manda. Per uscire: /quit, Ctrl+C o il gadget di
chiusura; la finestra resta aperta per leggere le ultime righe, e un
altro click sul gadget la chiude. /logout yes esce da Telegram su questo
computer (la sessione si chiude, telegram-auth.bin e l'elenco chat se ne
vanno, il client esce); /logout here toglie quei file quando Telegram non
si raggiunge.
/update dice se su Telegram c'e' una versione nuova; /update yes la
installa (firmata dal suo autore; questa versione resta come
Amigram.old), e il prossimo avvio la usa.
/silent testo manda il testo senza suono per gli altri. /block
impedisce alla persona della chat aperta di scriverti, su tutti i tuoi
dispositivi, e /unblock la fa rientrare.
Un messaggio inoltrato comincia con [Forwarded from ...], e uno
modificato finisce con (edited).
I bottoni di un bot stanno sotto il suo messaggio, [Yes] [No]: /press
elenca quelli dell'ultimo messaggio che ne ha, e /press 2 preme il
secondo. Quello che il bot risponde viene stampato; un bottone con un
link stampa il link.
/translate stampa l'ultimo messaggio ricevuto nella chat aperta, tradotto
da Telegram nella lingua delle preferenze Locale. /devices elenca dove e'
aperto il tuo account (programma, macchina, sistema, luogo, ultimo uso;
questo segnato con *). /devices end yes chiude tutti gli altri
dispositivi; questo resta.
/profile mostra nome e bio; /profile name Nome Cognome cambia il nome,
/profile bio testo la bio (al massimo 70 lettere; /profile bio da solo
la cancella).
In una chat con una persona, /addcontact la mette in rubrica col nome
che vedi (o /addcontact Nome Cognome), senza farle vedere il tuo numero;
/delcontact la toglie.
/contacts elenca la tua rubrica per nome; scrivi un numero per aprire la
chat con quella persona (una rubrica grande mostra i primi nomi: /add
nome trova gli altri).
In un gruppo o canale, /members elenca chi c'e' (/members admins gli
admin, /members removed chi e' stato tolto, /members nome un nome
cercato); in una chat con una persona, /common elenca i gruppi che avete
in comune. Scrivi un numero per aprire una chat.
/folders elenca le cartelle di chat create su Telegram; /folder 2 fa
mostrare a /list solo le chat della seconda, /folder 1 di nuovo tutte.
La scelta resta per il prossimo avvio.
/sticker elenca i tuoi sticker preferiti e recenti, /sticker 3 manda il
terzo alla chat aperta; /gif e /gif 2 fanno lo stesso con le GIF
salvate; /location 45.4642, 9.19 manda un luogo (latitudine, longitudine).
/later 21:30 testo manda il testo a quell'ora (anche /later 28/11 21:30
testo o /later 28/11/2026 21:30 testo): lo tiene Telegram fino ad
allora, anche con questo computer spento. /later elenca i messaggi
programmati della chat, /later send 2 manda subito il secondo, /later
delete 2 lo cancella.
Bozze: il testo scritto e non mandato quando F1..F10 cambiano chat resta
come bozza di quella chat, anche su Telegram, e il telefono la mostra.
Una chat con una bozza, fatta qui o altrove, la mostra in una riga
"Draft:" sotto i messaggi quando si apre; un messaggio mandato li' la
cancella. In un forum la bozza e' dell'argomento scelto con /topic n.

Primo avvio
-----------
$first_start_it

${coming_it}${window_section}Lingua
------
Amigram parla la lingua scelta nelle preferenze Locale del sistema,
quando il cassetto Catalogs accanto al programma ce l'ha: danese,
tedesco, spagnolo, francese, italiano, olandese, norvegese, polacco,
portoghese, finlandese e svedese, altrimenti l'inglese. Non c'e' niente da
installare. Un catalogo che manca arriva dal canale degli aggiornamenti
con "Lingua..." nelle Impostazioni (nel client testuale, /language), e
un aggiornamento porta i cataloghi nuovi delle lingue del Locale. Una
traduzione e' un file di testo: docs/TRANSLATING.md nei sorgenti dice
come farla.

Lettere
-------
Amigram scrive il testo nel set di caratteri del font dello schermo:
polacco, ceco, greco o russo si vedono con le loro lettere quando il
font le ha, e la tastiera le scrive nei messaggi. OS4, MorphOS e AROS
dicono quale set usano (preferenze Locale); su OS 3.x vale quello del
catalogo (ISO-8859-2 per il polacco), altrimenti Latin-1. Impostazioni
> Set di caratteri ne sceglie un altro, dal prossimo avvio: ISO-8859-1,
-2, -15, -9, -7, -5, Amiga-1251, windows-1251, KOI8-R o AmigaPL (i font
polacchi di OS 3.1 e 3.9). Va scelto il set del font in uso. La scelta
sta in data/telegram-charset.txt, che legge anche il client testuale:
da Shell, Echo >data/telegram-charset.txt ISO-8859-2, o auto per la
scelta automatica. Una lettera che il set non ha perde l'accento, gli
altri alfabeti si scrivono in lettere latine. Un set alla volta: con un
font polacco, un messaggio in russo si legge in lettere latine.

Orari dei messaggi
------------------
Gli orari seguono l'orologio dell'Amiga, quindi impostalo nelle
preferenze di sistema. Se l'orologio non e' mai stato impostato (niente
orologio a batteria), il client prende l'ora di Telegram con il fuso
delle preferenze Locale.

$notes_it

Privacy
-------
telegram-auth.bin e' la tua sessione: non condividerlo mai e non usare
quello di qualcun altro. Usalo su un computer alla volta: Telegram chiude
per sempre una sessione che vede in due posti insieme, e allora Amigram
propone un nuovo accesso (il vecchio file resta come
telegram-auth-closed.bin). Anche data/telegram-future-tokens.txt e'
privato allo stesso modo. Negli screenshot nascondi numeri di telefono,
codici, password e messaggi privati.

Il client ha le sue credenziali api di Telegram. Per usare le tue,
mettile in data/telegram-api.txt: due righe, api_id e poi api_hash.

Riconoscimenti
--------------
Contributi: Javier de las Rivas (javierdlr) e Bohun (bohunamiga), che ha
portato la build su AROS ARM. Il disegno dell'icona e' nostro: Carlo
Spadoni l'ha ottimizzata per ogni sistema, l'ha messa su un cassetto
standard per l'icona del cassetto e mi ha permesso di distribuire le sue
versioni.
${thanks68k_line_it}${thanks_ev_line_it}Grazie ai tester che lo provano su hardware vero e raccontano quello che
trovano.

Le immagini delle emoji vengono da Noto Emoji (Google, Apache License
2.0), ridotte a sedici pixel; i testi delle licenze sono nell'archivio.

Sostieni il mio lavoro su Patreon: $SUPPORT_URL
su GitHub Sponsors: $SPONSORS_URL
oppure con un contributo una tantum su Ko-fi: $KOFI_URL
E' volontario: per usare il programma non serve niente. Tutti e tre
sono anche in "Support development..." nel menu Amigram e in fondo a
/help nel client testuale.

Licenza: GNU GPL versione 3 o successive; il testo e' nel file
LICENSE. Un progetto di comunita' non commerciale.
Diario:
https://androidlab.it/telegram-amiga-diario-sviluppo-client-mtproto/
EOF
}

# Aminet per-architecture metadata. Sets: archtag (FILENAME suffix), archval
# (the readme Architecture: value), requires. NB the Aminet enum has no
# x86_64-aros token -> 64-bit AROS uses archval i386-aros, distinguished only by
# the x86_64-aros FILENAME (verified live, e.g. filesysbox.x86_64-aros).
# From 0.0.6 the archives are named after the binary (Amigram since 0.1) in the
# classic Aminet suffix style -- the 30-char filename limit rules out the long
# arch tags (Amigram.m68k-amigaos.readme fits, the old name did not). Replaces: names
# the previous release of the same archive (lhaold below): Aminet refuses an
# upload whose Replaces: points at an archive it no longer has, which is what
# the archive names from before 0.0.6 did to all five 0.0.94 uploads (0.0.93
# still passed with them in September 2026).
aminet_meta() {
    aminet_upload=1 # 0 = the lha is built for The AROS Archives only
    # Short: is at most 40 characters (SHORT_DESC is 38); the name is the
    # archive's own file name anyway.
    aminet_short=${TAGLINE:-$SHORT_DESC}
    aminet_kind=full
    case "$1" in
    amigaos3)    archtag="m68k-amigaos"; archval="m68k-amigaos >= 3.0.0"
                 lhaname="$APP_NAME"
                 requires="68020+ CPU, 8 MB fast RAM, a bsdsocket.library TCP/IP stack" ;;
    morphos)     archtag="ppc-morphos";  archval="ppc-morphos"
                 lhaname="$APP_NAME-MOS"
                 requires="MorphOS 3.x with its TCP/IP stack" ;;
    amigaos4)    archtag="ppc-amigaos";  archval="ppc-amigaos >= 4.0.0"
                 lhaname="$APP_NAME-OS4"
                 requires="AmigaOS 4.x with its TCP/IP stack" ;;
    aros-i386)   archtag="i386-aros";    archval="i386-aros"
                 lhaname="$APP_NAME-AROS"
                 requires="AROS (i386) with a TCP/IP stack (AROSTCP)" ;;
    aros-x86_64) archtag="x86_64-aros";  archval="i386-aros"
                 lhaname="$APP_NAME-AROS64"
                 requires="AROS x86_64 ABIv11 (AROS One x86_64), AROSTCP" ;;
    # The eighth package: x86_64 of the ABIv1 line. Its first upload goes
    # with AMINET_NEW=Amigram-AROS64-ABIv1.
    aros-x86_64-v1) archtag="x86_64-aros"; archval="i386-aros"
                 lhaname="$APP_NAME-AROS64-ABIv1"
                 requires="AROS x86_64 ABIv1 built 2026-11-24 or later, AROSTCP" ;;
    # The ARM64 lane is an Aminet upload too since 0.0.95 (first one sent on
    # 2026-10-08). Aminet's architecture list has no ARM token (m68k-amigaos,
    # ppc-amigaos, ppc-morphos, i386-aros, i386-amithlon, ppc-warpup,
    # ppc-powerup, generic, other). Up to 0.0.97 it said "other", which shows
    # no AROS icon on the archive's page; from 0.0.98 it says i386-aros like
    # the x86_64 lane and our BebboSSH port's aarch64 upload, so it is listed
    # with the other AROS builds. The file name and Requires: say it is ARM.
    aros-aarch64) archtag="aarch64-aros"; archval="i386-aros"
                 lhaname="$APP_NAME-ARM64"
                 requires="AROS aarch64 built 2026-08-22..11-23 (Raspberry Pi), AROSTCP" ;;
    # The seventh package (0.9): the same program built on the AROS headers
    # of 2026-11-24 or later, for the ARM systems built since then. Its
    # first upload goes with AMINET_NEW=Amigram-ARM64-New.
    aros-arm64-new) archtag="aarch64-aros"; archval="i386-aros"
                 lhaname="$APP_NAME-ARM64-New"
                 requires="AROS aarch64 built 2026-11-24 or later (Raspberry Pi), AROSTCP" ;;
    # The plain-68000 text client, on Aminet from 0.0.96 under its own name:
    # sharing the 68020 package's name would replace that one. Its first
    # upload (0.0.96) went with AMINET_NEW and no Replaces:.
    amigaos3-68000) archtag="m68k-amigaos"; archval="m68k-amigaos >= 3.0.0"
                 lhaname="$APP_NAME-68000"
                 if [ -n "$TAGLINE" ]; then
                     aminet_short="$TAGLINE, 68000"
                 else
                     aminet_short="Telegram text client for 68000 machines"
                 fi
                 aminet_kind=tui68k
                 requires="68000, 4 MB fast RAM, TCP/IP, login made on a faster Amiga" ;;
    *) echo "aminet_meta: unknown arch $1" >&2; exit 1 ;;
    esac
    # Replaces: names the same lane's archive under the previous name.
    if [ "$aminet_upload" = 1 ]; then lhaold="comm/tcp/$PREV_NAME${lhaname#"$APP_NAME"}.lha"; else lhaold=""; fi
    # AMINET_NEW lists archives Aminet does not have yet (a first upload):
    # Replaces: must name an archive the site has, so those get none.
    case " ${AMINET_NEW:-} " in *" $lhaname "*) lhaold="" ;; esac
}

# The Aminet .readme: machine-readable header (Short/Uploader/Author/Type/
# Version/Architecture/Requires) FIRST, blank line, then the body. LF-only (the
# heredoc emits LF), lines <= 78 cols, version ONLY here (never in the filename).
# Plain-text rendering of THIS release's CHANGELOG section, for the Aminet
# readme (readers there expect the changes in the readme itself, not only
# inside the archive). Markdown in, 78-column plain text out: "### Added"
# becomes a heading, bullets keep their dash, `code` loses its backticks,
# and paragraphs are re-wrapped so no line breaks the Aminet limit.
changelog_section_text() {
    awk -v ver="$VERSION" '
        $0 ~ "^## \\[" ver "\\]" { inside = 1; next }
        inside && /^## \[/          { exit }
        inside                       { print }
    ' "$ROOT_DIR/CHANGELOG.md" | sed 's/`//g' | awk '
        function flush(  n, w, i, line, first) {
            if (buf == "") return
            n = split(buf, w, " ")
            line = indent w[1]        # first line keeps the bullet
            first = 0
            for (i = 2; i <= n; ++i) {
                if (length(line) + 1 + length(w[i]) > 78) {
                    print line
                    line = cont w[i]  # wrapped lines are indented, not bulleted
                } else {
                    line = line " " w[i]
                }
            }
            print line
            buf = ""
        }
        /^### / { flush(); sub(/^### /, ""); print ""; print toupper($0); next }
        /^- /   { flush(); indent = "- "; cont = "  "; buf = substr($0, 3); next }
        /^  /   { buf = buf " " substr($0, 3); next }
        /^$/    { flush(); indent = ""; cont = ""; next }
                { flush(); indent = ""; cont = ""; buf = $0 }
        END     { flush() }
    '
}

# The two readme sections that differ between the window client and the
# plain-68000 text client; every other lane keeps the first text as it was.
aminet_features_text() {
    if [ "$aminet_kind" = "tui68k" ]; then
        cat <<'EOT'
WHAT CAN I DO WITH IT?
----------------------
This archive is the text client alone, for a plain 68000 Amiga (A500,
A600, A1000, A2000, CDTV) with at least 4 MB of fast RAM. The window,
its renderer and the JPEG decoder are left out, so the program loads in
about 1.5 MB.

Read and send messages in private chats, groups and channels, in a
full-screen console with colours and a composer of up to three rows.
Open chats with the F-keys, receive new messages live, reply, edit and
delete your own, see read receipts, download files (/getfile) and send
them (/sendfile). Saved Messages works as a transfer drawer between the
Amiga and your phone or PC.

Limits: 12 chats in the list, 8 messages per page, message text up to
2 KB, downloads in 16 KB pieces. With a 68020 or better take the AmigaOS
3.x archive (Amigram.lha), which has the window, photos and emoji.
EOT
        return
    fi
    cat <<EOT
WHAT CAN I DO WITH IT?
----------------------
Read and send messages in private chats, groups and channels. Reply,
react, forward, edit and delete your own messages, hide other people's
messages in groups. See read receipts and who is typing. Get a pop-up
and a sound for new messages, chosen per chat. Download and send files,
up to $upload_limit on this build. Photos, video frames and link
previews show in the chat, with a viewer for a larger copy; a text-only
mode keeps slow machines quick. Saved Messages works as a transfer
drawer between the Amiga and your phone or PC. The window remembers
where you left it and can open on its own screen.
EOT
}

aminet_start_text() {
    if [ "$aminet_kind" = "tui68k" ]; then
        cat <<'EOT'
GETTING STARTED
---------------
1. Log in once with the normal archive on a 68020 or better, or in an
   emulator: the login's key exchange is too much for a 68000.
2. Copy this drawer to a writable volume of the 68000 machine, then copy
   telegram-auth.bin and the data drawer from the other setup into it.
3. Double-click Amigram-TUI. The account stays usable on both, one
   at a time: Telegram closes a session seen in two places at once.

telegram-auth.bin holds your login. Never share it: whoever has it is in
your Telegram account. The archive has full manuals in English and
Italian, with notes for the plain 68000.
EOT
        return
    fi
    cat <<EOT
GETTING STARTED
---------------
1. Copy this drawer to a writable volume.
2. Double-click Amigram$aminet_tui_hint.
3. Sign in: scan the QR code with Telegram on your phone (Settings >
   Devices > Link Desktop Device), or press P for your phone number and
   the code Telegram sends; then the cloud password if you use 2FA.
   Next time it opens on your chats.

The login is kept in telegram-auth.bin next to the program. Never share
it: whoever has it is in your Telegram account. The archive has full
manuals in English and Italian, with notes for each platform.
EOT
}

# The rename notice, in the readme's upper-case headings.
aminet_coming_text() {
    [ "$PREV_NAME" != "$APP_NAME" ] || return 0
    printf '%s\n' "$coming_en" | awk 'NR == 1 { print toupper($0); next } NR == 2 { gsub(/./, "-"); print; next } { print }'
}

write_aminet_readme() {
    # $4 = the Aminet path this upload replaces; empty for a first upload,
    # and then the Replaces: line is dropped (an empty one would be refused)
    out=$1; archval=$2; requires=$3; replaces=$4
    coming_block=$(aminet_coming_text)
    [ -z "$coming_block" ] || coming_block="$coming_block

"
    cat > "$out" <<EOF
Short:        $aminet_short
Uploader:     $AMINET_UPLOADER
Author:       $AMINET_AUTHOR
Type:         comm/tcp
Version:      $VERSION
Replaces:     $replaces
Architecture: $archval
Requires:     $requires

WHAT IS THIS?
-------------
$APP_NAME is the first native Telegram client for the Amiga, written
from scratch on Telegram's own MTProto protocol: no gateway, no proxy, no
web page. You sign in with your normal Telegram account. The
cryptography (RSA, Diffie-Hellman, AES, SHA and the SRP login for 2FA) is
built in, so it needs no MUI, no ixemul.library and no AmiSSL, only the
system's bsdsocket stack.

It uses the Telegram API and is part of the Telegram ecosystem, but it is
not made by Telegram.

$aminet_programs

$(aminet_features_text)

$(aminet_start_text)

${arm_block_en}${coming_block}WHAT IS NEW IN $VERSION
$(printf '%*s' $((15 + ${#VERSION})) '' | tr ' ' '-')
$(changelog_section_text)

A COMMUNITY PROJECT
-------------------
Free software under the GNU GPL version 3 or later, and non-commercial.
Bug reports and wishes are welcome: testers on real hardware are what
moves this project forward.

${thanks68k_para_en}${thanks_ev_para_en}The icon is our own design. Carlo Spadoni optimised it for each system,
put it on a standard drawer for the drawer icon, and let me ship his
versions.

  Source and issues:
  $REPO_URL
  Development diary:
  $DIARY_URL
  Support my work on Patreon or GitHub Sponsors, or with a one-time
  tip on Ko-fi (voluntary: nothing is needed to use the program):
  $SUPPORT_URL
  $SPONSORS_URL
  $KOFI_URL
EOF
    if [ -z "$replaces" ]; then
        awk 'NR <= 10 && /^Replaces:/ { next } { print }' "$out" > "$out.tmp" && mv "$out.tmp" "$out"
    fi
}

package_one() {
    platform=$1
    binary=$2
    suffix=$3
    expected=$4

    if [ ! -f "$binary" ]; then
        echo "Skipping $platform: binary not found: $binary" >&2
        return 0
    fi

    file_output=$(file "$binary")
    case "$expected" in
        amigaos3)   echo "$file_output" | grep -q "AmigaOS loadseg" || { echo "Skipping $platform: $file_output" >&2; return 0; } ;;
        morphos)    echo "$file_output" | grep -q "ELF 32-bit MSB relocatable, PowerPC" || { echo "Skipping $platform: $file_output" >&2; return 0; } ;;
        amigaos4)   echo "$file_output" | grep -q "ELF 32-bit MSB executable, PowerPC" || { echo "Skipping $platform: $file_output" >&2; return 0; } ;;
        aros-i386)  echo "$file_output" | grep -q "ELF 32-bit LSB relocatable, Intel 80386.*AROS" || { echo "Skipping $platform: $file_output" >&2; return 0; } ;;
        aros-x86_64) echo "$file_output" | grep -q "ELF 64-bit LSB relocatable, x86-64.*AROS" || { echo "Skipping $platform: $file_output" >&2; return 0; } ;;
        # "AROS" in the OS/ABI field is what the plain make output carries; a
        # binary relinked by hand with ld -r -d says SYSV instead, so this also
        # refuses the pre-6fbf9d0 way of building the lane.
        aros-aarch64) echo "$file_output" | grep -q "ELF 64-bit LSB relocatable, ARM aarch64.*AROS" || { echo "Skipping $platform: $file_output" >&2; return 0; } ;;
        *) echo "Unknown expected type: $expected" >&2; exit 1 ;;
    esac

    # The two ARM packages hold programs that look alike to `file`: only
    # the lane each asks the update for tells them apart (tg_update_lane:
    # "aros-arm64-new" is in a program built on the headers of 2026-11-24
    # or later). One in the other's package would not start, or would
    # damage memory.
    case "$suffix" in
        aros-aarch64)
            if strings "$binary" | grep -qx "aros-arm64-new"; then
                echo "ERROR $platform: $binary is built for the new ARM systems (aros-arm64-new)" >&2; exit 1
            fi ;;
        aros-arm64-new)
            if ! strings "$binary" | grep -qx "aros-arm64-new"; then
                echo "ERROR $platform: $binary is not built on the AROS headers of 2026-11-24 or later" >&2; exit 1
            fi ;;
        # the same for the two x86_64 lines (ABIv11 and ABIv1)
        aros-x86_64)
            if strings "$binary" | grep -qx "aros-x86_64-v1"; then
                echo "ERROR $platform: $binary is built for x86_64 ABIv1 (aros-x86_64-v1)" >&2; exit 1
            fi ;;
        aros-x86_64-v1)
            if ! strings "$binary" | grep -qx "aros-x86_64-v1"; then
                echo "ERROR $platform: $binary is not built on the x86_64 ABIv1 headers" >&2; exit 1
            fi ;;
    esac

    case "$expected" in
        amigaos4|aros-i386|aros-x86_64|aros-aarch64)
            if ! strings "$binary" | grep -F '$STACK:1048576' >/dev/null; then
                echo "ERROR $platform: binary lacks the 1 MiB AmigaDOS stack cookie." >&2
                exit 1
            fi
            ;;
    esac

    # The 68020+ package asks for 512 KB of stack (see tg_platform.h); a
    # binary built before that still wants the megabyte, which an 8 MB
    # A1200 cannot give beside it.
    if [ "$expected" = "amigaos3" ] && [ "$suffix" != "amigaos3-68000" ]; then
        if ! strings "$binary" | grep -F '$STACK:524288' >/dev/null; then
            echo "ERROR $platform: binary lacks the 512 KB stack cookie of the 68020+ lane; rebuild it" >&2
            exit 1
        fi
    fi

    # The 68000 package must hold the low-memory text client: a 68000 build
    # with the window inside, or a tester's diagnostic build, looks the same
    # to `file` and would ship without a word.
    if [ "$suffix" = "amigaos3-68000" ]; then
        if ! strings "$binary" | grep -F '$STACK:393216' >/dev/null; then
            echo "ERROR $platform: not the low-memory build (no 384 KB stack cookie); run scripts/build-68000-lowmem.sh" >&2
            exit 1
        fi
        if strings "$binary" | grep -E 'gui window: open|diag: ' >/dev/null; then
            echo "ERROR $platform: binary carries the GUI or the diagnostic trace; run scripts/build-68000-lowmem.sh" >&2
            exit 1
        fi
    fi

    # Staleness guard: a binary OLDER than the sources means a forgotten rebuild
    # -- exactly how 0.0.2 shipped the previous OS4 binary. Override: ALLOW_STALE=1.
    if [ -z "${ALLOW_STALE:-}" ]; then
        newer=$(find "$ROOT_DIR/core" "$ROOT_DIR/include" "$ROOT_DIR/src" \
                     "$ROOT_DIR/third_party" "$ROOT_DIR/platforms" -type f \
                     -newer "$binary" 2>/dev/null | head -3)
        if [ -n "$newer" ]; then
            echo "ERROR $platform: $binary is OLDER than the sources -- rebuild it first." >&2
            echo "$newer" | sed 's/^/  newer source: /' >&2
            echo "  (set ALLOW_STALE=1 to override)" >&2
            exit 1
        fi
    fi

    drawer="$APP_NAME-$suffix-$DATE_STAMP"
    dest="$PACKAGE_ROOT/$drawer"
    rm -rf "$dest"
    mkdir -p "$dest"

    # Per-lane text and icon policy first: the icon block below reads gui_icon.
    fill_platform_text "$platform"

    cp "$binary" "$dest/$APP_NAME"
    # Self-launching, script-free (papiosaur / Easy2Install suggestion). Two
    # byte-identical flashless icons (DefaultTool = Amigram, Stack 1 MiB;
    # 512 KB on the 68020+ lane, 384 KB on the 68000 one)
    # both point at the one binary; the binary reads the WBStartup arg names and
    # picks GUI vs TUI. Amigram.info owns the binary itself -> GUI.
    # Amigram-TUI.info owns a 0-byte marker whose name carries "TUI" -> the
    # binary opens a CON: window and runs the console client. No IconX, no shell
    # scripts.
    # One icon set per platform: AmigaOS 3.x gets an OS3.5 colour icon built
    # from the artwork, the other lanes the files as drawn; every set carries
    # the same three launcher fields (see scripts/build-icons.sh).
    icons="$ROOT_DIR/assets/icons/$(icon_lane "$platform")"
    if [ "$gui_icon" != "0" ]; then
        cp "$icons/$APP_NAME.info" "$dest/$APP_NAME.info"
    fi
    # From 0.0.9 (Michele) the TUI icon ships ONLY on the 68k line, where a
    # console client is what those machines actually want. The PPC and x86
    # packages carry the GUI icon alone; their manuals explain the Shell
    # command for anyone who still wants the text client.
    if [ "$tui_icon" = "1" ]; then
        : > "$dest/$APP_NAME-TUI"
        # The 68000 set asks for the same 384 KB the binary's cookie does, or
        # a Workbench launch would reserve the full megabyte and hand back the
        # memory that build just saved.
        cp "$icons/$APP_NAME-TUI.info" "$dest/$APP_NAME-TUI.info"
    fi
    # The drawer's own icon sits NEXT to the drawer, under the drawer's name.
    cp "$icons/drawer.info" "$PACKAGE_ROOT/$drawer.info"
    mkdir -p "$dest/data"
    # From 0.1 the api pair lives in the binary (include/tg_api_default.h);
    # data/telegram-api.txt is only the user's own override and no longer
    # ships. Check the binary really carries the pair, without printing it:
    # a build made without the local header would leave every user stuck at
    # the login.
    api_id_built=$(sed -n 's/^#define TG_API_DEFAULT_ID "\([0-9]*\)".*/\1/p' "$ROOT_DIR/include/tg_api_default.local.h" 2>/dev/null || true)
    api_hash_built=$(sed -n 's/^#define TG_API_DEFAULT_HASH "\([0-9a-f]*\)".*/\1/p' "$ROOT_DIR/include/tg_api_default.local.h" 2>/dev/null || true)
    # (|| true: under set -e a missing header would end the run in silence
    # here, before the message below could say why.)
    if [ -z "$api_id_built" ] || [ -z "$api_hash_built" ] ||
       ! LC_ALL=C grep -q -a -F "$api_id_built" "$binary" ||
       ! LC_ALL=C grep -q -a -F "$api_hash_built" "$binary"; then
        echo "ERROR $platform: $binary does not carry the built-in api pair" >&2
        echo "  (include/tg_api_default.local.h missing at build time? rebuild)" >&2
        exit 1
    fi
    # Notification sounds for the GUI (0.0.98): short 8SVX samples made by
    # scripts/make-sounds.py, ours and readable by every system's datatype.
    # The 68000 text client only flashes the screen, so it gets none.
    if [ "$gui_icon" != "0" ]; then
        mkdir -p "$dest/sounds"
        cp "$ROOT_DIR"/assets/sounds/*.8svx "$dest/sounds/"
    fi
    # Skins (0.9): text files of colours, chosen in Settings > Skin; the
    # five built-in ones need none. A commented example and one more.
    if [ "$gui_icon" != "0" ]; then
        mkdir -p "$dest/Skins"
        cp "$ROOT_DIR"/assets/skins/*.skin "$dest/Skins/"
    fi

    # The translations (locale/<language>.ct, made into Catalogs/ by
    # scripts/catalog.py): each drawer named without accents ("francais"),
    # which an archive carries right everywhere; locale.library finds the
    # ones without accents, Amigram the others by itself (tg_locale.c). The window
    # packages get every text; the 68000 text client gets only what it
    # says (about half the size: its memory is the scarce thing there).
    if ! python3 "$ROOT_DIR/scripts/catalog.py" check >/dev/null; then
        echo "ERROR: Catalogs/ out of date: python3 scripts/catalog.py all" >&2
        exit 1
    fi
    if [ "$gui_icon" != "0" ]; then
        for catalog in "$ROOT_DIR"/Catalogs/*/amigram.catalog; do
            [ -f "$catalog" ] || continue
            language=$(basename "$(dirname "$catalog")")
            mkdir -p "$dest/Catalogs/$language"
            cp "$catalog" "$dest/Catalogs/$language/amigram.catalog"
        done
    else
        python3 "$ROOT_DIR/scripts/catalog.py" text-client "$dest/Catalogs" \
            >/dev/null || {
            echo "ERROR: the text client's catalogs could not be made" >&2
            exit 1
        }
    fi

    write_readme "$dest/README.txt" "$platform"
    write_manual_en "$dest/Manual-EN.txt" "$platform"
    write_manual_it "$dest/Manuale-IT.txt" "$platform"
    # 1.0: the same manuals as AmigaGuide, which Help in the window opens
    python3 "$ROOT_DIR/scripts/txt2guide.py" "$dest/Manual-EN.txt" \
        "$dest/Manual-EN.guide" Contents &&
        python3 "$ROOT_DIR/scripts/txt2guide.py" "$dest/Manuale-IT.txt" \
            "$dest/Manuale-IT.guide" Indice || {
        echo "ERROR: the AmigaGuide manuals could not be made" >&2
        exit 1
    }
    cp "$ROOT_DIR/LICENSE" "$dest/LICENSE"
    # The emoji sheet is derived from Noto Emoji's images (Apache 2.0; the
    # upstream LICENSE file is the OFL, so both go): the licences and the
    # notice travel with every package, next to our own GPL text, so the
    # credit line in the readme points at something the user actually has.
    cp "$ROOT_DIR/third_party/noto-emoji/LICENSE-Apache-2.0.txt" \
        "$dest/LICENSE-NotoEmoji-Apache.txt"
    cp "$ROOT_DIR/third_party/noto-emoji/LICENSE-OFL-1.1.txt" \
        "$dest/LICENSE-NotoEmoji-OFL.txt"
    cp "$ROOT_DIR/third_party/noto-emoji/NOTICE.txt" "$dest/NOTICE-NotoEmoji.txt"
    # Full changelog in every package (release rule since 0.0.8): the repo
    # CHANGELOG.md is the single source; refuse to package a release whose
    # version is not in it yet (the Unreleased section must be promoted).
    if ! grep -q "^## \[$VERSION\]" "$ROOT_DIR/CHANGELOG.md"; then
        echo "ERROR: CHANGELOG.md has no '## [$VERSION]' section - promote Unreleased first" >&2
        exit 1
    fi
    cp "$ROOT_DIR/CHANGELOG.md" "$dest/CHANGELOG.txt"

    if command -v zip >/dev/null 2>&1; then
        (cd "$PACKAGE_ROOT" && rm -f "$drawer.zip" && zip -qr "$drawer.zip" "$drawer" "$drawer.info")
        # Post-zip guard: the archive must hold THIS binary and no private file.
        unzip -p "$PACKAGE_ROOT/$drawer.zip" "*/$APP_NAME" > "$PACKAGE_ROOT/.zipbin" 2>/dev/null
        if [ "$(md5of "$PACKAGE_ROOT/.zipbin")" != "$(md5of "$binary")" ]; then
            rm -f "$PACKAGE_ROOT/.zipbin"
            echo "ERROR $platform: packaged binary != built binary ($binary)" >&2; exit 1
        fi
        rm -f "$PACKAGE_ROOT/.zipbin"
        if unzip -l "$PACKAGE_ROOT/$drawer.zip" | grep -qiE "telegram-(auth|peers|seed|password|token|api)|phone-code-hash"; then
            echo "ERROR $platform: SESSION FILE LEAK in $drawer.zip" >&2; exit 1
        fi
        echo "$PACKAGE_ROOT/$drawer.zip  [bin $(md5of "$binary" | cut -c1-8)]"
    else
        echo "$dest"
    fi

    # --- Aminet: Amigram<suffix>.lha + matching .readme ----------------
    # Reuses the assembled drawer ($dest, incl. LICENSE) but under a clean
    # top-level name ($AMINET_DRAWER) so unpacking yields one tidy directory.
    # Each lane has its own Aminet name, looked up by the package suffix: the
    # 68000 package (an Aminet upload from 0.0.96) once took the AmigaOS 3.x
    # name and would have replaced that lha when both lanes ran in one call
    # (seen in the 0.0.94 test round, before it was kept off Aminet).
    if [ "$AMINET" = "1" ]; then
        if [ ! -x "$LHA_BIN" ]; then
            echo "ERROR $platform: LhA encoder not found at $LHA_BIN (build jca02266/lha or set LHA_BIN=, or AMINET=0)" >&2
            exit 1
        fi
        aminet_meta "$suffix"
        amiwork="$AMINET_ROOT/$AMINET_DRAWER"
        lhafile="$AMINET_ROOT/$lhaname.lha"
        rm -rf "$amiwork" "$amiwork.info"; mkdir -p "$amiwork"
        cp -R "$dest"/* "$amiwork"/ # -R: the package now contains data/
        cp "$icons/drawer.info" "$amiwork.info" # the drawer's icon, beside it
        rm -f "$lhafile"
        # Files only, as the Amiga archivers write them: given a drawer, this
        # LhA adds an entry for each drawer too, and the UnArc of AmigaOS 3.9
        # stops at every one with "Failed to open file 'Amigram/'". The empty
        # data/ is left out with them; the program makes it when it starts.
        ( cd "$AMINET_ROOT" && find "$AMINET_DRAWER" "$AMINET_DRAWER.info" -type f |
            LC_ALL=C sort | tr '\n' '\0' |
            xargs -0 "$LHA_BIN" a "$lhaname.lha" >/dev/null )
        if "$LHA_BIN" v "$lhafile" | grep -q -e '-lhd-'; then
            echo "ERROR $platform: $lhafile has drawer entries" >&2; exit 1
        fi
        rm -rf "$amiwork" "$amiwork.info"
        # Verify it extracts under UNIX lha (Aminet's own checklist requirement).
        if ! "$LHA_BIN" t "$lhafile" >/dev/null 2>&1; then
            echo "ERROR $platform: $lhafile fails lha integrity test" >&2; exit 1
        fi
        # Same guards as the zip path: no leaked session file; the packaged
        # binary is byte-identical to the built one.
        if "$LHA_BIN" l "$lhafile" | grep -qiE "telegram-(auth|peers|seed|password|token|api)|phone-code-hash"; then
            echo "ERROR $platform: SESSION FILE LEAK in $lhafile" >&2; exit 1
        fi
        lhatmp=$(mktemp -d)
        ( cd "$lhatmp" && "$LHA_BIN" xq "$lhafile" >/dev/null 2>&1 )
        if [ "$(md5of "$lhatmp/$AMINET_DRAWER/$APP_NAME")" != "$(md5of "$binary")" ]; then
            rm -rf "$lhatmp"
            echo "ERROR $platform: lha binary != built binary ($binary)" >&2; exit 1
        fi
        # Architecture guard: the binary INSIDE the lha must be the right
        # kind for the lane (an OS4 ELF inside the OS3 package shipped in
        # 0.0.7: LoadSeg fails and Workbench says "unable to open tool").
        case "$archtag" in
            m68k-amigaos) arch_want="loadseg" ;;
            ppc-morphos|ppc-amigaos) arch_want="PowerPC" ;;
            i386-aros) arch_want="Intel 80386" ;;
            x86_64-aros) arch_want="x86-64" ;;
            aarch64-aros) arch_want="aarch64" ;;
            *) arch_want="" ;;
        esac
        if [ -n "$arch_want" ] && \
           ! file -b "$lhatmp/$AMINET_DRAWER/$APP_NAME" | grep -q "$arch_want"; then
            rm -rf "$lhatmp"
            echo "ERROR $platform: wrong-arch binary inside $lhafile (want $arch_want)" >&2
            exit 1
        fi
        rm -rf "$lhatmp"
        write_aminet_readme "$AMINET_ROOT/$lhaname.readme" "$archval" "$requires" "$lhaold"
        if [ "$aminet_upload" = 1 ]; then
            echo "$lhafile  +  $lhaname.readme  [Architecture: $archval]"
        else
            mkdir -p "$AROSARCHIVES_ROOT"
            mv "$lhafile" "$AMINET_ROOT/$lhaname.readme" "$AROSARCHIVES_ROOT/"
            echo "$AROSARCHIVES_ROOT/$lhaname.lha  (staged for The AROS Archives only, no Aminet upload)"
        fi
    fi
}

package_one "AmigaOS 3.x" "$AMIGAOS3_BINARY" "amigaos3" "amigaos3"
package_one "MorphOS" "$MORPHOS_BINARY" "morphos" "morphos"
package_one "AmigaOS 4.x" "$AMIGAOS4_BINARY" "amigaos4" "amigaos4"
package_one "AROS i386 ABIv0" "$AROS_I386_BINARY" "aros-i386" "aros-i386"
package_one "AROS x86_64" "$AROS_X86_64_BINARY" "aros-x86_64" "aros-x86_64"
package_one "AROS aarch64" "$AROS_AARCH64_BINARY" "aros-aarch64" "aros-aarch64"
package_one "AROS aarch64 (new systems)" "$AROS_ARM64_NEW_BINARY" "aros-arm64-new" "aros-aarch64"
package_one "AROS x86_64 (ABIv1)" "$AROS_X86_64_V1_BINARY" "aros-x86_64-v1" "aros-x86_64"
package_one "AmigaOS 3.x (68000)" "$AMIGAOS3_68000_BINARY" "amigaos3-68000" "amigaos3"

# --- checksums ---------------------------------------------------------------
( cd "$PACKAGE_ROOT" && ls "$APP_NAME"-*-"$DATE_STAMP".zip >/dev/null 2>&1 &&
  sha_cmd "$APP_NAME"-*-"$DATE_STAMP".zip > SHA256SUMS-github.txt &&
  echo "$PACKAGE_ROOT/SHA256SUMS-github.txt" ) || true
if [ "$AMINET" = "1" ] && ls "$AMINET_ROOT"/"$APP_NAME"*.lha >/dev/null 2>&1; then
    ( cd "$AMINET_ROOT" && sha_cmd "$APP_NAME"*.lha "$APP_NAME"*.readme > SHA256SUMS-aminet.txt )
    echo
    echo "Aminet artifacts ready in: $AMINET_ROOT  (version $VERSION, Type comm/tcp)"
    aminet_pairs=$(ls "$AMINET_ROOT"/"$APP_NAME"*.lha | wc -l | tr -d ' ')
    echo "Upload (Michele): FTP main.aminet.net -> cd /new -> binary -> put each"
    echo "  $APP_NAME[<-suffix>].lha AND matching .readme ($aminet_pairs + $aminet_pairs files)."
    echo "  Web form may be back at https://aminet.net/upload. See memory/aminet-publishing.md"
fi

# --- OS4Depot (fixed release channel since 0.0.6) ----------------------------
# Anonymous FTP to os4depot.net /upload: the archive FIRST, the readme LAST
# (their processor keys off the readme). Readme = THEIR header format
# (name:/description:/.../hend:) + our Aminet body. Queue shows on
# https://os4depot.net/index.php?function=uploads after ~15 min.
# In its OWN subdirectory: "amigram.lha" next to "Amigram.lha"
# SILENTLY OVERWRITES the Aminet OS3 package on a case-insensitive macOS
# filesystem -- that shipped an OS4 ELF to every Aminet OS3 downloader in
# 0.0.7 (field report 2026-07-26, "unable to open tool").
OS4DEPOT_ROOT=${OS4DEPOT_ROOT:-"$PACKAGE_ROOT/os4depot"}
if [ "$AMINET" = "1" ] && [ -f "$AMINET_ROOT/$APP_NAME-OS4.lha" ]; then
    mkdir -p "$OS4DEPOT_ROOT"
    cp "$AMINET_ROOT/$APP_NAME-OS4.lha" "$OS4DEPOT_ROOT/$app_lower.lha"
    {
        printf 'name:%s\n' "$APP_NAME"
        printf 'description:%s\n' "${TAGLINE:-$SHORT_DESC}"
        printf 'version:%s\n' "$VERSION"
        printf 'author:Michele Dipace\n'
        printf 'submitter:Michele Dipace\n'
        printf 'email:michele.dipace@kaffeine.net\n'
        printf 'url:%s\n' "$REPO_URL"
        printf 'donateurl:%s\n' "$KOFI_URL"
        printf 'category:network/chat\n'
        printf 'requirements:AmigaOS 4.x with its TCP/IP stack\n'
        # license must be one of THEIR values (help/help_submit.txt):
        # Other APL BSD Commercial Emailware Freeware GPL LGPL MPL
        # "Public domain" Shareware -- ours is GPL.
        # replaces is REQUIRED when updating an existing entry (0.0.8 failed
        # validation on both, 2026-07-31; 0.0.7 passed only because it was new).
        printf 'license:GPL\n'
        printf 'replaces:network/chat/%s.lha\n' "$prev_lower"
        printf 'distribute:yes\n'
        printf 'minosversion:4.0\n'
        printf 'hend:\n\n'
        # body: the Aminet OS4 readme minus its header block
        awk 'flip { print } /^$/ && !flip { flip = 1 }' \
            "$AMINET_ROOT/$APP_NAME-OS4.readme"
    } > "$OS4DEPOT_ROOT/${app_lower}_lha.readme"
    rm -f "$AMINET_ROOT/telegramamiga_lha.readme" # pre-0.0.8 location, stale
    echo
    echo "OS4Depot pair ready in: $OS4DEPOT_ROOT ($app_lower.lha + readme)"
    echo "Upload: curl -T $app_lower.lha ftp://os4depot.net/upload/ --user anonymous:"
    echo "        then the readme (LAST). Queue: os4depot.net ?function=uploads"
fi

# --- The AROS Archives (fixed release channel since 0.0.92) ------------------
# archives.arosworld.org (ex archives.aros-exec.org) runs the OS4Depot software,
# so the readme is the same header format (name:/.../hend:) plus our Aminet
# body, minus minosversion. Naming is theirs: lowercase, platform in the file
# name, and "-v11" marks the x86_64 ABIv11 build. Web form only, no FTP:
# index.php?function=submit (no captcha; fields f_name f_description f_version
# f_author f_submitter f_email f_url f_donateurl f_category f_userfile
# f_replaces f_requirements f_license f_distribute f_text=body). A replace of
# a file we did not upload ourselves waits for the original uploader's
# confirmation.
# Own subdirectory for the same reason as OS4Depot: never a lowercase twin of
# an Aminet archive in the same directory on a case-insensitive filesystem.
# (AROSARCHIVES_ROOT is set at the top, next to AMINET_ROOT.)
write_arosarchives_pair() {
    # $1 Aminet base (Amigram-AROS / -AROS64), $2 their file name,
    # $3 requirements text
    # $4 "new" = first upload of this file: the form refuses a replaces: line
    # for a file the site does not have yet; drop the argument from the next
    # release on, when the site wants replaces:network/chat/<name>.lha.
    # Any other $4 is the name (without .lha) of the site's file this one
    # replaces, for a file whose name changed since the release before.
    aa_src="$AMINET_ROOT/$1.lha"; aa_readme="$AMINET_ROOT/$1.readme"
    if [ ! -f "$aa_src" ]; then aa_src="$AROSARCHIVES_ROOT/$1.lha"; aa_readme="$AROSARCHIVES_ROOT/$1.readme"; fi
    [ -f "$aa_src" ] || return 0
    cp "$aa_src" "$AROSARCHIVES_ROOT/$2.lha"
    {
        printf 'name:%s\n' "$APP_NAME"
        printf 'description:%s\n' "${TAGLINE:-$SHORT_DESC}"
        printf 'version:%s\n' "$VERSION"
        printf 'author:Michele Dipace\n'
        printf 'submitter:Michele Dipace\n'
        printf 'email:michele.dipace@kaffeine.net\n'
        printf 'url:%s\n' "$REPO_URL"
        printf 'donateurl:%s\n' "$KOFI_URL"
        printf 'category:network/chat\n'
        case "${4:-}" in
            new) ;;
            '') printf 'replaces:network/chat/%s.lha\n' "$prev_lower${2#"$app_lower"}" ;;
            *) printf 'replaces:network/chat/%s.lha\n' "$4" ;;
        esac
        printf 'requirements:%s\n' "$3"
        printf 'license:GPL\n'
        printf 'distribute:yes\n'
        printf 'hend:\n\n'
        awk 'flip { print } /^$/ && !flip { flip = 1 }' "$aa_readme"
    } > "$AROSARCHIVES_ROOT/${2}_lha.readme"
}
if [ "$AMINET" = "1" ] && { [ -f "$AMINET_ROOT/$APP_NAME-AROS.lha" ] || [ -f "$AMINET_ROOT/$APP_NAME-AROS64.lha" ] || [ -f "$AMINET_ROOT/$APP_NAME-ARM64.lha" ] || [ -f "$AMINET_ROOT/$APP_NAME-ARM64-New.lha" ] || [ -f "$AMINET_ROOT/$APP_NAME-AROS64-ABIv1.lha" ]; }; then
    mkdir -p "$AROSARCHIVES_ROOT"
    write_arosarchives_pair "$APP_NAME-AROS" "$app_lower.i386-aros" \
        "AROS i386 ABIv0 (AROS One, Icaros) with its TCP/IP stack"
    write_arosarchives_pair "$APP_NAME-AROS64" "$app_lower.x86_64-aros-v11" \
        "AROS x86_64 ABIv11 (AROS One x64) with its TCP/IP stack; for the ABIv1 line take $app_lower.x86_64-aros-$AROS_ABIV1_SNAPSHOT"
    # ABIv1 builds carry the AROS snapshot they were built and tried on at
    # the end of the name (the site's rule from 2026-12-20: "x86_64-aros-
    # 202612"), and Requirements says which snapshots they run on. The
    # 0.9 files without it (amigram.x86_64-aros, amigram.aarch64-aros,
    # amigram-new.aarch64-aros) are replaced by these.
    # Eighth package: x86_64 ABIv1 ("-v11" marks the other x86_64 line).
    write_arosarchives_pair "$APP_NAME-AROS64-ABIv1" "$app_lower.x86_64-aros-$AROS_ABIV1_SNAPSHOT" \
        "AROS x86_64 ABIv1 $AROS_ABIV1_SNAPSHOT_NAME snapshot (AROS.games 2.0, nightlies from 2026-11-24) with its TCP/IP stack. Will not work on older snapshots. For ABIv11 (AROS One x64) take $app_lower.x86_64-aros-v11" "$app_lower.x86_64-aros"
    # Sixth package since 0.0.94: the site already files ARM64 uploads under
    # the aarch64-aros suffix (pintp, commander_keen_4, super_trevor_land).
    # From the 2026-12-20 rule it carries its own snapshot too and replaces
    # the plain amigram.aarch64-aros of 0.9.
    write_arosarchives_pair "$APP_NAME-ARM64" "$app_lower.aarch64-aros-$AROS_ARM_OLD_SNAPSHOT" \
        "AROS aarch64 ABIv1 $AROS_ARM_OLD_SNAPSHOT_NAME snapshot and AROS built up to 2026-11-23 (Raspberry Pi 4, 400 and 5) with its TCP/IP stack. Will not work on snapshots from 2026-11-24: for those (piAROS 0.6) take $app_lower.aarch64-aros-$AROS_ABIV1_SNAPSHOT" "$app_lower.aarch64-aros"
    # Seventh package: aarch64 for AROS from 2026-11-24, with the snapshot
    # suffix as above.
    write_arosarchives_pair "$APP_NAME-ARM64-New" "$app_lower.aarch64-aros-$AROS_ABIV1_SNAPSHOT" \
        "AROS aarch64 ABIv1 $AROS_ABIV1_SNAPSHOT_NAME snapshot (piAROS 0.6, Raspberry Pi 4, 400 and 5) with its TCP/IP stack. Will not work on snapshots before 2026-11-24: for those take $app_lower.aarch64-aros-$AROS_ARM_OLD_SNAPSHOT" "$app_lower-new.aarch64-aros"
    echo
    echo "AROS Archives pairs ready in: $AROSARCHIVES_ROOT (up to 5 x .lha + _lha.readme; ABIv1 names end in the snapshot)"
    echo "Submit: https://archives.arosworld.org/index.php?function=submit (web form,"
    echo "        no FTP); queue: index.php?function=uploads"
    echo "        Set f_passphrase on OUR uploads (value in SECRETS, never here):"
    echo "        without it every replace waits for the previous uploader's ok."
fi

# --- MorphOS-Storage (fixed release channel since 0.0.6) ---------------------
# Web form only (https://www.morphos-storage.net/?page=submit), no account but
# a CAPTCHA: Michele submits. Hand him Amigram-MOS.lha + its readme and
# the description block; agent prepares, human clicks.
if [ "$AMINET" = "1" ] && [ -f "$AMINET_ROOT/$APP_NAME-MOS.lha" ]; then
    echo
    echo "MorphOS-Storage (Michele, web form + captcha):"
    echo "  https://www.morphos-storage.net/?page=submit"
    echo "  archive: $AMINET_ROOT/$APP_NAME-MOS.lha"
    echo "  readme:  $AMINET_ROOT/$APP_NAME-MOS.readme"
    echo "  name: $APP_NAME  version: $VERSION  title: $APP_TITLE"
fi
