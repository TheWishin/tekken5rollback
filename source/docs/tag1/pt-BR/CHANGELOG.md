# Tekken Tag Rollback · Histórico de versões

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
