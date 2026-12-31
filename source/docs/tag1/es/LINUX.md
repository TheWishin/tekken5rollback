# Tekken Tag Rollback en Linux y Steam Deck

Esto es nuevo. Hasta ahora lo hemos probado en Ubuntu 24.04 con GE-Proton 11-20 y proton-cachyos 11.0: el launcher, la
compilación del juego, combates y una partida en línea contra un PC con Windows. Era una máquina virtual sin tarjeta
gráfica real. Aún no hemos probado tarjetas gráficas, sonido, mandos ni Steam Deck. Cuéntanos cómo te va, también si todo
funciona: **Reportar un problema** en el launcher reúne los registros por ti.

Necesitas Proton, que Steam instala gratis. GE-Proton y proton-cachyos también sirven. Si falta Proton, el script de
inicio lo dice y ofrece instalarlo.

1. Descarga el archivo que termina en `Linux-x64.tar.gz` y extráelo en una carpeta dentro de tu carpeta personal. El zip de
   Windows tiene el mismo contenido y también sirve.
2. Abre `play-on-linux.sh`: clic derecho y «Ejecutar como un programa», o escribe `bash play-on-linux.sh` en una terminal
   en esa carpeta. El primer inicio tarda un minuto.
3. En el launcher, elige tu propia imagen de disco y pulsa **COMPILAR JUEGO** una vez. Después pulsa **JUGAR OFFLINE**.

**Steam Deck y Steam:** en el modo escritorio, elige «Añadir un juego que no es de Steam» y selecciona `play-on-linux.sh`.
No le asignes una herramienta de compatibilidad: el script se encarga.

**Entrada en el menú:** `bash play-on-linux.sh --shortcut`

**No arranca o la imagen está mal:** prueba otro Proton. `bash play-on-linux.sh --list` muestra los que hay,
`bash play-on-linux.sh --use NOMBRE` usa ese a partir de ahora y `--use auto` vuelve atrás. `--reset` crea de nuevo la
carpeta de Proton. `--stop` cierra el programa si no responde. El registro es `logs/launcher/linux-start.log`.

En línea se usa el mismo programa que en Windows, así que puedes jugar con quienes usan Windows. Las actualizaciones llegan
por el launcher.
