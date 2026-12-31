# Tekken Tag Rollback no Linux e no Steam Deck

Isto é novo. Até agora testamos no Ubuntu 24.04 com GE-Proton 11-20 e proton-cachyos 11.0: o launcher, a compilação do jogo,
lutas e uma partida online contra um PC com Windows. Era uma máquina virtual sem placa de vídeo real. Placas de vídeo, som,
controles e o Steam Deck ainda não foram testados. Conte para nós como foi, mesmo que tudo funcione: **Relatar um problema** no launcher
reúne os registros para você.

Você precisa do Proton, que o Steam instala de graça. GE-Proton e proton-cachyos também servem. Se o Proton faltar, o script
de início avisa e oferece a instalação.

1. Baixe o arquivo que termina em `Linux-x64.tar.gz` e extraia para uma pasta dentro da sua pasta pessoal. O zip do Windows
   tem o mesmo conteúdo e também serve.
2. Abra `play-on-linux.sh`: clique com o botão direito e escolha “Executar como um programa”, ou digite
   `bash play-on-linux.sh` em um terminal nessa pasta. O primeiro início leva um minuto.
3. No launcher, escolha a sua própria imagem de disco e pressione **COMPILAR JOGO** uma vez. Depois pressione **JOGAR OFFLINE**.

**Steam Deck e Steam:** no modo desktop, escolha “Adicionar um jogo não Steam” no Steam e selecione `play-on-linux.sh`. Não
defina uma ferramenta de compatibilidade: o script cuida disso.

**Entrada no menu:** `bash play-on-linux.sh --shortcut`

**Não abre, ou a imagem está errada:** tente outro Proton. `bash play-on-linux.sh --list` mostra os que existem,
`bash play-on-linux.sh --use NOME` passa a usar esse, `--use auto` volta atrás. `--reset` cria de novo a pasta do Proton. `--stop` encerra o programa se ele travar. O
registro é `logs/launcher/linux-start.log`.

Online é o mesmo programa do Windows, então você também encontra jogadores do Windows. As atualizações chegam pelo launcher.
