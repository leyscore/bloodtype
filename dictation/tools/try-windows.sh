#!/bin/sh
# `try-linux.sh` with the Windows program under Wine: the key is held, a recorded voice is the microphone, and the words
# must arrive in Notepad. try-windows.sh PROGRAM.exe MODELS_FOLDER VOICE.wav OUT_FOLDER WINE_PREFIX
set -e
app=$1 models=$2 voice=$3 out=$4 prefix=$5
mkdir -p "$out"; rm -rf "$out/home"; mkdir -p "$out/home" "$out/run"; chmod 700 "$out/run"
ln -s "$models" "$out/home/models"
printf '{"keys":[%s],"speaks":"%s","model":"%s","kept":30,"mends":[],"never":[]}' "${KEYS-228}" "${SPEAKS-fr}" "$MODEL" > "$out/home/choices.json"
export DISPLAY=:${SCREEN-89} XDG_RUNTIME_DIR="$out/run" PULSE_SERVER="unix:$out/run/pulse/native"
all=
trap 'env -i WINEPREFIX="$prefix" /usr/lib/wine/wineserver64 -k 2>/dev/null; kill $all 2>/dev/null; wait 2>/dev/null' EXIT INT TERM
Xvfb $DISPLAY -screen 0 1280x800x24 >/dev/null 2>&1 & all="$all $!"
pulseaudio -n --daemonize=no --exit-idle-time=-1 -L "module-native-protocol-unix auth-anonymous=1" -L "module-null-sink sink_name=room" -L "module-remap-source master=room.monitor source_name=mic" >"$out/pulse.log" 2>&1 & all="$all $!"
sleep 1.5
pactl set-default-source mic
# Someone who listens closely: without, this sound comes in pieces of two seconds and the first words are lost.
parec -d mic --latency-msec=20 >/dev/null 2>&1 & all="$all $!"
openbox >/dev/null 2>&1 & all="$all $!"
wine() { env -i HOME="$out/home" PATH=/usr/bin:/bin DISPLAY=$DISPLAY WINEPREFIX="$prefix" WINEDEBUG=-all LANG=C.UTF-8 PULSE_SERVER="$PULSE_SERVER" XDG_RUNTIME_DIR="$XDG_RUNTIME_DIR" BLOODTYPE_HOME="Z:$out/home" /usr/lib/wine/wine64 "$@"; }
wine notepad >/dev/null 2>&1 & all="$all $!"
sleep 6
wine "$app" --quiet >"$out/app.log" 2>&1 & all="$all $!"
sleep 3
xdotool mousemove 400 300 click 1; sleep 0.5
xdotool keydown Control_R
paplay --device=room "$voice" & play=$!
i=0
while kill -0 $play 2>/dev/null; do sleep 1; i=$((i+1)); scrot -o "$out/hears-$i.png"; done
xdotool keyup Control_R
t=$(date +%s%N)
i=0; while [ ! -s "$out/home/dictations.jsonl" ] && [ $i -lt 200 ]; do sleep 0.05; i=$((i+1)); done
echo "written after the key went up: $((($(date +%s%N)-t)/1000000)) ms"
sleep 1; scrot -o "$out/after.png"
cat "$out/home/dictations.jsonl"; echo; cat "$out/app.log"
