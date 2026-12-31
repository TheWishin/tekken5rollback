# Tekken Tag Rollback · Problemas conhecidos do beta 0.1.0-beta.3

Teste uma luta offline antes de [jogar online](ONLINE.md). Mantenha a ISO no lugar e, antes de trocar de versão, feche o jogo e faça uma cópia da pasta `save/`.

## Partidas online

- O rollback é novo. Com uma conexão ruim ou um PC lento, podem aparecer pequenos saltos, câmera lenta ou pausas curtas. Tekken Tag precisa de um PC mais forte para isso do que Tekken 5. Se uma partida rodar mal, escolha **Configurações → Netcode online → Input delay**. Os dois jogam então com input delay. Deixe **Input delay online** em **Automático**.
- Testes ainda precisam confirmar resultados idênticos em todos os processadores x64. Confiram a versão e o ID da compilação. Parem se as telas divergirem, se a partida perder a sincronia ou se os vencedores forem diferentes.
- É preciso um lobby ativo. Partidas ranqueadas, torneios e opções para espectadores dependem do servidor e do suporte no jogo. Pode faltar um retransmissor se a conexão direta falhar.
- O jogo passa pelos menus automaticamente. Espere o round começar. O carregamento pode levar até um minuto; deixe a janela aberta. Start e Select não pausam a luta. Fechar o jogo conta como abandono. O modo online usa um cartão de memória separado.

## Limitações do jogo

- Cada jogador controla uma dupla. Quatro pessoas não podem entrar na mesma luta.
- Unknown não pode ser escolhido online. Panda, Alex, Tetsujin, Tiger Jackson e Angel têm um quadro próprio, mas no jogo dividem a vaga com Kuma, Roger, Mokujin, Eddy e Devil. Esses dois não podem formar uma dupla. Teste a ordem da dupla, os trajes, o cenário e a troca de lutador. Se algo estiver errado, anote os quatro personagens na ordem escolhida e o que apareceu.
- Offline, jogamos todos os modos do menu, e o Arcade até o vídeo final e os créditos. Salvamento, desbloqueios, Theater e Tekken Bowl funcionam. Não vimos o final de cada personagem nem a Gallery com imagens suas.
- **O Direct3D 11 pode ser mais lento.** É melhor ter uma placa de vídeo com Vulkan ou Direct3D 12. Com uma placa NVIDIA, as lutas agora rodam a 60 quadros por segundo no nosso teste. Com o pequeno vídeo AMD integrado a um processador, ficaram em cerca de 47. Deixe **Configurações → Renderizador** em **Automático**: ele só usa Direct3D 11 quando nada mais funciona.
- Os requisitos mínimos do [FAQ](FAQ.md) foram medidos em configurações simuladas, não em PCs antigos de verdade. Se o jogo ficar lento offline, tente **Configurações → Resolução interna → Nativa** e depois **Baixa** ou **Mínima**. Essas duas só deixam a imagem 3D menos detalhada; barras de vida, textos e menus continuam nítidos. Elas ajudam pouco quando o processador é que está lento.
- **16:9 (visão mais ampla)** mostra mais do cenário dos dois lados durante as lutas. Menus, vídeos e telas de carregamento continuam em 4:3 com barras pretas. Em alguns cenários faltam pedaços do chão ou do céu nas bordas, porque o jogo não desenha o que não cabe em uma imagem 4:3. **16:9 (esticado)** estica a imagem 4:3.

## Se a partida der errado

Antes de jogar de novo, usem **Jogar offline → Relatar um problema...** nos dois PCs. Informem os IDs de compilação, os processadores, as duplas, o cenário, o round e se houve troca de lutador ou revanche.
Confiram o relatório antes de enviar. Não compartilhem a ISO, arquivos do jogo, cópias da memória ou jogos salvos.
Consulte [Solução de problemas](TROUBLESHOOTING.md).
