#!/bin/sh
# A whole dictation on a screen nobody sees: the key is held, a recorded voice is the microphone, and the words must arrive
# in a terminal. try-linux.sh PROGRAM MODELS_FOLDER VOICE.wav OUT_FOLDER
# PEOPLE=true to be told who speaks. MODEL=parakeet-v3 for that model, whose file is then in the folder.
# Needs Xvfb, openbox, xterm, xdotool, scrot, pulseaudio, ffmpeg.
set -e
app=$1 models=$2 voice=$3 out=$4
mkdir -p "$out"; rm -rf "$out/home"; mkdir -p "$out/home"
ln -s "$models" "$out/home/models"
printf '{"keys":[228],"speaks":"%s","model":"%s","people":%s,"kept":30,"mends":[],"never":[]}' "${SPEAKS-fr}" "$MODEL" "${PEOPLE-false}" > "$out/home/choices.json"
export DISPLAY=:${SCREEN-88} BLOODTYPE_HOME="$out/home" XDG_RUNTIME_DIR="$out/run" PULSE_SERVER="unix:$out/run/pulse/native" LANG=fr_FR.UTF-8 HOME="$out/home"
mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"
all=
trap 'kill $all 2>/dev/null; wait 2>/dev/null' EXIT INT TERM
Xvfb $DISPLAY -screen 0 1280x800x24 >/dev/null 2>&1 & all="$all $!"
pulseaudio -n --daemonize=no --exit-idle-time=-1 -L "module-native-protocol-unix auth-anonymous=1" -L "module-null-sink sink_name=room" -L "module-remap-source master=room.monitor source_name=mic" >"$out/pulse.log" 2>&1 & all="$all $!"
sleep 1.5
pactl set-default-source mic
openbox >/dev/null 2>&1 & all="$all $!"
xterm -geometry 90x12+100+100 -e sh -c "cat > '$out/typed.txt'" & all="$all $!"
sleep 1
"$app" --quiet >"$out/app.log" 2>&1 & me=$!; all="$all $me"
sleep 1.2
# openbox does not always hear the first click.
for i in 1 2 3 4 5 6; do xdotool getactivewindow >/dev/null 2>&1 && break; xdotool mousemove 30$i 200 click 1; sleep 0.3; done
count() { grep -E 'VmRSS|VmHWM|Threads|RssAnon' /proc/$me/status | tr -s '\t\n' '  '; echo; }
echo "at rest: $(count)"
xdotool keydown Control_R
paplay --device=room "$voice" & play=$!
i=0
while kill -0 $play 2>/dev/null; do sleep 1; i=$((i+1)); scrot -o "$out/hears-$i.png"; done
xdotool keyup Control_R
t=$(date +%s%N)
i=0; while [ ! -s "$out/home/dictations.jsonl" ] && [ $i -lt 100 ]; do sleep 0.05; i=$((i+1)); done
echo "written after the key went up: $((($(date +%s%N)-t)/1000000)) ms"
sleep 0.5; scrot -o "$out/after.png"
echo "after: $(count)"
sleep 0.6; xdotool key Return; sleep 0.3
echo "typed: $(cat "$out/typed.txt")"
cat "$out/home/dictations.jsonl"; echo
top -b -n 2 -d 3 -p $me | tail -1
cat "$out/app.log"
