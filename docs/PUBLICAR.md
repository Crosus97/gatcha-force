# Publicar una versión

Publicar, el tag y `main` necesitan siempre el permiso del usuario.

1. **Notas** en `packaging/notas/VERSION.md`: qué trae y **qué no trae todavía**. Lo que esté hecho en otra rama y no vaya en esta versión no se
   da por incluido; si el usuario ya lo ha probado en otra rama, se le avisa antes de publicar. Con la 0.2.0 no se hizo, y pareció que la
   actualización había fallado: el menú de la tele solo estaba en `feat/menu-tv`. Decir también si actualizar recompila el juego.
2. **Versión**: `VERSION` y `STAGE` en el `Makefile`, y el estado en `README.md` y `README.es.md`.
3. **Símbolos** de la versión anterior: copiar `build/release/gatcha-*` a `build/simbolos/VERSION-ANTERIOR/`. Sin ellos no se lee la pila de sus fallos.
4. **Commit, y después `make tarball`**: el ejecutable lleva el commit, y un «+» detrás quiere decir que había cambios sin guardar.
   `./gatcha-force --version` lo dice.
5. **Prueba** del paquete en una carpeta aparte (`docs/PRUEBA-STEAMDECK.md`). Apuntar el SHA-256.
6. **Pre-release en GitHub**, con el tag y el fichero: `gh release create vX.Y.Z --prerelease`. Descargarlo de la página y comparar el SHA-256.
7. **Escanearla** en la página Security Scans de RecompLauncher (`recomplauncher.com/dev?view=scans`), desde la cuenta del usuario. RecompLauncher retiene
   la versión con 3 motores o más.
8. **Si está limpia**, pasarla a release normal, sin cambiar el fichero: `gh release edit vX.Y.Z --prerelease=false --latest`. Si no lo está, no se
   publica: se mira qué motores avisan y por qué.
9. Cerrar sus issues y poner al día el ROADMAP.
