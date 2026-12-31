# Tekken 5 Rollback · Problemas conhecidos do beta 0.1.0-beta.4

Teste uma luta offline antes de [jogar online](ONLINE.md). Mantenha a ISO no lugar e, antes de trocar de versão, feche o jogo e faça uma cópia da pasta `save/`.

## Partidas online

- O rollback é novo. Com uma conexão ruim ou um PC lento, podem aparecer pequenos saltos, câmera lenta ou pausas curtas. Se uma partida rodar mal, escolha **Configurações → Netcode online → Input delay**. Os dois jogam então com input delay. Deixe **Input delay online** em **Automático**.
- Testes ainda precisam confirmar resultados idênticos em todos os processadores x64. Confiram a versão e o ID da compilação. Parem se as telas divergirem, se a partida perder a sincronia ou se os vencedores forem diferentes.
- É preciso um lobby ativo. Partidas ranqueadas, torneios e opções para espectadores dependem do servidor e do suporte no jogo. Pode faltar um retransmissor se a conexão direta falhar.
- O jogo passa pelos menus automaticamente. Espere o round começar. O carregamento pode levar até um minuto; deixe a janela aberta. Start e Select não pausam a luta. Fechar o jogo conta como abandono. O modo online usa um cartão de memória separado.

## Limitações do jogo

- Cada jogador escolhe um lutador online. Nem todos os trajes estão disponíveis. Kuma e Panda têm um traje cada. Se algo estiver errado, anote quais lutadores, trajes e cenário você escolheu e quais apareceram.
- Offline, jogamos todos os modos do menu: Story Battle, Arcade Battle, Time Attack, VS Battle, Team Battle, Survival, Practice, Customize, Options e o salvamento no cartão de memória. Todos funcionam. Não vimos o final de cada personagem, e de Devil Within vimos só a primeira fase.
- **Arcade History:** Tekken 1, 2 e 3 funcionam. Para sair, segure Start e pressione Select. Na primeira vez você volta ao título do jogo antigo; na segunda, ao Tekken 5. StarBlade não faz parte desta versão.
- Os requisitos mínimos do [FAQ](FAQ.md) foram medidos em configurações simuladas, não em PCs antigos de verdade. Se o jogo ficar lento offline, tente **Configurações → Resolução interna → Nativa** e depois **Baixa** ou **Mínima**. Essas duas só deixam a imagem 3D menos detalhada; barras de vida, textos e menus continuam nítidos. Elas ajudam pouco quando o processador é que está lento.
- **16:9 (visão mais ampla)** mostra mais do cenário dos dois lados durante as lutas. Menus, vídeos e telas de carregamento continuam em 4:3 com barras pretas. Em alguns cenários faltam pedaços do chão ou do céu nas bordas, porque o jogo não desenha o que não cabe em uma imagem 4:3. Onde o chão se quebra, ele pode parecer mais claro no meio do que nos lados. **16:9 (esticado)** estica a imagem 4:3. Deixe desligada a opção widescreen do próprio jogo (**Options** → **Display Settings**): ela mostra menos do cenário e não combina com esta visão.

## Se a partida der errado

Antes de jogar de novo, usem **Jogar offline → Relatar um problema...** nos dois PCs. Informem os IDs de compilação, os processadores, os lutadores, o cenário, o round e o que cada um viu por último.
Confiram o relatório antes de enviar. Não compartilhem a ISO, arquivos do jogo, cópias da memória ou jogos salvos.
Consulte [Solução de problemas](TROUBLESHOOTING.md).
