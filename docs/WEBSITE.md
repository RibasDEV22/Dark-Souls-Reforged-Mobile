# Dark Souls: Reforged Mobile website

Static bilingual landing page. GitHub Pages: Settings → Pages → Build and deployment → Source → GitHub Actions. The Pages workflow publishes the static contents of docs/. No framework build is required.

Serve locally using `python3 -m http.server 8000 --directory docs` (HTTP is required to fetch the binary video parts). Gameplay video is a 37-second H.264 MP4 split into 14 binary parts; app.js joins them on demand. The original six screenshots are included. Performance is a developer report; full in-game synchronization is still experimental/in development.

Downloads and changelogs use the public release repository. Game development is maintained separately.
