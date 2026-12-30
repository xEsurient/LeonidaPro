# The website of LeonidaPro

Plain HTML, CSS and JavaScript, no build step. GitHub Pages serves this branch from its top folder.

- The changelog and the download button read the project's GitHub releases in the visitor's browser, so a new release shows up by itself.
- `releases.json` is a copy for when GitHub does not answer. It has the same fields as GitHub's list of releases.
- `payloads.json` is the source for PS5 Payload Manager. The project's workflow writes it and `releases.json` after each
  release (`.github/site_data.py` on the main branch), so do not change them by hand.
- `icons.json` has the icon that Payload Manager shows: `assets/icon.svg` as a data URI.
- The colors are the menu's own themes (`menu/theme.cpp`), and `assets/banners/` is a copy of the banners in `menu/assets/`: mixed pictures
  that `assets/banner.js` colors by the theme, as the menu does. `assets/header.png` is only for previews of links.
- Fonts: Barlow and Barlow Condensed, SIL Open Font License (`assets/fonts/OFL.txt`).

To look at it on your computer: `python3 -m http.server 8000`, then open `http://localhost:8000`.
