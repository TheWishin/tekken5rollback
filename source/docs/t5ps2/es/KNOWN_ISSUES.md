# Tekken 5 Rollback · Problemas conocidos de 0.1.0-beta.1

Prueba un combate corto sin conexión antes de [jugar en línea](ONLINE.md). Conserva tu ISO. Cierra el juego y haz una copia de `save/` antes de cambiar de versión.

## Partidas en línea

- El rollback es nuevo. Con una mala conexión o una PC lenta puedes ver pequeños saltos, cámara lenta o pausas cortas. Si una partida va mal, elige **Ajustes → Netcode online → Input delay**. Entonces los dos juegan con input delay. Deja **Input delay online** en **Automático**.
- Falta comprobar que todas las CPU x64 den resultados idénticos. Comparen la versión y el ID de compilación antes de jugar. Si las pantallas muestran acciones o ganadores distintos, detengan la serie.
- Hace falta un lobby activo. Las partidas clasificatorias, los torneos y las opciones de espectador dependen del servidor. Si falla la conexión directa, puede que no haya un servidor de retransmisión disponible.
- El juego prepara el combate automáticamente. Espera a que empiece el asalto. La carga puede tardar hasta un minuto; deja la ventana abierta. Start y Select no sirven para pausar. Cerrar la ventana durante la partida puede contar como abandono. La tarjeta de memoria de la sesión en línea es independiente.

## Tekken 5

- Cada jugador controla a un luchador en línea. Faltan opciones de vestuario. Kuma y Panda solo tienen un traje cada uno en el selector. Si aparece un luchador, traje o escenario inesperado, anota qué elegiste y qué apareció.
- Las pruebas breves sin conexión llegaron a combates en Story Battle, Arcade Battle, Time Attack, VS Battle, Survival y Practice. Quedan por verificar partidas completas, finales y juegos adicionales. Llegar a los menús de Devil Within o Arcade History no confirma que funcionen los juegos que contienen.
- No hay requisitos mínimos verificados para jugar con fluidez. Si el juego va lento sin conexión, prueba **Ajustes → Resolución interna → Nativa**.
- **16:9** estira la imagen 4:3. Esta beta aún no tiene una vista panorámica real.

## Si falla una partida

Antes de volver a jugar, usen **Jugar offline → Reportar un problema...** en ambas PC. Anoten los ID de compilación, procesadores, luchadores, escenario, asalto y lo último que vieron ambos. Quiten los datos privados antes de compartir el informe. No adjunten la ISO, archivos del juego, volcados de memoria ni partidas guardadas. Consulta la [solución de problemas](TROUBLESHOOTING.md).
