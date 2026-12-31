# Tekken 5 Rollback · Solução de problemas

Procure abaixo o que aconteceu. Para localizar uma mensagem específica, abra uma das listas em inglês e
use Ctrl+F para buscar o código do erro ou as primeiras palavras da mensagem em inglês.
Os nomes de arquivos e os números podem variar.

[Launcher e instalação](../../shared/LAUNCHER_ERRORS.md) · [Compilação](../../shared/BUILD_ERRORS.md) ·
[Jogo e conexão](../../shared/GAME_ERRORS.md) · [Lobby e contas](../../shared/LOBBY_ERRORS.md)

## Nada abre ou falta um arquivo

Feche as outras cópias do programa. Extraia todo o ZIP para Windows x64 em uma nova pasta onde você possa gravar arquivos.
Abra **Start Tekken 5 Rollback.cmd** nessa pasta. Se um arquivo sumiu, confira o histórico de proteção no aplicativo Segurança do Windows.
Mantenha a proteção ativada e confira a procedência do pacote antes de confiar em um arquivo bloqueado.

## O programa recusou o disco ou não encontra a ISO

Em **Compilar → Procurar…**, selecione de novo a imagem do seu disco original de **Tekken 5 USA (SLUS-21059 v1.00)**.
A ISO correta tem 4.483.547.136 bytes. Imagens modificadas ou de outras regiões ou revisões não passam na verificação.
Mesmo que o teste rápido aceite o disco, a verificação completa pode detectar alterações ou danos.
[Compare o SHA-256](FAQ.md) e, se necessário, crie outra imagem do mesmo disco original.
Mantenha a ISO acessível depois de compilar o jogo.

Uma cópia BIN/CUE também serve: escolha o arquivo `.cue` ou `.bin` e o launcher cria a ISO.

## A compilação parou, foi cancelada ou ficou sem espaço

Libere pelo menos 1 GiB na unidade de instalação e deixe uma folga. Feche o jogo e espere qualquer outra compilação terminar.
Na mesma pasta, abra o launcher e clique de novo em **COMPILAR JOGO**. Se o erro persistir, clique em **Abrir log de compilação**
e procure o primeiro erro acima de `BUILD FAILED` em `logs/build_game.log`.

## A tela fica preta, o jogo está lento ou não aparece imagem

Uma partida pode levar até um minuto para carregar. A janela avisa que está carregando: não a feche, ou a partida
conta como abandonada. Só é um defeito se ela continuar preta depois de um minuto.

Nesse caso, feche o jogo. Em **Configurações**, desmarque **Tela cheia** e escolha **Automático** em **Renderizador**.
Se não funcionar, tente **Direct3D 11** se estiver disponível. Reduza a resolução para **Nativa** e teste offline.
Se o jogo continuar travando, leia `logs/launcher/last_run.log` antes de abri-lo de novo.

## O controle não responde

Conecte o controle antes de abrir o launcher. Em **Jogar offline → Configurar controles…**, use **Testar**,
aperte Esc para sair do teste e clique em **Salvar**. Cada jogador usa os controles do jogador 1 no próprio PC ao jogar online.
Teste o teclado para saber se o problema está no controle. [Veja os comandos padrão](CONTROLS.md).

## Não encontramos um ao outro ou a partida não começa

- **Compilações diferentes** — Comparem a versão e o ID em **Configurações → Pastas**. Usem a mesma versão de Tekken 5 Rollback
  e compilem o jogo de novo nos dois PCs. Nunca copiem o arquivo `game.dll` de outro jogador.
- **Lista vazia ou erro ao entrar** — Escolham o mesmo servidor de confiança e apelidos diferentes. Confiram se o lobby está ativo.
  Se ele não aceitar convidados, usem contas. Evitem tentar adivinhar a senha várias vezes.
- **O chat funciona, mas o tempo de conexão acaba** — Fechem o jogo offline. Permitam que o launcher e o jogo se comuniquem
  na rede de confiança. Vejam as [portas e opções de retransmissão](ONLINE.md). Mantenham o firewall ativado.
- **Perda de sincronia ou placares diferentes** — Interrompam a série de partidas. Comparem a versão e o ID da compilação.
  Anotem o round, os lutadores, o cenário e o que cada jogador viu. Mesmo com compilações iguais, pode ser uma falha do beta.

## Mensagens na janela do jogo

- Não foi possível abrir a janela do jogo. No inicializador, tente outro renderizador ou desative a tela cheia.
- Não foi possível iniciar o jogo. Confira a imagem do disco no inicializador e compile o jogo novamente.
- Não foi possível iniciar a luta. Confira as configurações da luta e tente novamente.
- O jogo parou de responder. Reinicie o jogo pelo inicializador.
- Não foi possível salvar seu progresso. Confira o espaço livre e a permissão de gravação na pasta “save”.
- O jogo já está em execução. Feche a janela do jogo antes de iniciá-lo novamente.
- As configurações de inicialização são inválidas. Confira os ajustes no inicializador e tente novamente.
- O StarBlade do Arcade History ainda não funciona nesta versão. Seus jogos salvos estão seguros. Inicie o jogo novamente pelo inicializador.
- O arquivo do seu cartão de memória estava danificado. O jogo usa o último backup; o arquivo danificado continua na pasta “save”.
- O arquivo do seu cartão de memória estava danificado e não havia backup. O jogo começa com um cartão vazio; o arquivo danificado continua na pasta “save”.

## Como relatar um problema com segurança

Em **Jogar offline**, tente primeiro **Verificar meu problema...**. Em **Relatar um problema...**, clique em **Salvar relatório**
e confira o conteúdo antes de enviar. Inclua a versão do beta, o ID da compilação, a mensagem exata, os passos para reproduzir o erro
e se aconteceu online ou offline. Remova nomes, caminhos pessoais, dados da rede, senhas, tokens e códigos de recuperação.
Nunca anexe a ISO, a pasta `game/`, jogos salvos ou arquivos de login.

[Início rápido](QUICKSTART.md) · [Problemas conhecidos](KNOWN_ISSUES.md) · [Privacidade](PRIVACY.md)

Linux e Steam Deck: veja [LINUX.md](LINUX.md).
