# Tekken 5 Rollback · Solución de problemas

[Guía de inicio](QUICKSTART.md) · [Lista completa de mensajes en inglés](../TROUBLESHOOTING.md)

## El lanzador no se abre o falta un archivo

Cierra las demás copias. Extrae todo el ZIP de Windows x64 en otra carpeta vacía donde puedas guardar archivos.
Ejecuta **Start Tekken 5 Rollback.cmd** desde esa carpeta. Si desapareció un archivo, revisa el historial de protección
de Seguridad de Windows. Mantén la protección activa y verifica el paquete antes de confiar en un archivo bloqueado.

## El juego rechaza la ISO o ya no la encuentra

En **Compilar → Examinar…**, selecciona de nuevo la imagen de tu propio disco original
de **Tekken 5 USA (SLUS-21059 v1.00)**. La ISO correcta ocupa **4 483 547 136 bytes**.
Las imágenes modificadas o de otras regiones o revisiones no pasan la verificación.
La comprobación rápida del disco puede pasar aunque haya datos dañados. Si falla la verificación completa,
[compara el SHA-256](FAQ.md) y, si hace falta, vuelve a crear la imagen desde el disco original.
Mantén la ISO disponible en la misma ruta después de compilar.

También sirve una copia BIN/CUE: elige el archivo `.cue` o `.bin` y el launcher crea la ISO.

## Se interrumpió la compilación o falta espacio

Deja al menos 1 GiB libre en la unidad de instalación y algo más para registros y partidas guardadas.
Cierra el juego, espera a que termine cualquier otra compilación y vuelve a pulsar **COMPILAR JUEGO**
en la misma instalación. Si vuelve a fallar, pulsa **Abrir log de compilación** y busca el primer error
antes de `BUILD FAILED` en `logs/build_game.log`.

## La pantalla se queda negra o el juego va lento

Un combate puede tardar hasta un minuto en cargar. La ventana indica que está cargando: no la cierres o contará
como abandono. Solo es un fallo si sigue en negro después de un minuto.

En ese caso, cierra el juego. En **Ajustes**, desactiva **Pantalla completa** y elige **Automático** en **Motor de renderizado**.
Si sigue fallando, prueba **Direct3D 11**. Baja la resolución a la nativa y prueba sin conexión.
Si se cierra el juego, revisa `logs/launcher/last_run.log` antes de volver a abrirlo.

## El control no responde

Conéctalo antes de abrir el juego. Ve a **Jugar offline → Configurar controles…**. Elige **Probar**
y revisa los botones de P1. Pulsa Esc para salir de la prueba y luego **Guardar**.
En línea, cada jugador usa P1 en su PC. Prueba el teclado para descartar un problema del control.
[Controles predeterminados](CONTROLS.md).

## No conseguimos jugar juntos

- **Compilaciones distintas.** Comparen los datos de **Ajustes → Carpetas**. Usen la misma versión de
  Tekken 5 Rollback y vuelvan a compilar en ambas PC. Nunca copien el archivo `game.dll` de la otra persona.
- **Lista vacía o error al entrar.** Comprueben que el servidor esté activo y que ambos hayan elegido
  el mismo servidor de confianza con apodos distintos. Si no admite invitados, usen cuentas.
  Eviten probar contraseñas una y otra vez.
- **El chat funciona pero se agota el tiempo de conexión.** Cierren el juego offline. Permitan que el lanzador
  y el juego se comuniquen en su red de confianza. Mantengan activo el firewall.
  [Puertos y servidores de retransmisión](ONLINE.md).
- **Desincronización o resultados distintos.** Detengan la serie. Comparen la versión y el ID de compilación.
  Anoten el asalto, los luchadores, el escenario y lo que vio cada uno. Incluso con la misma compilación
  puede haber un error en la beta.

## Mensajes de la ventana del juego

- No se pudo abrir la ventana del juego. Prueba otro motor gráfico o desactiva la pantalla completa en el lanzador.
- No se pudo iniciar el juego. Comprueba la imagen del disco en el lanzador y vuelve a compilar el juego.
- No se pudo iniciar el combate. Comprueba los ajustes del combate e inténtalo de nuevo.
- El juego dejó de responder. Reinícialo desde el lanzador.
- No se pudo guardar tu progreso. Comprueba el espacio libre y los permisos de escritura de la carpeta «save».
- El juego ya está en marcha. Cierra su ventana antes de volver a iniciarlo.
- Los ajustes de inicio no son válidos. Revísalos en el lanzador e inténtalo de nuevo.
- StarBlade de Arcade History aún no funciona en esta versión. Tus partidas guardadas están a salvo. Vuelve a iniciar el juego desde el lanzador.
- El archivo de tu tarjeta de memoria estaba dañado. El juego usa la última copia; el archivo dañado sigue en la carpeta «save».
- El archivo de tu tarjeta de memoria estaba dañado y no había copia. El juego empieza con una tarjeta vacía; el archivo dañado sigue en la carpeta «save».

## Cómo reportar un problema sin exponer tus datos

En **Jugar offline**, prueba primero **Revisar mi problema...**. En **Reportar un problema...**,
elige **Guardar informe** y revisa el contenido antes de enviarlo. Indica la versión de la beta,
el ID de compilación, el mensaje exacto, los pasos para reproducir el fallo y si jugabas en línea o sin conexión.
Quita nombres, rutas personales, datos de red, contraseñas, claves de sesión y códigos de recuperación.
Nunca adjuntes la ISO, la carpeta `game/`, partidas guardadas ni archivos de inicio de sesión.

Más información sobre [problemas conocidos](KNOWN_ISSUES.md) y [privacidad](PRIVACY.md).

Linux y Steam Deck: consulta [LINUX.md](LINUX.md).
