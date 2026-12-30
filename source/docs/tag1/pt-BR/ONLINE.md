# Tekken Tag Rollback · Jogo online

Cada jogador precisa compilar o jogo no próprio PC, usando a mesma versão. Testem **Jogar offline** e fechem o jogo.
Deixem os launchers abertos. Para instalar, vejam o [início rápido](QUICKSTART.md).

## Enfrente um amigo

1. Abram **Jogar online**. Em **Servidor**, o lobby público do beta, **Tekken Tag Rollback**, já vem selecionado. Se ele não responder, tentem mais tarde. Offline dá para jogar sempre.
2. Usem apelidos diferentes em **Nome**. Para partidas casuais, usem **Convidado → Jogar como convidado**, se permitido. Em **Criar conta**, digite a senha duas vezes e guarde os códigos de recuperação em local seguro. Para voltar a uma conta, use **Entrar**. Leia sobre [privacidade](PRIVACY.md) antes de salvar o login.
3. Em **Equipe**, escolha dois lutadores diferentes ou deixe ambos em **Aleatório**. Cada jogador controla uma dupla. Para o primeiro teste, use **Configurações → Input delay online → Automático**.
4. Em **Jogadores online**, um jogador seleciona o outro e clica em **Desafiar**. O outro clica em **Aceitar**. Se aparecer mais um pedido de confirmação, aceitem antes que o tempo acabe. Não é preciso adicionar o adversário como amigo.
5. Aguardem o jogo abrir. O carregamento pode levar até um minuto; não fechem a janela. Deixem o launcher em execução. No fim, comparem o vencedor e o placar de rounds. Se a opção aparecer, ambos podem escolher **Rematch** antes de o tempo acabar. A janela do jogo abre de novo sozinha. Fechar a janela durante a partida pode contar como abandono.

**Quick Match** procura qualquer adversário. Os dois devem aceitar a tempo.
**Partida Ranked** exige uma conta e um servidor com essa opção habilitada. Uma série ranqueada pode manter os mesmos lutadores até o fim.
Um resultado contestado ou sem confirmação pode ser anulado. Pelas regras padrão, uma resposta manual não basta para validar uma partida ranqueada.

## O que acontece na partida

O lobby reúne jogadores com versões compatíveis e informa qual luta iniciar. Cada PC executa sua cópia do jogo.
Os dois comparam o estado inicial e depois trocam comandos e códigos de verificação para detectar divergências.
O modo online usa um cartão de memória separado. Não envie a ISO nem o jogo salvo ao adversário.

As partidas usam **rollback**: o jogo mostra o seu botão na hora e corrige a imagem se o oponente fez outra coisa.
Um atraso de 1 ou 2 frames continua, para que menos correções sejam necessárias; em um PC mais lento o jogo usa até 4.
A página da partida mostra o netcode e o atraso que o jogo realmente usa. Tekken Tag precisa de um PC mais forte para isso do que Tekken 5.

Em **Configurações → Netcode online** você pode escolher **Input delay**. O jogo espera então os comandos dos dois:
os seus botões agem mais tarde e um comando atrasado pode parar a luta por um instante. Em troca, exige menos do PC.
Se um dos dois jogadores escolheu input delay, os dois jogam com input delay. A mudança vale a partir da próxima partida.

Ainda não há garantia de sincronia entre todos os processadores. Uma perda de sincronia pode encerrar a partida.

## Rede e firewall

Estas são as portas de destino padrão do lobby. O operador pode alterá-las.

| Protocolo | Porta | Uso |
|---|---|---|
| TCP | 7811 | Login, chat, busca de partidas e resultados |
| UDP | 7811 | Testes de conexão, ping e retransmissão pelo lobby |
| UDP | 7812 | Segundo teste de como o roteador mapeia a conexão |

- Permita que o launcher, o Python incluído e `ps2play.exe` se comuniquem na rede de confiança. Mantenha o firewall ativo. Conseguir entrar no lobby só confirma a conexão de controle.
- Os PCs tentam se conectar diretamente por UDP em portas escolhidas automaticamente. Essa comunicação precisa funcionar nos dois sentidos. Normalmente não é preciso redirecionar portas. Não coloque o PC na DMZ do roteador.
- Se a conexão direta falhar, um servidor com capacidade disponível pode retransmitir os pacotes. Um retransmissor regional pode usar outro destino e outra porta. A retransmissão ainda precisa de UDP, pode aumentar o atraso e não garante a conexão. Os dois lados podem conhecer dados de rede do adversário durante a tentativa direta.
- Se a partida travar, use cabo de rede, pause transferências grandes e teste outra rede de confiança. Em uma rede administrada, confira se UDP é permitido. Se a verificação do certificado falhar, confirme o servidor com o operador antes de digitar uma senha.

Em caso de falha, comparem jogo, versão, servidor e ID da compilação. Anotem o horário, o tipo de conexão e a mensagem exata em cada PC.
Antes de compartilhar logs, leiam [Solução de problemas](TROUBLESHOOTING.md).
