# Tekken Tag Rollback

**0.1.0-beta.4 · Windows x64, Linux (nuevo)** · Proyecto de código abierto de TheWishin.

Juega en tu PC con una imagen ISO de tu propio disco original de PlayStation 2 de **Tekken Tag Tournament USA (SLUS-20001 v2.00)**.
El paquete no incluye el juego, la imagen del disco ni la BIOS.

En Linux o Steam Deck: empieza por [Linux y Steam Deck](LINUX.md).

1. Extrae todo el contenido de `TekkenTag-Rollback-v0.1.0-beta.4-Windows-x64.zip` en una carpeta nueva donde puedas guardar archivos. No necesitas otro launcher ni más herramientas: Python y el compilador están incluidos.
2. Abre **Start Tekken Tag Rollback.cmd**. En **Compilar → Examinar…**, elige tu ISO y pulsa **COMPILAR JUEGO**. Deja la ISO en su sitio.
3. Prueba **Jugar offline**. Para enfrentarte a un amigo, abre **Jugar online**. Entren al mismo lobby y usen **Jugadores online → Desafiar**. Ambos necesitan la misma versión. El lobby lo comprueba.

Esta beta requiere un lobby activo para jugar en línea. Las partidas usan rollback: el juego muestra tu botón al instante y corrige la imagen si tu rival hizo otra cosa. Tekken Tag necesita para esto una PC más potente que Tekken 5. Si una partida va mal, elige **Ajustes → Netcode online → Input delay**. Aún no se han confirmado resultados idénticos en todos los procesadores.

[Primera partida](QUICKSTART.md) · [Controles](CONTROLS.md) · [Juego en línea](ONLINE.md) · [Privacidad](PRIVACY.md)

[Solución de problemas](TROUBLESHOOTING.md) · [Preguntas frecuentes](FAQ.md) · [Problemas conocidos](KNOWN_ISSUES.md) · [Cambios](CHANGELOG.md)

## Licencias

Este proyecto usa los traductores de ps2-web-recomp, Tekken5NativeRecomp e IronGS Core. El programa para PC se distribuye bajo GNU GPL v3. El lanzador, el cliente del lobby y otros componentes conservan sus licencias. Consulta los avisos de terceros en la [página en inglés](../README.md). Estas licencias no cubren tu disco ni el código generado a partir de él. Mantén ambos en privado.

Tekken es una marca de Bandai Namco Entertainment. Este proyecto es independiente y no cuenta con el patrocinio ni el respaldo de Bandai Namco ni de Sony Interactive Entertainment.
