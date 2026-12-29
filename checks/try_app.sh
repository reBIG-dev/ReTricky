# Every step runs, also after one that failed; the summary is at the end.
root=$PWD; results=$root/results; mkdir -p "$results"; failed=""
limit() { perl -e '$s=shift; $p=fork; if(!$p){setpgrp(0,0); exec @ARGV} $SIG{ALRM}=sub{print "!!! stopped after $s s\n"; kill 9,-$p; exit 99}; alarm $s; waitpid $p,0; exit($?>>8 || ($?&127 ? 98 : 0))' "$@"; }
step() { echo "=== $(date +%T) $1"; shift; limit 400 "$@" || { echo "!!! FAILED"; failed="$failed | $*"; }; }
zip=$(ls build/release/*-macos.zip); player="$HOME/Library/Application Support/ReTricky"
work=$(mktemp -d); /usr/bin/tar -xf "$zip" -C "$work"; mv "$work"/*/ReTricky.app /Applications/
app=/Applications/ReTricky.app; res=$app/Contents/Resources; inst=$res/installer; py=$inst/python/python
step "signature" codesign --verify --deep --strict --verbose=2 $app
for p in $app/Contents/MacOS/* $inst/compiler/zig $py $inst/python/*.dylib $inst/lifter/capstone/lib/*.dylib; do
  echo "$p: $(lipo -archs "$p")"; otool -L "$p" | tail -n +2 | grep -v "/usr/lib\|/System" ; done
vtool -show-build $app/Contents/MacOS/retricky | grep minos
du -sh $app; ls -l "$zip"
xattr -w -r com.apple.quarantine "0081;00000000;Safari;" $app
spctl --status; limit 60 spctl -a -vv $app || true
git clone -q --depth 1 --branch v0.19.0 https://github.com/sp00nznet/xboxrecomp.git "$work/lifter"
xbe=$work/lifter/tools/conformance/test.xbe
cat > "$work/install.py" <<'P'
import sys, time, os
from pathlib import Path
installer, xbe, work, out = map(Path, sys.argv[1:5])
sys.path.insert(0, str(installer / "tools/lifter"))
import lift, build_game_code as b
class L(b.BundledLift):
    def change_functions(self, *a): pass
start = time.time()
L(xbe=xbe, work=work, output=work/"translated", lifter_dir=installer/"lifter").run_all(True)
lib = b.compile_library(str(installer/"compiler/bin/clang"), work/"translated", work)
out.mkdir(parents=True, exist_ok=True); os.replace(lib, out/lib.name)
print("built", out/lib.name, round(time.time()-start), "s", sys.version, os.uname().machine)
P
flags="-E -s -u -B -X utf8"
step "install step, Apple silicon" $py $flags "$work/install.py" $inst $xbe "$work/w1" "$player"
file "$player/game-code.dylib"; codesign -dv "$player/game-code.dylib"
arch -x86_64 /usr/bin/true 2>/dev/null || softwareupdate --install-rosetta --agree-to-license || true
step "install step, Intel" arch -x86_64 $py $flags "$work/install.py" $inst $xbe "$work/w2" "$work/intel"
file "$work/intel/game-code.dylib"
step "launcher picture" /usr/bin/env $app/Contents/MacOS/retricky-launcher --screenshot "$results/launcher.bmp"
for page in mods community settings; do
  step "$page page" /usr/bin/env $app/Contents/MacOS/retricky-launcher --page $page --screenshot "$results/$page.bmp"
done
mkdir -p "$player/game-data"; cp $xbe "$player/game-data/default.xbe"
echo "=== $(date +%T) game with the test program"
(cd "$player" && $app/Contents/MacOS/retricky) & sleep 15; limit 20 screencapture -x "$results/screen.png"; pkill -9 -x retricky; pkill -9 -x retricky-launcher
echo "=== $(date +%T) opened like a player does"
# Without the mark of a download it opens, as after Open Anyway.
xattr -dr com.apple.quarantine $app
step "open" /usr/bin/open $app; sleep 10; limit 20 screencapture -x "$results/open.png"
pgrep -x retricky-launcher || { echo "!!! the launcher is not running"; failed="$failed | not running"; }
pkill -9 -x retricky-launcher
find "$player" -maxdepth 2 | head -40; cp -r "$player/logs" "$results/" 2>/dev/null; tail -n 40 "$player"/logs/*.log
step "signature after all that" codesign --verify --deep --strict $app

# As RecompLauncher does it: from the folder it unpacked the zip to. Everything stays there.
own=$work/recomp; mkdir "$own"; /usr/bin/tar -xf "$zip" -C "$own"; own=$(echo "$own"/*); ls -la "$own"
before=$(find "$player" | sort | shasum)
says() { out=$(RECOMPLAUNCHER=1 limit 60 "$own/ReTricky.app/Contents/MacOS/retricky-launcher" "${@:3}" 2>&1); code=$?; echo "$out (code $code)"; [ $code = "$1" ] && case "$out" in *"$2"*) true;; *) false;; esac || { echo "!!! FAILED"; failed="$failed | recomplauncher $2"; }; }
[ -f "$own/recomplauncher.json" ] || failed="$failed | no recomplauncher.json"
echo "=== recomplauncher: not a disc"; echo hello > "$work/no.iso"; says 1 "wrong-input game" --install "--disc=$work/no.iso"
echo "=== recomplauncher: installed already"; mkdir "$own/game-data"; cp $xbe "$own/game-data/default.xbe"
cp "$player/game-code.dylib" "$own/"; cp "$inst/game-code-version.txt" "$own/"; says 0 "Already built" --install "--disc=$work/no.iso"
echo "=== recomplauncher: the code is missing, so it starts building (the test program cannot be built this way)"
rm "$own/game-code-version.txt"; says 1 "progress 0." --install; tail -n 15 "$own"/logs/*.log
says 0 "" --screenshot "$work/recomp.bmp"; find "$own" -maxdepth 2 | grep -v "game-data/"
[ "$before" = "$(find "$player" | sort | shasum)" ] || { echo "!!! wrote into Application Support"; failed="$failed | wrong folder"; }
step "signature in RecompLauncher's folder" codesign --verify --deep --strict "$own/ReTricky.app"

# An update from the same zip, called 9.0.
mkdir "$work/site"; cp "$zip" "$work/site/ReTricky-9.0-macos.zip"; cd "$work/site"
cat > latest.json <<J
{"tag_name":"v9.0","assets":[{"name":"ReTricky-9.0-macos.zip","size":$(stat -f %z *.zip),"digest":"sha256:$(shasum -a 256 *.zip | cut -d' ' -f1)","browser_download_url":"http://localhost:8000/ReTricky-9.0-macos.zip"}]}
J
# Bound to one address: otherwise it looks its own name up, which takes too long there.
python3 -m http.server --bind 127.0.0.1 > /dev/null 2>&1 &
cd "$root"; b=build/macos-release
cp checks/try_update.cpp launcher/; cat >> launcher/CMakeLists.txt <<'C'
add_executable(try_update try_update.cpp updater.cpp update_files_mac.cpp release_info.cpp json_value.cpp release_notes.cpp system_programs.cpp)
target_link_libraries(try_update PRIVATE retricky::input retricky::core retricky::modding SDL3::SDL3-static)
C
cmake --preset macos-release -DRETRICKY_LATEST_RELEASE_ADDRESS=http://localhost:8000/latest.json > /dev/null && cmake --build $b --target try_update
curl -s --retry 10 --retry-connrefused http://localhost:8000/latest.json
step "update" $b/launcher/try_update $app "$player"
ls -d /Applications/ReTricky*; step "signature after the update" codesign --verify --deep --strict $app
step "start after the update" $b/launcher/try_update $app "$player" look; ls -d /Applications/ReTricky*
git checkout -q launcher; rm -f launcher/try_update.cpp # The tests are built from the same folder.
kill %1 %2 %3 2>/dev/null; pkill -f http.server; pkill -9 -x retricky-launcher; pkill -9 -x retricky # Anything left running would hold the step open.
# Small pictures in the log, to look at without downloading.
for f in launcher.bmp mods.bmp community.bmp open.png; do [ -f "$results/$f" ] && sips -Z 900 -s format jpeg -s formatOptions 45 "$results/$f" --out "$work/$f.jpg" > /dev/null && echo "PICTURE $f $(base64 -i "$work/$f.jpg" | tr -d '\n')"; done
echo "FAILED STEPS:$failed"; [ -z "$failed" ]
