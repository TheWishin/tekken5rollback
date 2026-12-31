# Tekken Tag Rollback · Problemas conocidos de 0.1.0-beta.3

Prueba un combate corto sin conexión antes de [jugar en línea](ONLINE.md). Conserva tu ISO. Cierra el juego y haz una copia de `save/` antes de cambiar de versión.

## Partidas en línea

- El rollback es nuevo. Con una mala conexión o una PC lenta puedes ver pequeños saltos, cámara lenta o pausas cortas. Tekken Tag necesita para esto una PC más potente que Tekken 5. Si una partida va mal, elige **Ajustes → Netcode online → Input delay**. Entonces los dos juegan con input delay. Deja **Input delay online** en **Automático**.
- Falta comprobar que todas las CPU x64 den resultados idénticos. Comparen la versión y el ID de compilación antes de jugar. Si las pantallas muestran acciones o ganadores distintos, detengan la serie.
- Hace falta un lobby activo. Las partidas clasificatorias, los torneos y las opciones de espectador dependen del servidor. Si falla la conexión directa, puede que no haya un servidor de retransmisión disponible.
- El juego prepara el combate automáticamente. Espera a que empiece el asalto. La carga puede tardar hasta un minuto; deja la ventana abierta. Start y Select no sirven para pausar. Cerrar la ventana durante la partida puede contar como abandono. La tarjeta de memoria de la sesión en línea es independiente.

## Tekken Tag Tournament

- Juegan dos personas, una por cada equipo de dos luchadores. No pueden participar cuatro personas en el mismo combate.
- Unknown no se puede elegir en línea. Panda, Alex, Tetsujin, Tiger Jackson y Angel tienen su propia casilla, pero en el juego comparten puesto con Kuma, Roger, Mokujin, Eddy y Devil. Esas parejas no pueden formar equipo. Aún se prueban distintas combinaciones de orden, trajes y escenarios. Comprueba quién empieza y prueba un cambio de luchador. Si algo falla, anota las cuatro elecciones en orden y quién apareció.
- Sin conexión hemos jugado todos los modos del menú, y Arcade hasta el video final y los créditos. Funcionan el guardado, los desbloqueos, Theater y Tekken Bowl. No hemos visto el final de cada personaje ni la Gallery con imágenes propias.
- **Direct3D 11 puede ir más lento.** Es mejor una tarjeta gráfica con Vulkan o Direct3D 12. Con una tarjeta NVIDIA, los combates van ahora a 60 imágenes por segundo en nuestra prueba. Con la pequeña unidad gráfica AMD de un procesador fueron a unas 47. Deja **Ajustes → Motor de renderizado** en **Automático**: solo usa Direct3D 11 si no funciona nada más.
- Los requisitos mínimos de las [preguntas frecuentes](FAQ.md) se midieron en equipos simulados, no en PC antiguos reales. Si el juego va lento sin conexión, prueba **Ajustes → Resolución interna → Nativa** y después **Baja** o **Mínima**. Estas dos solo reducen el detalle de la imagen 3D; las barras de vida, los textos y los menús siguen nítidos. Ayudan poco si el lento es el procesador.
- **16:9 (vista más amplia)** muestra más escenario a ambos lados durante los combates. Los menús, los vídeos y las pantallas de carga siguen en 4:3 con barras negras. En algunos escenarios faltan trozos de suelo o de cielo en los bordes, porque el juego no dibuja lo que no cabe en una imagen 4:3. **16:9 (estirado)** estira la imagen 4:3.

## Si falla una partida

Antes de volver a jugar, usen **Jugar offline → Reportar un problema...** en ambas PC. Anoten los ID de compilación, procesadores, luchadores, escenario, asalto y si hubo un cambio de luchador o una revancha antes del fallo. Quiten los datos privados antes de compartir el informe. No adjunten la ISO, archivos del juego, volcados de memoria ni partidas guardadas. Consulta la [solución de problemas](TROUBLESHOOTING.md).
