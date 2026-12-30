# Tekken 5 Rollback · Perguntas frequentes

## Do que preciso?

Use Windows x64, uma pasta onde possa gravar arquivos e uma ISO do seu disco original de PlayStation 2 de **Tekken 5 USA (SLUS-21059 v1.00)**.
Extraia o pacote para jogadores com todas as ferramentas. O arquivo de código-fonte é para desenvolvedores.
Ainda não há requisitos mínimos confirmados de processador ou placa de vídeo. [Teste offline primeiro](QUICKSTART.md).

## Como confiro a ISO?

Use a edição americana de Tekken 5 para PS2. Dark Resurrection é outro jogo.
O arquivo deve ter exatamente **4.483.547.136 bytes**. Para conferir o conteúdo sem alterar o arquivo, abra o PowerShell na pasta da ISO e substitua `disc.iso` pelo nome do seu arquivo.

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath '.\disc.iso'
```

Compare a coluna Hash com `a4bf7db314137b8238578a544fe960221da3040f3f4fd4f493de4bb7ef24d7fc`. Maiúsculas e minúsculas não fazem diferença. Só o nome do arquivo ou o número de série não basta.

## Por que compilar? Posso apagar a ISO?

As ferramentas traduzem o código do seu disco e criam `game/game.dll`. O jogo continua lendo os outros dados da ISO.
Deixe a ISO no mesmo lugar. Se mudar o arquivo de pasta, selecione-o de novo em **Compilar** e refaça a compilação se solicitado.
Cada jogador faz isso no próprio PC. Não distribua a pasta gerada.

## Preciso de uma conta? Dá para enfrentar um amigo?

Você pode jogar offline sem lobby. Alguns servidores aceitam convidados em partidas casuais. Partidas ranqueadas exigem uma conta.
Use **Desafiar** no mesmo lobby para jogar com um amigo. **Quick Match** pode escolher outro adversário.
Veja [Jogo online](ONLINE.md) e [Privacidade](PRIVACY.md).

## Como funciona o rollback?

O jogo mostra o seu botão na hora e corrige a imagem se o oponente fez outra coisa. As partidas online funcionam assim,
a menos que você escolha **Configurações → Netcode online → Input delay**. Nesse caso, o jogo espera os comandos dos dois lados.
Se um dos dois jogadores escolheu input delay, os dois jogam com input delay. O mesmo ID de compilação ajuda a manter a sincronia. Ainda não foi comprovado que todo processador x64 dá o mesmo resultado.
[Relate divergências](TROUBLESHOOTING.md) e informe o primeiro round em que apareceram.

## Como recebo atualizações?

Clique em **Verificar atualizações** no topo do launcher. Ele só procura quando você clica.
A atualização é baixada, verificada e instalada, e o launcher abre de novo. Saves, controles, configurações,
login e ISO são mantidos. Às vezes será preciso clicar em **BUILD GAME** mais uma vez. Se uma atualização falhar,
sua versão continua funcionando: tente mais tarde. Se o launcher não voltar, abra o programa de novo.
Ele termina a atualização ou restaura a versão anterior.

## Posso usar o RecompLauncher?

Sim. Use o pacote independente, escolha a ISO na configuração e clique em **Play** para abrir o launcher deste jogo.
Mantenha a pasta da instalação e a ISO. O RecompLauncher pode gerenciar as atualizações separadamente.

## Como faço backup?

Feche o jogo e o launcher. Faça uma cópia privada de `save/`, incluindo `controls.ini` se existir, e de `launcher/settings.json` na instalação independente.
As configurações podem conter caminhos pessoais. Mantenha a pasta antiga até testar a nova. Separe cada jogo e versão em uma pasta e nunca copie a DLL gerada entre versões.
Veja o [histórico de versões](CHANGELOG.md) antes de compilar de novo.
