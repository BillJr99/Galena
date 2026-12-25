#!/usr/bin/env bash
# Build the offline web app folder under dist/galena-<version>/web/:
#   index.html            the start page, linking every tool
#   channels.html, dm32-backup.html, flasher.html, repeaters.html
#   SHA256SUMS            a digest of every file in the folder
# Every shipped page is ONE file with no `import`: a browser refuses module imports on a file:// page, so
# tools/galena/inline-pages.py flattens each page's module graph (the tools/galena wrapper and the shared rules it
# reaches) into one plain <script>. The sources in tools/ keep their imports. Nothing loads from the network, and
# this script checks that (tools/ci/check_offline_pages.py) so a page that grows a CDN link fails here.
# The installer is different: its template carries build-time marks (__VERSION__, __B64__, __SHA__), so it is only
# packaged when the release script has built it with make_flasher.py; it goes through the same inliner.
set -euo pipefail

cd "$(dirname "$0")/../.."

version="${GALENA_VERSION:-}"
[ -n "$version" ] || { echo "offline-build: set GALENA_VERSION" >&2; exit 2; }
out="dist/galena-$version/web"
[ -d "dist/galena-$version" ] || mkdir -p "dist/galena-$version"

inliner="tools/galena/inline-pages.py"
[ -f "$inliner" ] || { echo "offline-build: missing $inliner" >&2; exit 1; }

rm -rf "$out"
mkdir -p "$out"
for page in channels.html dm32-backup.html repeaters.html; do
  [ -f "tools/$page" ] || { echo "offline-build: missing tools/$page" >&2; exit 1; }
  # In place, from a copy in the package: the sources in tools/ stay as they are.
  cp "tools/$page" "$out/$page"
  python3 "$inliner" "$out/$page"
done
with_installer=0
if [ -f build/wavex-dm32-installer.html ]; then
  cp build/wavex-dm32-installer.html "$out/flasher.html"
  python3 "$inliner" "$out/flasher.html"
  with_installer=1
fi

python3 tools/ci/check_offline_pages.py --dir "$out"

if [ "$with_installer" = "1" ]; then
  installer_line='    <li><a href="flasher.html">Install firmware<span>The WaveX/Galena installer, and Baofeng'"'"'s own file to go back to stock.</span></a></li>'
else
  installer_line=''
fi

cat > "$out/index.html" <<HTML
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Galena DM-32 offline tools</title>
<style>
  body { margin:0; background:#000; color:#fff; font:16px/1.5 -apple-system, "Segoe UI", system-ui, sans-serif; }
  main { max-width:720px; margin:0 auto; padding:28px 18px 60px; }
  h1 { font-size:24px; margin:0 0 6px; }
  .lede { color:#8e8e93; margin:0 0 20px; }
  ul { list-style:none; margin:0; padding:0; }
  li { margin:0 0 10px; }
  a { display:block; background:#1c1c1e; color:#fff; border-radius:14px; padding:14px 16px; text-decoration:none; }
  a span { display:block; color:#8e8e93; font-size:14px; font-weight:400; }
  .warn { background:#2b1d10; border-radius:12px; padding:12px 14px; margin:0 0 18px; }
  .warn b { color:#ff9f0a; }
</style>
</head>
<body>
<main>
  <h1>Galena DM-32 tools</h1>
  <p class="lede">Every page here works with no internet connection. Open this file in Google Chrome or Microsoft Edge on a desktop PC.</p>
  <div class="warn"><b>UNTESTED:</b> Galena has never been tested on a real radio. Do not use it on a real radio. If you do, it is at your own risk: there is no warranty, and the author accepts no liability for damage, injury, license violations or legal trouble. Transmit only with a license for the band.</div>
  <ul>
    <li><a href="channels.html">Channels<span>Edit a channel file and save a copy.</span></a></li>
    <li><a href="dm32-backup.html">Backup and restore<span>Read the radio's whole memory chip, and put your channels back.</span></a></li>
    <li><a href="repeaters.html">Repeaters<span>Build the repeater list from RepeaterBook, CHIRP or Anytone exports.</span></a></li>
__INSTALLER__
  </ul>
</main>
</body>
</html>
HTML

# The heredoc above is quoted, so the link line is expanded here rather than at write time. SHA256SUMS comes last,
# after every file in the folder, so it covers the start page too.
sed -i "s|^__INSTALLER__$|$installer_line|" "$out/index.html"
grep -q "__INSTALLER__" "$out/index.html" && { echo "offline-build: the start page still carries its placeholder" >&2; exit 1; }

(
  cd "$out"
  rm -f SHA256SUMS
  find . -type f ! -name SHA256SUMS -printf '%P\n' | LC_ALL=C sort | xargs sha256sum > SHA256SUMS
)

echo "offline-build: wrote $out ($(wc -l < "$out/SHA256SUMS") files)"
