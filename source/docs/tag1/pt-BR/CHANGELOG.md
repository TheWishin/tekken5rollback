# Tekken Tag Rollback · Histórico de versões

## 0.1.0-beta.3

As lutas mostram mais, PCs lentos recebem mais ajuda e várias falhas foram corrigidas.

- Uma cópia BIN/CUE também serve: escolha o arquivo `.cue` ou `.bin` e o launcher cria a ISO.
- **Linux e Steam Deck (novo):** o pacote agora também abre no Linux com `play-on-linux.sh`. Online você encontra jogadores do Windows. Testamos em um Ubuntu sem placa de vídeo real; conte para nós como roda aí: [Linux e Steam Deck](LINUX.md).
- **Os dois jogadores precisam da 0.1.0-beta.3** para uma partida online. Depois de atualizar, compile o jogo mais uma vez: **COMPILAR JOGO**. Saves e configurações continuam lá.
- **16:9 (visão mais ampla)** agora mostra mais do cenário dos dois lados durante a luta. Na 0.1.0-beta.1, o 16:9 só esticava a imagem; essa opção continua disponível como **16:9 (esticado)**. **F9** alterna entre 4:3 e 16:9 no jogo. O padrão continua sendo 4:3.
- Para PCs lentos, **Configurações → Resolução interna** tem duas opções novas: **Baixa** e **Mínima**. O FAQ indica um PC mínimo e um recomendado.
- As lutas exigem menos da placa de vídeo. Com Direct3D 11 o jogo está bem mais rápido, mas Vulkan ou Direct3D 12 continuam sendo a melhor opção.
- **Practice:** a lista de comandos aberta não deixa mais o jogo lento.
- **Placas de vídeo AMD:** a falha na primeira luta agora está corrigida no próprio jogo.
- O jogo agora avisa quando já está aberto e quando um arquivo danificado do cartão de memória foi separado.
- **Launcher:** em alguns PCs ele fechava sozinho quando havia um controle conectado e você abria a página on-line. Uma parte antiga do Windows travava ali; o launcher não a usa mais.

## 0.1.0-beta.2

Uma atualização pequena. O jogo em si não mudou.

- Agora o launcher abre com **Start Tekken Tag Rollback.cmd**, um arquivo de texto curto que qualquer pessoa pode ler. O programa de início `Tekken Tag Rollback.exe` não existe mais. O antivírus da Microsoft o apontava por engano como ameaça e podia bloqueá-lo.
- **Placas de vídeo AMD:** o jogo podia fechar na primeira luta por causa de uma falha no driver da AMD para Windows. Agora o launcher evita isso.
- Quem tem a 0.1.0-beta.1 e quem tem a 0.1.0-beta.2 continuam podendo se enfrentar online.
- **Se você tem a 0.1.0-beta.1:** o botão de atualização dela não consegue instalar esta versão e diz que ela está danificada ou não é autêntica, só porque espera o programa de início removido. Baixe o ZIP uma vez e extraia em uma pasta nova. Para manter seus saves e configurações, copie para ela a pasta `save` e o arquivo `launcher\settings.json` da pasta antiga. Depois compile o jogo de novo. No OpenRecomp-FGC e no RecompLauncher a atualização funciona como sempre.

## 0.1.0-beta.1

Primeiro beta público para Windows x64.

- Compilação local a partir da ISO do seu disco original de Tekken Tag Tournament USA (SLUS-20001 v2.00). Mantenha a ISO disponível para jogar.
- Partidas offline com teclado ou controle, ajustes de imagem e som e cartão de memória local.
- Testes de partidas em duplas pelo lobby, com dois lutadores por jogador. Os PCs comparam as compilações e conferem a sincronia durante a luta. As partidas usam rollback: o jogo mostra o seu botão na hora e corrige a imagem se o oponente fez outra coisa. O input delay pode ser escolhido nas configurações.
- Relatórios locais de problemas de compilação ou de partidas pelo launcher.

Antes de testar, leia o [início rápido](QUICKSTART.md) e os [problemas conhecidos](KNOWN_ISSUES.md).
