# Tekken 5 Rollback · Historial de cambios

## 0.1.0-beta.5

Microsoft Defender ya no toma los programas de compilación por un troyano, y las partidas en línea son más fluidas.

- **Falsa alarma de virus:** Microsoft Defender tomó pequeños programas del paquete por un troyano, solo por suposición (`Wacatac…!ml`): `eerecomp.exe` y `vurecomp.exe`, que traducen el juego en tu PC. Eran inofensivos, pero no mostraban a Windows ni nombre ni versión. Ahora cada programa nuestro dice qué es y qué hace, y revisamos cada uno por separado antes de publicar.
- **Partidas en línea más fluidas:** después de una corrección, el juego ya no dibuja una imagen entera de más. En nuestra partida de prueba con 100 ms de ping llegaron tarde alrededor de una quinta parte menos de imágenes.
- **Los dos jugadores necesitáis 0.1.0-beta.5** para una partida en línea. Después de actualizar, compila el juego una vez más: **COMPILAR JUEGO**. Las partidas guardadas y los ajustes se conservan.

## 0.1.0-beta.4

Tekken, Tekken 2 y Tekken 3 se pueden jugar en línea, llega Jinpachi y los PC lentos tienen menos trabajo.

- **Tekken, Tekken 2 y Tekken 3 en línea:** los juegos antiguos de Arcade History funcionan ahora entre dos PC, con rollback. Para un desafío o una sala, los dos eligen el mismo juego en la lista de escenarios, por ejemplo **Tekken 3 (Arcade History)**. En el juego se entra con START y cada uno elige allí su luchador. Para salir, los dos mantienen START y pulsan SELECT. No cuenta como victoria ni como derrota. Si solo lo eligió uno, la partida es normal. A través de un servidor de retransmisión, la sesión termina a los 20 minutos.
- **Jinpachi Mishima** se puede jugar. En Practice y VS Battle está en la imagen de Heihachi: Círculo elige al anciano y Triángulo al demonio. En línea aparece en la lista del launcher para partidas casuales. En las clasificatorias no se permite.
- **Eddy Gordo** está en la imagen de Christie: Triángulo o Círculo.
- **Más trajes en línea:** Jin, Law, Anna, Xiaoyu, Yoshimitsu, Lee, Asuka, Raven, Bruce y Ganryu tienen ahora sus trajes adicionales también en la lista del launcher.
- **Arcade History:** han desaparecido las líneas finas en las imágenes y los textos de Tekken, Tekken 2 y Tekken 3 a resoluciones altas.
- **Menos trabajo para los PC lentos:** mientras los juegos antiguos esperan la siguiente imagen, ya no ocupan el procesador. Tekken y Tekken 2 necesitan más o menos un tercio del tiempo de antes; Tekken 3, un 60 por ciento.
- **Tarjetas gráficas lentas y antiguas:** con **Resolución interna → Auto**, el juego prueba ahora tu tarjeta durante medio segundo antes de empezar y elige la imagen más grande que puede dibujar 60 veces por segundo. En las tarjetas AMD, **Motor de renderizado → Auto** usa Direct3D 11, que allí es mucho más rápido. En nuestra prueba, un combate en la pequeña unidad gráfica de un procesador Ryzen pasó de 14 a 60 imágenes por segundo, con una imagen más pequeña. Además, un combate envía a la tarjeta más o menos una quinta parte de las órdenes de dibujo de antes.
- **Linux:** `play-on-linux.sh` se puede seguir iniciando después de una actualización del launcher.
- **Los dos jugadores necesitáis 0.1.0-beta.4** para una partida en línea. Después de actualizar, compila el juego una vez más: **COMPILAR JUEGO**. Las partidas guardadas y los ajustes se conservan.

## 0.1.0-beta.3

Los combates muestran más, los PC lentos reciben más ayuda y se han corregido varios fallos.

- También sirve una copia BIN/CUE: elige el archivo `.cue` o `.bin` y el launcher crea la ISO.
- **Linux y Steam Deck (nuevo):** el paquete ahora también arranca en Linux con `play-on-linux.sh`. En línea puedes jugar con quienes usan Windows. Lo hemos probado en un Ubuntu sin tarjeta gráfica real; cuéntanos cómo te va: [Linux y Steam Deck](LINUX.md).
- **Los dos jugadores necesitáis 0.1.0-beta.3** para una partida en línea. Después de actualizar, compila el juego una vez más: **COMPILAR JUEGO**. Las partidas guardadas y los ajustes se conservan.
- **16:9 (vista más amplia)** muestra ahora más escenario a ambos lados durante el combate. En 0.1.0-beta.1, 16:9 solo estiraba la imagen; esa opción sigue ahí como **16:9 (estirado)**. Con **F9** cambias entre 4:3 y 16:9 dentro del juego. 4:3 sigue siendo el valor inicial.
- Para PC lentos, **Ajustes → Resolución interna** tiene dos opciones nuevas: **Baja** y **Mínima**. Las preguntas frecuentes indican un PC mínimo y uno recomendado.
- **Arcade History:** Tekken 3 funciona a velocidad completa. Antes solo llegaba a unas pocas imágenes por segundo.
- Ahora el lanzador se abre con **Start Tekken 5 Rollback.cmd**, un archivo de texto corto que cualquiera puede leer. El programa de inicio `Tekken 5 Rollback.exe` ya no existe. El antivirus de Microsoft lo señalaba por error como amenaza y podía bloquearlo.
- **Tarjetas gráficas AMD:** el fallo del primer combate ya está corregido en el propio juego.
- El juego avisa ahora cuando ya está abierto y cuando se ha apartado un archivo dañado de la tarjeta de memoria.
- **Si tienes 0.1.0-beta.1:** su botón de actualización no puede instalar esta versión y dice que está dañada o que no es auténtica, solo porque espera el programa de inicio eliminado. Descarga el ZIP una vez y extráelo en una carpeta nueva. Para conservar tus partidas y ajustes, copia en ella la carpeta `save` y el archivo `launcher\settings.json` de la carpeta anterior. Después compila el juego de nuevo. En OpenRecomp-FGC y RecompLauncher la actualización funciona como siempre.
- **Launcher:** en algunos PC se cerraba solo al abrir la página en línea con un mando conectado. Fallaba una parte antigua de Windows que el launcher ya no usa.

## 0.1.0-beta.2

Una actualización pequeña. El juego en sí no ha cambiado.

- **Tarjetas gráficas AMD:** el juego podía cerrarse en el primer combate por un fallo del controlador de AMD para Windows. Ahora el lanzador lo evita.
- Quienes tengan 0.1.0-beta.1 y 0.1.0-beta.2 pueden seguir enfrentándose en línea.

## 0.1.0-beta.1

Primera beta pública para Windows x64.

- Compila el juego en tu PC a partir de una imagen ISO de tu propio disco original de **Tekken 5 USA (SLUS-21059 v1.00)**. Conserva la imagen para jugar.
- Juega sin conexión con teclado o control, ajusta los gráficos y el sonido y usa una tarjeta de memoria local.
- Prueba combates individuales en el lobby. Ambas PC comparan sus compilaciones y verifican la sincronización. Las partidas usan rollback: el juego muestra tu botón al instante y corrige la imagen si tu rival hizo otra cosa. En los ajustes puedes elegir input delay.
- Si falla una compilación o una partida, puedes guardar un informe desde el lanzador.

Antes de empezar, revisa la [guía de inicio](QUICKSTART.md) y los [problemas conocidos](KNOWN_ISSUES.md).
