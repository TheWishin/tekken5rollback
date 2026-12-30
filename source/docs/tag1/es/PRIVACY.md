# Tekken Tag Rollback · Privacidad

Incluso al jugar como invitado quedan registros. Elige un apodo que puedas mostrar en público. Esta guía describe la configuración predeterminada de la beta. El operador del lobby controla sus ajustes, registros y copias de seguridad.

## Quién ve tus datos

- Otros jugadores pueden ver tu apodo, si estás conectado y datos públicos como el rango, los luchadores y los resultados recientes. Los demás participantes reciben el chat del lobby. Las inscripciones, los cruces y los resultados de torneos también pueden ser públicos.
- El lobby recibe tu dirección de red, juego, compilación, apodo, datos de acceso, solicitudes de partida y resultados. Usa pruebas de conexión y tiempos de respuesta. El cliente puede enviar direcciones y puertos locales para conectar a dos jugadores en la misma red.
- Tu rival puede conocer tu IP pública y tu puerto al intentar conectarse, aunque después se use un servidor de retransmisión. Si comparten IP pública, también pueden intercambiar direcciones locales. El servidor de retransmisión ve el tráfico que reenvía y no garantiza el anonimato.
- Tu PC ejecuta el juego e intercambia acciones y valores de verificación. Jugar en línea no requiere subir la ISO, los archivos generados ni las partidas guardadas sin conexión.

Usa una contraseña exclusiva y un lobby de confianza con certificado TLS verificado. Si el certificado cambia sin previo aviso, detente. Puede haber conexiones sin cifrar, incluso en una red local. TLS en el lobby no cifra de extremo a extremo los mensajes privados ni los paquetes del juego. El servidor puede leer el chat y recibe tu contraseña al iniciar sesión.

## Qué puede guardar el lobby

| Registro | Contenido |
|---|---|
| Cuenta | Apodo, identificador, fechas de creación y última conexión, hash de contraseña con sal mediante scrypt, fecha de cambio, hashes de claves de sesión y códigos de recuperación, uso y caducidad. |
| Perfil y contactos | Puntuación, rango, victorias, derrotas, empates, insignias, amigos, solicitudes, bloqueos y silenciamientos. |
| Partidas y series, incluso como invitado | Apodos e identificadores disponibles, fechas, compilación, modo, luchadores, escenario, marcador, ganador, ruta de conexión, ping, retrasos, informes, cambios de puntuación, desconexiones y disputas. Los informes pueden incluir fotogramas, valores de verificación y rendimiento. |
| Torneos | Organizadores, participantes, reglas, cruces, avance y resultados. |
| Seguridad y moderación | Hora de acceso, apodo, compilación, IP, conexiones, límites de actividad, recuentos del filtro, silenciamientos y expulsiones por dirección o red con sus motivos. |

Si se comparte el inicio de sesión, el servicio de identidad de T5DR Online también puede guardar datos de acceso, recuperación y sanciones de la cuenta. Cambiar la contraseña puede afectar a otros juegos. Los rangos, el historial, las amistades, los bloqueos y las preferencias de chat pertenecen a este lobby.

El lobby filtra y reenvía el chat. La base de datos normal no conserva una transcripción. Quien recibe mensajes privados puede denunciar hasta cinco líneas por vez. El servidor guarda las líneas elegidas, los apodos, la cuenta de quien denuncia si está disponible, la hora y el motivo para moderación. Cualquier participante puede guardar lo que vea.

## Opciones en tu PC

`online.json` guarda preferencias como servidor, apodo y luchadores. **Recordarme** añade una clave de sesión que otra persona podría usar para entrar. Mantén el archivo en privado. En una PC compartida deja la opción desmarcada. Para eliminar un acceso guardado, elige **Cerrar sesión** y acepta olvidarlo en esa PC. Cerrar el lanzador puede conservarlo. Cerrar sesión no borra la cuenta ni las partidas registradas.

Con **Reportar un problema...** eliges los registros. **Guardar informe** crea un ZIP local para revisarlo. **Enviar al desarrollador**, cuando esté disponible, sube al servidor de informes el ZIP, tu nota, contacto opcional, idioma, versiones de Windows, lanzador y juego, ID de compilación y registros seleccionados de compilación, juego y red. Aunque la herramienta intenta ocultar datos sensibles, revisa el contenido. Excluye contraseñas, códigos, claves de sesión, rutas personales y conversaciones privadas. El servidor también guarda hora, lista de archivos, tamaño y valor de verificación. El operador puede reenviar el informe a Discord, incluido el ZIP si cabe.

Dos conexiones se abren sin otro clic. Con **Recordarme**, al abrir **Jugar online** se inicia tu sesión en el lobby. Al abrir **Reportar un problema...** se pregunta al servidor de reportes si los acepta. El reporte solo se envía cuando pulsas **Enviar al desarrollador**.

Al pulsar **Buscar actualizaciones**, GitHub recibe datos de conexión como tu IP. Si se activa la integración con Discord, puede compartir la actividad del lobby o de la partida con la aplicación de Discord en tu PC.

## Cuánto tiempo se conservan los datos

Por defecto, el acceso guardado caduca tras 30 días de inactividad y las solicitudes de amistad sin respuesta tras 14 días. Moderación puede conservar hasta 1000 denuncias de mensajes privados durante 30 días. La limpieza de informes de problemas usa límites de 120 días y 2 GiB en total. Elimina primero los más antiguos y se ejecuta periódicamente o al recibir informes. Estos ajustes pueden cambiar.

No existe un plazo único de borrado automático para cuentas, historial, torneos, registros del servidor, copias de seguridad o datos reenviados. Pregunta al operador del lobby por sus plazos o solicita acceso, corrección o eliminación. Da solo los datos necesarios para localizar el registro, como la hora de la partida o el ID del informe.
