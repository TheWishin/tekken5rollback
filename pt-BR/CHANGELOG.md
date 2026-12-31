# Tekken 5 Rollback · Histórico de versões

## 0.1.0-beta.5

O Microsoft Defender não toma mais os programas de compilação por um trojan, e as partidas online estão mais fluidas.

- **Alarme falso de vírus:** o Microsoft Defender tomou pequenos programas do pacote por um trojan, só por suposição (`Wacatac…!ml`): `eerecomp.exe` e `vurecomp.exe`, que traduzem o jogo no seu PC. Eles eram inofensivos, mas não mostravam nome nem versão ao Windows. Agora cada programa nosso diz o que é e o que faz, e verificamos cada um separadamente antes de um lançamento.
- **Partidas online mais fluidas:** depois de uma correção, o jogo não desenha mais uma imagem inteira a mais. Na nossa partida de teste com 100 ms de ping, cerca de um quinto a menos de imagens chegou atrasado.
- **Os dois jogadores precisam da 0.1.0-beta.5** para uma partida online. Depois de atualizar, compile o jogo mais uma vez: **COMPILAR JOGO**. Saves e configurações continuam lá.

## 0.1.0-beta.4

Tekken, Tekken 2 e Tekken 3 podem ser jogados online, Jinpachi chegou e PCs lentos têm menos trabalho.

- **Tekken, Tekken 2 e Tekken 3 online:** os jogos antigos do Arcade History agora funcionam entre dois PCs, com rollback. Para um desafio ou uma sala, os dois escolhem o mesmo jogo na lista de cenários, por exemplo **Tekken 3 (Arcade History)**. No jogo, START entra, e cada um escolhe lá o seu lutador. Para sair, os dois seguram START e apertam SELECT. Não conta como vitória nem como derrota. Se só um escolheu, a partida é normal. Por um servidor de retransmissão, a sessão termina depois de 20 minutos.
- **Jinpachi Mishima** pode ser jogado. Em Practice e VS Battle ele fica na imagem do Heihachi: Círculo escolhe o velho, Triângulo o demônio. Online ele está na lista do launcher para partidas casuais. Partidas ranqueadas não o permitem.
- **Eddy Gordo** fica na imagem da Christie: Triângulo ou Círculo.
- **Mais trajes online:** Jin, Law, Anna, Xiaoyu, Yoshimitsu, Lee, Asuka, Raven, Bruce e Ganryu agora têm os trajes extras também na lista do launcher.
- **Arcade History:** as linhas finas nas imagens e nos textos de Tekken, Tekken 2 e Tekken 3 em resoluções altas sumiram.
- **Menos trabalho para PCs lentos:** enquanto os jogos antigos esperam a próxima imagem, eles não ocupam mais o processador. Tekken e Tekken 2 precisam de cerca de um terço do tempo de antes; Tekken 3, de cerca de 60 por cento.
- **Placas de vídeo fracas e antigas:** com **Resolução interna → Auto**, o jogo agora testa a sua placa por cerca de meio segundo antes de começar e escolhe a maior imagem que ela consegue desenhar 60 vezes por segundo. Em placas AMD, **Renderizador → Auto** usa o Direct3D 11, que é bem mais rápido nelas. No nosso teste, uma luta no pequeno vídeo integrado de um processador Ryzen passou de 14 para 60 quadros por segundo, com uma imagem menor. Uma luta também envia à placa cerca de um quinto dos comandos de desenho de antes.
- **Linux:** `play-on-linux.sh` continua iniciando depois de uma atualização pelo launcher.
- **Os dois jogadores precisam da 0.1.0-beta.4** para uma partida online. Depois de atualizar, compile o jogo mais uma vez: **COMPILAR JOGO**. Saves e configurações continuam lá.

## 0.1.0-beta.3

As lutas mostram mais, PCs lentos recebem mais ajuda e várias falhas foram corrigidas.

- Uma cópia BIN/CUE também serve: escolha o arquivo `.cue` ou `.bin` e o launcher cria a ISO.
- **Linux e Steam Deck (novo):** o pacote agora também abre no Linux com `play-on-linux.sh`. Online você encontra jogadores do Windows. Testamos em um Ubuntu sem placa de vídeo real; conte para nós como roda aí: [Linux e Steam Deck](LINUX.md).
- **Os dois jogadores precisam da 0.1.0-beta.3** para uma partida online. Depois de atualizar, compile o jogo mais uma vez: **COMPILAR JOGO**. Saves e configurações continuam lá.
- **16:9 (visão mais ampla)** agora mostra mais do cenário dos dois lados durante a luta. Na 0.1.0-beta.1, o 16:9 só esticava a imagem; essa opção continua disponível como **16:9 (esticado)**. **F9** alterna entre 4:3 e 16:9 no jogo. O padrão continua sendo 4:3.
- Para PCs lentos, **Configurações → Resolução interna** tem duas opções novas: **Baixa** e **Mínima**. O FAQ indica um PC mínimo e um recomendado.
- **Arcade History:** o Tekken 3 roda na velocidade certa. Antes, só chegava a algumas imagens por segundo.
- Agora o launcher abre com **Start Tekken 5 Rollback.cmd**, um arquivo de texto curto que qualquer pessoa pode ler. O programa de início `Tekken 5 Rollback.exe` não existe mais. O antivírus da Microsoft o apontava por engano como ameaça e podia bloqueá-lo.
- **Placas de vídeo AMD:** a falha na primeira luta agora está corrigida no próprio jogo.
- O jogo agora avisa quando já está aberto e quando um arquivo danificado do cartão de memória foi separado.
- **Se você tem a 0.1.0-beta.1:** o botão de atualização dela não consegue instalar esta versão e diz que ela está danificada ou não é autêntica, só porque espera o programa de início removido. Baixe o ZIP uma vez e extraia em uma pasta nova. Para manter seus saves e configurações, copie para ela a pasta `save` e o arquivo `launcher\settings.json` da pasta antiga. Depois compile o jogo de novo. No OpenRecomp-FGC e no RecompLauncher a atualização funciona como sempre.
- **Launcher:** em alguns PCs ele fechava sozinho quando havia um controle conectado e você abria a página on-line. Uma parte antiga do Windows travava ali; o launcher não a usa mais.

## 0.1.0-beta.2

Uma atualização pequena. O jogo em si não mudou.

- **Placas de vídeo AMD:** o jogo podia fechar na primeira luta por causa de uma falha no driver da AMD para Windows. Agora o launcher evita isso.
- Quem tem a 0.1.0-beta.1 e quem tem a 0.1.0-beta.2 continuam podendo se enfrentar online.

## 0.1.0-beta.1

Primeiro beta público para Windows x64.

- Compilação local a partir da ISO do seu disco original de Tekken 5 USA (SLUS-21059 v1.00). Mantenha a ISO disponível para jogar.
- Partidas offline com teclado ou controle, ajustes de imagem e som e cartão de memória local.
- Testes de lutas individuais pelo lobby. Os PCs comparam as compilações e conferem a sincronia durante a luta. As partidas usam rollback: o jogo mostra o seu botão na hora e corrige a imagem se o oponente fez outra coisa. O input delay pode ser escolhido nas configurações.
- Relatórios locais de problemas de compilação ou de partidas pelo launcher.

Antes de testar, leia o [início rápido](QUICKSTART.md) e os [problemas conhecidos](KNOWN_ISSUES.md).
