# Publicar una versión

Publicar, el tag y `main` necesitan siempre el permiso del usuario.

**En GitHub solo se publican versiones viables y terminadas** (regla del 1-1-2027). Nada de pruebas ni versiones a medias, ni como release ni como pre-release. Los
paquetes de prueba se quedan en el portátil, en `dist/`, con su SHA-256. Para escanearlos, ver el paso 6.
Ni las notas, ni los commits, ni las issues llevan firma de la herramienta con la que se escriben.

1. **Notas** en `packaging/notas/VERSION.md`: qué trae y **qué no trae todavía**. Lo que esté hecho en otra rama y no vaya en esta versión no se
   da por incluido; si el usuario ya lo ha probado en otra rama, se le avisa antes de publicar. Con la 0.2.0 no se hizo, y pareció que la
   actualización había fallado: el menú de la tele solo estaba en `feat/menu-tv`. Decir también si actualizar recompila el juego.
2. **Versión**: `VERSION` y `STAGE` en el `Makefile`, y el estado en `README.md` y `README.es.md`.
3. **Símbolos** de la versión anterior: copiar `build/release/gatcha-*` a `build/simbolos/VERSION-ANTERIOR/`. Sin ellos no se lee la pila de sus fallos.
4. **Commit, y después `make tarball`**: el ejecutable lleva el commit, y un «+» detrás quiere decir que había cambios sin guardar.
   `./gatcha-force --version` lo dice.
5. **Prueba** del paquete en una carpeta aparte (`docs/PRUEBA-STEAMDECK.md`). Apuntar el SHA-256.
6. **Escanear antes de publicar**, con la API de VirusTotal y la clave del usuario (`~/.config/virustotal/apikey`). RecompLauncher retiene la versión con 3 motores o
   más. Si alguno avisa, no se publica: se mira cuáles y por qué. Reglas:
   - permiso del usuario **cada vez**, diciéndole qué fichero se sube y para qué;
   - la clave no se copia al repo, a los registros, a la CI ni a ningún otro sitio, y no se muestra;
   - solo ficheros nuestros, nunca nada del juego;
   - dentro de los límites de la API gratuita.
7. **Release en GitHub**, con el permiso del usuario, con el tag y los ficheros escaneados, sin cambiarlos: `gh release create vX.Y.Z --latest`. Descargarlos de la
   página y comparar el SHA-256.
8. Mirar el resultado en la página Security Scans de RecompLauncher (`recomplauncher.com/dev?view=scans`), desde la cuenta del usuario.
9. Cerrar sus issues y poner al día el ROADMAP.
