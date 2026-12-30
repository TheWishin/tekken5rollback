# Tekken Tag Rollback · Problemas conhecidos do beta 0.1.0-beta.2

Teste uma luta offline antes de [jogar online](ONLINE.md). Mantenha a ISO no lugar e, antes de trocar de versão, feche o jogo e faça uma cópia da pasta `save/`.

## Partidas online

- O rollback é novo. Com uma conexão ruim ou um PC lento, podem aparecer pequenos saltos, câmera lenta ou pausas curtas. Tekken Tag precisa de um PC mais forte para isso do que Tekken 5. Se uma partida rodar mal, escolha **Configurações → Netcode online → Input delay**. Os dois jogam então com input delay. Deixe **Input delay online** em **Automático**.
- Testes ainda precisam confirmar resultados idênticos em todos os processadores x64. Confiram a versão e o ID da compilação. Parem se as telas divergirem, se a partida perder a sincronia ou se os vencedores forem diferentes.
- É preciso um lobby ativo. Partidas ranqueadas, torneios e opções para espectadores dependem do servidor e do suporte no jogo. Pode faltar um retransmissor se a conexão direta falhar.
- O jogo passa pelos menus automaticamente. Espere o round começar. O carregamento pode levar até um minuto; deixe a janela aberta. Start e Select não pausam a luta. Fechar o jogo conta como abandono. O modo online usa um cartão de memória separado.

## Limitações do jogo

- Cada jogador controla uma dupla. Quatro pessoas não podem entrar na mesma luta.
- Unknown não pode ser escolhido online. Panda, Alex, Tetsujin, Tiger Jackson e Angel têm um quadro próprio, mas no jogo dividem a vaga com Kuma, Roger, Mokujin, Eddy e Devil. Esses dois não podem formar uma dupla. Teste a ordem da dupla, os trajes, o cenário e a troca de lutador. Se algo estiver errado, anote os quatro personagens na ordem escolhida e o que apareceu.
- Ainda faltam testes de campanhas offline completas, conteúdo desbloqueável e vídeos.
- **Só com Direct3D 11 fica lento demais.** Você precisa de uma placa de vídeo com Vulkan ou Direct3D 12. Com Direct3D 11, cada imagem levou de 42 a 72 milissegundos no nosso teste, lento demais para uma luta. Deixe **Configurações → Renderizador** em **Automático**: ele só usa Direct3D 11 quando nada mais funciona.
- Ainda não há uma configuração mínima de PC confirmada. Se o jogo ficar lento offline, tente **Configurações → Resolução interna → Nativa**.
- **16:9** estica a imagem 4:3. Esta beta ainda não tem uma visão widescreen de verdade.

## Se a partida der errado

Antes de jogar de novo, usem **Jogar offline → Relatar um problema...** nos dois PCs. Informem os IDs de compilação, os processadores, as duplas, o cenário, o round e se houve troca de lutador ou revanche.
Confiram o relatório antes de enviar. Não compartilhem a ISO, arquivos do jogo, cópias da memória ou jogos salvos.
Consulte [Solução de problemas](TROUBLESHOOTING.md).
