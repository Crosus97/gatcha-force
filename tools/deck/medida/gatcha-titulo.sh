#!/bin/bash
# Prueba de oído del título en modo juego, lanzada desde Steam. Dura 100 s y se cierra sola: elige
# «START WITHOUT SAVING» hacia los 11 s, y siguen el título, el menú y la demo.
# titulo.log: registro del juego y estado de la salida de audio; titulo.pcm: lo enviado a la
# tarjeta (s16 estéreo, 32 kHz). Son datos del juego: no salen de la Deck ni van al repo.
cd "$HOME/gatcha-force-dev/runtime" || exit 1
unset LD_PRELOAD  # la superposición de Steam no entra en la prueba
log=titulo.log
{ date; echo "sesion ${XDG_CURRENT_DESKTOP:-?} gamescope=${GAMESCOPE_WAYLAND_DISPLAY:-no}"
  env | grep -E '^(SDL_|PULSE|PIPEWIRE|ALSA|XDG_RUNTIME_DIR|LD_LIBRARY_PATH)'; } > $log
audio() { echo "== audio a los $1 s"; pactl get-default-sink; pactl get-sink-volume @DEFAULT_SINK@
  pactl get-sink-mute @DEFAULT_SINK@; pactl list short sinks; pactl list sink-inputs; }
( LD_LIBRARY_PATH=; export LD_LIBRARY_PATH; t=0
  for s in 2 15 25 45 80; do sleep $((s - t)); t=$s; audio $s; done ) > titulo-audio.txt 2>&1 &
timeout -s INT 100 ./gatcha-runtime --iso "Gotcha Force (USA).iso" --sin-tarjeta --guion "600:UP,660:A" \
  --volcado-audio titulo.pcm >> $log 2>&1
echo "rc=$?" >> $log
wait
cat titulo-audio.txt >> $log; rm -f titulo-audio.txt
