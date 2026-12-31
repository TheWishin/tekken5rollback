# Tekken Tag Rollback · Primeira partida

**0.1.0-beta.3 · Windows x64** · [Solução de problemas](TROUBLESHOOTING.md)

Cada jogador segue estes passos no próprio PC. A primeira compilação pode demorar.
Você precisa de uma imagem do seu disco original de **Tekken Tag Tournament USA (SLUS-20001 v2.00)**
em um arquivo `.iso` sem compactação.
Use uma imagem de dados com 2.048 bytes por setor. Mudar a extensão de uma faixa bruta de CD não a converte em ISO.

Uma cópia BIN/CUE também serve: escolha o arquivo `.cue` ou `.bin` e o launcher cria a ISO.

## 1. Abra o launcher

1. No Explorador de Arquivos, clique com o botão direito em `TekkenTag-Rollback-v0.1.0-beta.3-Windows-x64.zip`
   e escolha **Extrair Tudo**. Use uma pasta nova e vazia onde você possa salvar arquivos. Mantenha os arquivos juntos.
2. Abra a pasta extraída e clique duas vezes em **Start Tekken Tag Rollback.cmd**. O Windows pode perguntar antes, porque o arquivo veio da internet: escolha **Executar** ou **Mais informações → Executar assim mesmo**.
   O pacote já inclui o Python e o compilador. Não é preciso instalar ferramentas de desenvolvimento.
3. Para mudar o idioma, abra **Settings → Language** (Configurações → Idioma), escolha **Português (Brasil)**
   e feche e abra o launcher de novo.

## 2. Compile o jogo

1. Na aba **Compilar**, clique em **Procurar…**, selecione a ISO e confira o disco identificado.
2. Deixe pelo menos 1 GiB livre na unidade onde extraiu o pacote, além de espaço para os jogos salvos e os logs.
   Clique em **COMPILAR JOGO**. O programa verifica a ISO inteira e prepara o jogo no seu PC.
3. Aguarde a mensagem **Compilação concluída. Já pode jogar.** Se o processo parar, clique em **COMPILAR JOGO** de novo.
   Mantenha a ISO no mesmo lugar. O jogo continua lendo o arquivo durante as partidas.

## 3. Teste os controles

Em **Jogar offline → Configurar controles…**, configure o jogador 1 (P1), mesmo se for lutar do lado direito.
Clique em **Salvar**, depois em **JOGAR OFFLINE**, e tente se mover.
No teclado padrão, Enter funciona como Start e W, A, S e D movimentam o personagem.
[Veja todos os controles](CONTROLS.md). Feche a janela do jogo e deixe o launcher aberto.

## 4. Encontre seu adversário no lobby

1. Usem a mesma versão nos dois PCs. O lobby só junta versões iguais e avisa quando alguém precisa atualizar.
2. Abram **Jogar online** e escolham o mesmo lobby de confiança. Se a lista estiver vazia, usem os dados
   do servidor fornecidos pela equipe do beta. Sem um lobby ativo, ainda dá para jogar offline.
3. Usem apelidos diferentes. Para uma partida casual, escolham **Convidado → Jogar como convidado** se o servidor permitir.
   Outra opção é **Criar conta** ou **Entrar**. Antes de se conectar, [leia sobre privacidade](PRIVACY.md).
4. Em **Equipe**, escolha dois lutadores diferentes ou deixe os dois em **Aleatório**.
   Em **Jogadores online**, um de vocês seleciona o outro e clica em **Desafiar**. O outro clica em **Aceitar**.
   Se aparecer um pedido de confirmação, os dois precisam aceitar. Para buscar qualquer adversário, use **Quick Match**.
5. Aguarde o jogo abrir automaticamente e mantenha o launcher aberto. No fim, comparem o vencedor e o placar de rounds
   nos dois PCs. Se houver diferença, parem de jogar e [relatem o problema](TROUBLESHOOTING.md).

Mais informações sobre [conexão e firewall](ONLINE.md) e [limitações do beta](KNOWN_ISSUES.md).
