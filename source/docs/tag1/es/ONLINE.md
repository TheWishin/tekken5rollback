# Tekken Tag Rollback · Juego en línea

Cada persona debe [compilar el juego en su PC](QUICKSTART.md). Comprueben que usan la misma versión y el mismo ID de compilación. Prueben **Jugar offline**, cierren las ventanas del juego y dejen abiertos los lanzadores.

## Jugar con un amigo

1. Abran **Jugar online**. En **Servidor** ya está elegido el lobby público de la beta, **Tekken Tag Rollback**. Si no responde, inténtenlo más tarde. Sin conexión se puede jugar siempre.
2. Escriban apodos distintos en **Nombre**. Para una partida casual, elige **Invitado → Jugar como invitado** si está permitido. Para registrarte, pulsa **Crear cuenta**, escribe dos veces la contraseña y guarda los códigos de recuperación en privado. Si ya tienes cuenta, pulsa **Iniciar sesión**. Consulta [Privacidad](PRIVACY.md) antes de recordar tus datos.
3. En **Equipo**, elige dos luchadores distintos o deja ambos en **Aleatorio**. Una persona controla a todo el equipo. Para la primera partida, deja **Ajustes → Input delay online → Automático**.
4. Uno selecciona al otro en **Jugadores online** y pulsa **Desafiar**. El otro pulsa **Aceptar**. Si se pide otra confirmación, acepten antes de que se acabe el tiempo. No necesitan agregarse como amigos.
5. Esperen a que empiece el juego y mantengan abierto el lanzador. La carga puede tardar hasta un minuto; no cierren la ventana. Al terminar, comparen el ganador y los asaltos ganados. Si aparece **Rematch**, ambos pueden elegirlo antes de que se acabe el tiempo. La ventana del juego se abre sola otra vez. Cerrar la ventana a mitad del combate puede contar como abandono.

**Quick Match** busca cualquier rival. Ambos deben aceptar a tiempo. **Partida Ranked** requiere una cuenta y un servidor que admita partidas clasificatorias. Es posible que deban mantener los mismos luchadores durante toda la serie. Un resultado disputado o sin verificar puede anularse. Con las reglas predeterminadas, una respuesta manual por sí sola no demuestra el resultado.

## Durante el combate

Cada PC ejecuta su propia copia. El lobby empareja compilaciones compatibles e indica qué combate iniciar. Ambas PC comprueban el estado inicial, intercambian las acciones de los jugadores y comparan valores de verificación del estado del juego. La sesión usa otra tarjeta de memoria. No envíes tu ISO ni tus partidas guardadas a tu rival.

Las partidas usan **rollback**: el juego muestra tu botón al instante y corrige la imagen si tu rival hizo otra cosa. Queda un retraso de 1 o 2 frames para que hagan falta menos correcciones; en una PC más lenta el juego usa hasta 4. La página de la partida muestra el netcode y el retraso que el juego usa de verdad. Tekken Tag necesita para esto una PC más potente que Tekken 5.

En **Ajustes → Netcode online** puedes elegir **Input delay**. Entonces el juego espera las acciones de ambos: tus botones actúan más tarde y una acción que llega tarde puede detener el combate un momento. A cambio, exige menos a la PC. Si uno de los dos eligió input delay, los dos juegan con input delay. El cambio vale desde la próxima partida.

Todavía no se ha confirmado la sincronización en todas las CPU. Si las partidas dejan de coincidir, el combate puede terminar por desincronización.

## Red y firewall

Estos son los puertos de destino predeterminados del lobby. El operador puede cambiarlos.

| Protocolo | Puerto | Uso |
|---|---|---|
| TCP | 7811 | Inicio de sesión, chat, búsqueda de rival y resultados |
| UDP | 7811 | Pruebas de conexión, ping y retransmisión del lobby |
| UDP | 7812 | Segunda prueba para comprobar cómo asigna puertos el router |

- Permite que el lanzador, el Python incluido y `ps2play.exe` se comuniquen en tu red de confianza. Mantén el firewall activo. Poder entrar al lobby no garantiza que funcione UDP.
- Las PC intentan conectarse directamente por UDP mediante puertos elegidos automáticamente. La red debe permitir enviar datos al puerto del rival y recibir respuestas. Para jugar normalmente deja el reenvío de puertos como está. No pongas la PC en la zona desmilitarizada del router.
- Si falla el intento directo, un servidor con capacidad disponible puede retransmitir los paquetes. Un servidor regional puede usar otro destino y puerto. La retransmisión sigue necesitando UDP, puede añadir retraso y no garantiza la conexión. Durante el intento directo ambos jugadores pueden conocer los datos de red del otro.
- Si el juego se detiene, prueba con cable Ethernet, pausa las transferencias grandes o prueba otra red de confianza. En una red administrada, consulta si se permite UDP. Si falla el certificado del lobby, verifica el servidor con su operador antes de introducir tu contraseña.

Si falla la partida, comparen juego, versión, servidor e ID de compilación. Anoten la hora, el tipo de conexión y el mensaje exacto en cada PC. Consulta [Solución de problemas](TROUBLESHOOTING.md) antes de compartir registros.
