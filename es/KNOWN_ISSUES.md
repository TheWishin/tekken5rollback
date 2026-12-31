# Tekken 5 Rollback · Problemas conocidos de 0.1.0-beta.4

Prueba un combate corto sin conexión antes de [jugar en línea](ONLINE.md). Conserva tu ISO. Cierra el juego y haz una copia de `save/` antes de cambiar de versión.

## Partidas en línea

- El rollback es nuevo. Con una mala conexión o una PC lenta puedes ver pequeños saltos, cámara lenta o pausas cortas. Si una partida va mal, elige **Ajustes → Netcode online → Input delay**. Entonces los dos juegan con input delay. Deja **Input delay online** en **Automático**.
- Falta comprobar que todas las CPU x64 den resultados idénticos. Comparen la versión y el ID de compilación antes de jugar. Si las pantallas muestran acciones o ganadores distintos, detengan la serie.
- Hace falta un lobby activo. Las partidas clasificatorias, los torneos y las opciones de espectador dependen del servidor. Si falla la conexión directa, puede que no haya un servidor de retransmisión disponible.
- El juego prepara el combate automáticamente. Espera a que empiece el asalto. La carga puede tardar hasta un minuto; deja la ventana abierta. Start y Select no sirven para pausar. Cerrar la ventana durante la partida puede contar como abandono. La tarjeta de memoria de la sesión en línea es independiente.

## Tekken 5

- Cada jugador controla a un luchador en línea. Faltan opciones de vestuario. Kuma y Panda solo tienen un traje cada uno en el selector. Si aparece un luchador, traje o escenario inesperado, anota qué elegiste y qué apareció.
- Sin conexión hemos jugado todos los modos del menú: Story Battle, Arcade Battle, Time Attack, VS Battle, Team Battle, Survival, Practice, Customize, Options y el guardado en la tarjeta de memoria. Todos funcionan. No hemos visto el final de cada personaje, y de Devil Within solo el primer nivel.
- **Arcade History:** Tekken 1, 2 y 3 funcionan. Para salir, mantén Start y pulsa Select. La primera vez vuelves al título del juego antiguo; la segunda, a Tekken 5. StarBlade no está incluido en esta versión.
- Los requisitos mínimos de las [preguntas frecuentes](FAQ.md) se midieron en equipos simulados, no en PC antiguos reales. Si el juego va lento sin conexión, prueba **Ajustes → Resolución interna → Nativa** y después **Baja** o **Mínima**. Estas dos solo reducen el detalle de la imagen 3D; las barras de vida, los textos y los menús siguen nítidos. Ayudan poco si el lento es el procesador.
- **16:9 (vista más amplia)** muestra más escenario a ambos lados durante los combates. Los menús, los vídeos y las pantallas de carga siguen en 4:3 con barras negras. En algunos escenarios faltan trozos de suelo o de cielo en los bordes, porque el juego no dibuja lo que no cabe en una imagen 4:3. Donde se rompe el suelo, puede verse más claro en el centro que a los lados. **16:9 (estirado)** estira la imagen 4:3. Deja desactivada la opción panorámica del propio juego (**Options** → **Display Settings**): muestra menos escenario y no encaja con esta vista.

## Si falla una partida

Antes de volver a jugar, usen **Jugar offline → Reportar un problema...** en ambas PC. Anoten los ID de compilación, procesadores, luchadores, escenario, asalto y lo último que vieron ambos. Quiten los datos privados antes de compartir el informe. No adjunten la ISO, archivos del juego, volcados de memoria ni partidas guardadas. Consulta la [solución de problemas](TROUBLESHOOTING.md).
