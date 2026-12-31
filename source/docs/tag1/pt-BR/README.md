# Tekken Tag Rollback

**0.1.0-beta.3 · Windows x64, Linux (novo)** · Projeto de código aberto de TheWishin.

Jogue Tekken Tag Tournament em duplas no PC.
O launcher prepara o jogo no seu computador a partir de uma ISO do seu disco original de **Tekken Tag Tournament USA (SLUS-20001 v2.00)**.
O pacote não inclui o jogo, a imagem de disco nem a BIOS.

No Linux ou no Steam Deck: comece por [Linux e Steam Deck](LINUX.md).

1. Extraia todo o conteúdo de `TekkenTag-Rollback-v0.1.0-beta.3-Windows-x64.zip` em uma pasta nova onde possa gravar arquivos. Não é preciso outro launcher nem outras ferramentas: o Python e o compilador já estão incluídos.
2. Abra **Start Tekken Tag Rollback.cmd**. Em **Compilar → Procurar…**, escolha a ISO e clique em **COMPILAR JOGO**. Deixe a ISO no mesmo lugar.
3. Teste **Jogar offline**. Para enfrentar um amigo, abram **Jogar online**, entrem no mesmo lobby e usem **Jogadores online → Desafiar**. Os dois precisam da mesma versão. O lobby confere isso.

**Este é um beta.** O modo online depende de um lobby ativo. As partidas usam rollback:
o jogo mostra o seu botão na hora e corrige a imagem se o oponente fez outra coisa. Tekken Tag precisa de um PC mais forte para isso do que Tekken 5.
Se uma partida rodar mal, escolha **Configurações → Netcode online → Input delay**.
A sincronização entre processadores diferentes ainda está em teste.

[Início rápido](QUICKSTART.md) · [Controles](CONTROLS.md) · [Jogo online](ONLINE.md) · [Privacidade](PRIVACY.md) ·
[Problemas conhecidos](KNOWN_ISSUES.md) · [Solução de problemas](TROUBLESHOOTING.md) · [Perguntas frequentes](FAQ.md) ·
[Histórico de versões](CHANGELOG.md) · [Outros idiomas](../README.md)

## Sobre o projeto

Os tradutores do ps2-web-recomp convertem as instruções do jogo em código para PC. Este projeto usa Tekken5NativeRecomp e IronGS Core.
O programa do jogo é distribuído sob a licença GNU GPL v3. O launcher, o cliente do lobby e outros componentes têm licenças próprias.
Consulte os [avisos de terceiros](../../../release/THIRD_PARTY_NOTICES.md). Essas licenças não abrangem o conteúdo do disco nem o código gerado a partir dele. Não os compartilhe.

Este projeto não é oficial. Tekken é uma marca da Bandai Namco Entertainment. O projeto não tem patrocínio nem aval da Bandai Namco ou da Sony Interactive Entertainment.
