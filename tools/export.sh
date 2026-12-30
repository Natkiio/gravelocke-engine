#!/bin/sh
# Turns a game into a Mac app: tools/export.sh demos/graveyard "Graveyard"
# The app goes in the export folder, with a zip of it for sharing.
set -e
GAME=${1:?Which folder is the game in?}
NAME=${2:?What is the game called?}
GAME=$(cd "$GAME" && pwd)
cd "$(dirname "$0")/.."
[ -f "$GAME/scenes/main.scene" ] || { echo "$GAME has no scenes/main.scene."; exit 1; }
case $NAME in *[!A-Za-z0-9\ _-]*) echo "Use only letters, numbers, spaces, - and _ in the name."; exit 1;; esac
ID=org.gravelocke.$(echo "$NAME" | tr 'A-Z _' 'a-z--')
APP="export/$NAME.app"

MACOSX_DEPLOYMENT_TARGET=14.4 "$HOME/.blood/bin/blood" build --release gravelocke.main -o gravelocke
rm -rf "$APP" "export/$NAME.zip"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources/data" "$APP/Contents/Resources/game"
cp gravelocke "$APP/Contents/MacOS/$NAME"
cp data/font.png data/gravelocke.lua "$APP/Contents/Resources/data/"
cp -R vendor/licences "$APP/Contents/Resources/licences"
# Players don't need the Blender files, only the models made from them.
for f in models textures scripts scenes; do
    [ -d "$GAME/$f" ] && rsync -a --exclude='.*' --exclude='*.blend*' --exclude='*.glb' --exclude='*.gltf' --exclude='*.fbx' "$GAME/$f" "$APP/Contents/Resources/game/"
done
echo "$NAME" > "$APP/Contents/Resources/game/name.txt"

cat > "$APP/Contents/Info.plist" <<X
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleName</key><string>$NAME</string>
<key>CFBundleExecutable</key><string>$NAME</string>
<key>CFBundleIdentifier</key><string>$ID</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>LSMinimumSystemVersion</key><string>14.4</string>
<key>LSApplicationCategoryType</key><string>public.app-category.games</string>
<key>NSHighResolutionCapable</key><true/>
</dict></plist>
X

# "-" signs it without an Apple account.
codesign --force --sign "${SIGN_AS:--}" --options runtime "$APP"
codesign --verify --strict "$APP"
ditto -c -k --keepParent "$APP" "export/$NAME.zip"
du -sh "$APP" "export/$NAME.zip"
