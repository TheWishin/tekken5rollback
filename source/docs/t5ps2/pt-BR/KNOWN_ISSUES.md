# Tekken 5 Rollback · Problemas conhecidos do beta 0.1.0-beta.2

Teste uma luta offline antes de [jogar online](ONLINE.md). Mantenha a ISO no lugar e, antes de trocar de versão, feche o jogo e faça uma cópia da pasta `save/`.

## Partidas online

- O rollback é novo. Com uma conexão ruim ou um PC lento, podem aparecer pequenos saltos, câmera lenta ou pausas curtas. Se uma partida rodar mal, escolha **Configurações → Netcode online → Input delay**. Os dois jogam então com input delay. Deixe **Input delay online** em **Automático**.
- Testes ainda precisam confirmar resultados idênticos em todos os processadores x64. Confiram a versão e o ID da compilação. Parem se as telas divergirem, se a partida perder a sincronia ou se os vencedores forem diferentes.
- É preciso um lobby ativo. Partidas ranqueadas, torneios e opções para espectadores dependem do servidor e do suporte no jogo. Pode faltar um retransmissor se a conexão direta falhar.
- O jogo passa pelos menus automaticamente. Espere o round começar. O carregamento pode levar até um minuto; deixe a janela aberta. Start e Select não pausam a luta. Fechar o jogo conta como abandono. O modo online usa um cartão de memória separado.

## Limitações do jogo

- Cada jogador escolhe um lutador online. Nem todos os trajes estão disponíveis. Kuma e Panda têm um traje cada. Se algo estiver errado, anote quais lutadores, trajes e cenário você escolheu e quais apareceram.
- Testes curtos chegaram a lutas em Story Battle, Arcade Battle, Time Attack, VS Battle, Survival e Practice. Ainda faltam testes de campanhas completas, finais e jogos extras. Abrir os menus de Devil Within ou Arcade History não confirma que os jogos funcionam.
- Ainda não há uma configuração mínima de PC confirmada. Se o jogo ficar lento offline, tente **Configurações → Resolução interna → Nativa**.
- **16:9** estica a imagem 4:3. Esta beta ainda não tem uma visão widescreen de verdade.

## Se a partida der errado

Antes de jogar de novo, usem **Jogar offline → Relatar um problema...** nos dois PCs. Informem os IDs de compilação, os processadores, os lutadores, o cenário, o round e o que cada um viu por último.
Confiram o relatório antes de enviar. Não compartilhem a ISO, arquivos do jogo, cópias da memória ou jogos salvos.
Consulte [Solução de problemas](TROUBLESHOOTING.md).
