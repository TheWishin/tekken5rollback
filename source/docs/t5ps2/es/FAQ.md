# Tekken 5 Rollback · Preguntas frecuentes

### ¿Qué necesito?

Usa Windows x64, una carpeta donde puedas guardar archivos y una ISO de tu propio disco original de **Tekken 5 USA (SLUS-21059 v1.00)**. Extrae el ZIP para jugadores con todas sus herramientas. El paquete de código fuente es para desarrolladores.

**Mínimo:** un procesador de 2 núcleos y 4 hilos, y gráficos con Vulkan 1.2 o Direct3D 12 (nivel de características 12_0). El juego también arranca con una tarjeta que solo tenga Direct3D 11 (nivel 11_0). Deja **Resolución interna** en **Auto**: encuentra el tamaño que tu tarjeta puede dibujar.

**Recomendado:** 4 núcleos y 8 hilos, y una tarjeta gráfica dedicada para 1080p o más.

Estos valores se midieron en equipos simulados: partes de un Ryzen 9 7950X, no PC antiguos reales. Con 4 hilos, los combates sin conexión a resolución nativa fueron a 60 imágenes por segundo; con 2 hilos, a 60. La pequeña unidad gráfica de ese procesador también llegó a 60 a resolución nativa con 8 hilos, pero solo a 20 en 1080p. Por eso **Auto** elige allí una imagen más pequeña. Los procesadores antiguos son más lentos por núcleo: [prueba primero sin conexión](QUICKSTART.md).

### ¿Cómo verifico mi ISO?

Usa la edición estadounidense para PlayStation 2. Dark Resurrection es otro juego.
La imagen debe ocupar **4 483 547 136 bytes**. Para comprobarla sin modificarla, abre PowerShell en la carpeta de la ISO y sustituye `disc.iso` por el nombre de tu archivo.

También sirve una copia BIN/CUE: elige el archivo `.cue` o `.bin` y el launcher crea la ISO.

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath '.\disc.iso'
```

El valor de la columna Hash debe coincidir con `a4bf7db314137b8238578a544fe960221da3040f3f4fd4f493de4bb7ef24d7fc`. No importa si las letras están en mayúsculas o minúsculas. El nombre del archivo y el número de serie por sí solos no bastan.

### ¿Por qué debo compilar? ¿Puedo borrar la ISO después?

Las herramientas traducen parte del código de tu disco y lo compilan en `game/game.dll`. El juego sigue leyendo datos de la ISO. Consérvala en su lugar. Si la mueves, vuelve a seleccionarla en **Compilar** y repite la compilación si te lo pide el lanzador. Cada persona compila en su PC. No compartas la carpeta generada.

### ¿Hace falta una cuenta? ¿Puedo elegir a mi rival?

Puedes jugar sin conexión y sin cuenta. Si el servidor lo permite, los invitados pueden jugar partidas casuales. Las partidas clasificatorias requieren cuenta. En el mismo lobby, usa **Desafiar** para elegir a tu rival. **Quick Match** puede emparejarte con otra persona. Consulta [Juego en línea](ONLINE.md) y [Privacidad](PRIVACY.md).

### ¿Qué es el rollback?

El juego muestra tu botón al instante y corrige la imagen si tu rival hizo otra cosa. Las partidas en línea funcionan así, salvo que elijas **Ajustes → Netcode online → Input delay**. Entonces el juego espera las acciones de ambos jugadores. Si uno de los dos eligió input delay, los dos juegan con input delay. Incluso con el mismo ID de compilación, falta verificar que todas las CPU x64 den resultados idénticos. [Reporta cualquier diferencia](TROUBLESHOOTING.md) e indica en qué asalto apareció.

### ¿Cómo llegan las actualizaciones?

Pulsa **Buscar actualizaciones** en la parte superior del lanzador. Solo busca cuando lo pulsas. Descarga la actualización, la comprueba, la instala y vuelve a abrirse. Se conservan las partidas guardadas, los controles, los ajustes, la sesión y la ISO. A veces tendrás que pulsar **COMPILAR JUEGO** otra vez. Si una actualización falla, tu versión sigue funcionando: inténtalo más tarde. Si el lanzador no vuelve a abrirse, abre el programa de nuevo. Terminará la actualización o recuperará la versión anterior.

### ¿Funciona con RecompLauncher?

Sí. Usa el paquete independiente y selecciona la ISO durante la configuración. **Play** abre el lanzador del juego. Conserva la carpeta de instalación y la ISO. RecompLauncher puede gestionar las actualizaciones por separado.

### ¿Cómo hago una copia de seguridad?

Cierra el juego y el lanzador. Guarda una copia privada de `save/`, incluido `controls.ini` si existe. En la instalación independiente, guarda también `launcher/settings.json`, que puede contener rutas personales. Usa una carpeta distinta para cada juego y versión, y conserva la anterior hasta verificar la nueva. No copies la DLL compilada entre versiones. Consulta los [cambios](CHANGELOG.md).
