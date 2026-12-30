# Tekken Tag Rollback · Historial de cambios

## 0.1.0-beta.2

Una actualización pequeña. El juego en sí no ha cambiado.

- Ahora el lanzador se abre con **Start Tekken Tag Rollback.cmd**, un archivo de texto corto que cualquiera puede leer. El programa de inicio `Tekken Tag Rollback.exe` ya no existe. El antivirus de Microsoft lo señalaba por error como amenaza y podía bloquearlo.
- **Tarjetas gráficas AMD:** el juego podía cerrarse en el primer combate por un fallo del controlador de AMD para Windows. Ahora el lanzador lo evita.
- Quienes tengan 0.1.0-beta.1 y 0.1.0-beta.2 pueden seguir enfrentándose en línea.
- **Si tienes 0.1.0-beta.1:** su botón de actualización no puede instalar esta versión y dice que está dañada o que no es auténtica, solo porque espera el programa de inicio eliminado. Descarga el ZIP una vez y extráelo en una carpeta nueva. Para conservar tus partidas y ajustes, copia en ella la carpeta `save` y el archivo `launcher\settings.json` de la carpeta anterior. Después compila el juego de nuevo. En OpenRecomp-FGC y RecompLauncher la actualización funciona como siempre.

## 0.1.0-beta.1

Primera beta pública para Windows x64.

- Compila el juego en tu PC a partir de una imagen ISO de tu propio disco original de **Tekken Tag Tournament USA (SLUS-20001 v2.00)**. Conserva la imagen para jugar.
- Juega sin conexión con teclado o control, ajusta los gráficos y el sonido y usa una tarjeta de memoria local.
- Prueba combates por equipos en el lobby. Cada jugador controla a dos luchadores. Ambas PC comparan sus compilaciones y verifican la sincronización. Las partidas usan rollback: el juego muestra tu botón al instante y corrige la imagen si tu rival hizo otra cosa. En los ajustes puedes elegir input delay.
- Si falla una compilación o una partida, puedes guardar un informe desde el lanzador.

Antes de empezar, revisa la [guía de inicio](QUICKSTART.md) y los [problemas conocidos](KNOWN_ISSUES.md).
