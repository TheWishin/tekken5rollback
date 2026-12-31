# Tekken Tag Rollback · Tu primera partida

**0.1.0-beta.3 · Windows x64** · [Solución de problemas](TROUBLESHOOTING.md)

Cada jugador debe seguir estos pasos en su propia PC. Necesitas una imagen sin comprimir
en formato `.iso` de tu propio disco original de **Tekken Tag Tournament USA (SLUS-20001 v2.00)**.
La imagen debe contener los datos del CD en sectores de 2048 bytes. Cambiarle la extensión a una pista sin procesar no la convierte en una ISO.

También sirve una copia BIN/CUE: elige el archivo `.cue` o `.bin` y el launcher crea la ISO.

## 1. Abre el lanzador

1. En el Explorador de archivos, haz clic derecho en `TekkenTag-Rollback-v0.1.0-beta.3-Windows-x64.zip`
   y elige **Extraer todo**. Usa una carpeta nueva y vacía donde puedas guardar archivos.
2. Abre la carpeta extraída y haz doble clic en **Start Tekken Tag Rollback.cmd**. Puede que Windows pregunte antes, porque el archivo viene de internet: elige **Ejecutar** o **Más información → Ejecutar de todas formas**. Mantén juntos todos los archivos.
   El paquete incluye Python y el compilador.
3. Si el lanzador aparece en inglés, elige español en **Settings → Language**. Cierra el lanzador y vuelve a abrirlo.

## 2. Prepara el juego

1. En **Compilar**, pulsa **Examinar…**, elige tu ISO y comprueba que aparezca el disco correcto.
2. Deja al menos 1 GiB libre en la unidad donde extrajiste el paquete, más espacio para partidas guardadas y registros.
   Pulsa **COMPILAR JUEGO**. Tu PC verificará toda la imagen y preparará el juego. La primera vez puede tardar.
3. Espera a que aparezca «Compilación terminada. Ya puedes jugar.». Si se interrumpe el proceso,
   vuelve a pulsar **COMPILAR JUEGO**. Deja la ISO en su sitio. El juego la necesita mientras juegas.

## 3. Prueba los controles sin conexión

En **Jugar offline → Configurar controles…**, elige **Un jugador** y configura al jugador 1 (P1).
Pulsa **Guardar** y luego **JUGAR OFFLINE**. Con el teclado predeterminado, usa Enter para Start,
W, A, S y D para moverte, y Z, V, X y C para atacar. Prueba también el cambio de luchador.
Cierra la ventana del juego y deja abierto el lanzador. [Guía de controles](CONTROLS.md).

## 4. Juega con otra persona

1. Usen la misma versión en los dos PC. El lobby solo empareja versiones iguales y avisa si alguien tiene que actualizar.
2. Antes de conectarte, consulta la [guía de privacidad](PRIVACY.md).
   En **Jugar online → Servidor**, elijan el mismo servidor de confianza. Si la lista está vacía,
   usen los datos del servidor de la beta cuando estén disponibles. Sin un servidor activo aún pueden jugar offline.
3. Usen apodos distintos en **Nombre**. Para una partida casual, elige **Invitado → Jugar como invitado**
   si el servidor lo permite. Para jugar con una cuenta, elige **Crear cuenta** o **Iniciar sesión**.
4. En **Equipo**, elige dos luchadores distintos o deja ambos en **Aleatorio**. Tú controlas a los dos.
   Uno de los dos selecciona al otro en **Jugadores online** y pulsa **Desafiar**. El otro pulsa **Aceptar**.
   Si aparece otra confirmación, ambos deben aceptarla a tiempo. Para buscar a cualquier rival, usa **Quick Match**.
5. El juego se abrirá solo. Deja el lanzador abierto y usa los controles de P1 aunque te toque el lado derecho.
   Al terminar, comparen el ganador y los asaltos ganados en ambas pantallas. Si no coinciden,
   detengan la serie y [reporten el problema](TROUBLESHOOTING.md).

Más información sobre [conexión y firewall](ONLINE.md) y [problemas conocidos](KNOWN_ISSUES.md).
