The icon of the MUI version on MorphOS.

original.png     as drawn, by an image model (gpt-image-2.6), 2026-12-24
normal-64.png    the same, cropped and scaled to 64 pixels
selected-64.png  darker, for the selected state
Amigram.info     both, with the launcher's fields:

  cat normal-64.png selected-64.png > two.png
  python3 scripts/make_png_icon.py two.png Amigram.info \
      --project --tool Amigram-MUI --stack 1048576

The butterfly is a drawing of our own, not the MorphOS logo.

drawer.info      the drawer's: a folder drawn by our own script with this
                 drawing on it, open when it is selected:

  python3 scripts/make-mui-drawer.py two.png
  python3 scripts/make_png_icon.py two.png drawer.info --drawer
