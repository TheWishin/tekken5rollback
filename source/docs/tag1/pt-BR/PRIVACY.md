# Tekken Tag Rollback · Privacidade

**Partidas como convidado também deixam registros.** Escolha um apelido que possa mostrar a outras pessoas.
Estas são as configurações padrão do beta. Quem opera o lobby controla os ajustes, os backups e os logs.

## Quem vê o quê?

- Outros jogadores podem ver seu apelido, presença, classificação, lutadores e resultados recentes. O chat do lobby, as inscrições em torneios, as chaves e os placares podem ser públicos.
- O lobby recebe seu endereço de rede, jogo, versão, dados da compilação, nome, informações de login, pedidos de partida e resultados. Também usa testes de conexão e dados de tempo. Para conectar jogadores na mesma rede, o cliente pode enviar endereços e portas locais.
- O adversário pode conhecer seu IP público e sua porta mesmo se a partida acabar usando um retransmissor. Jogadores com o mesmo IP público também podem receber endereços locais. O retransmissor vê o tráfego que encaminha e não garante anonimato.
- O jogo roda no seu PC. As partidas trocam comandos e códigos de verificação. Não é preciso enviar a ISO, os arquivos gerados nem o jogo salvo offline.

Use sua conta apenas em um lobby de confiança com certificado TLS verificado. Pare se o certificado mudar sem aviso.
É possível conectar sem criptografia, inclusive numa rede local. O TLS do lobby não garante criptografia de ponta a ponta das mensagens privadas ou dos pacotes da partida.
O servidor pode ler o chat e processa sua senha quando você entra. Use uma senha exclusiva.

## O que o lobby pode guardar

| Registro | Conteúdo |
|---|---|
| Conta | Nome, ID, criação e último acesso, hash da senha com sal (scrypt), data de troca da senha, hashes de tokens de login e códigos de recuperação, uso e vencimento. |
| Perfil e contatos | Pontuação, classificação, vitórias, derrotas, empates, emblemas, amizades, solicitações, bloqueios e silenciamentos. |
| Partidas e séries, inclusive de convidados | Nomes, IDs de conta disponíveis, horários, compilação, modo, lutadores, cenário, placar, vencedor, rota da conexão, ping, atraso, testes de latência, relatos de resultado, mudanças de classificação, desconexões e disputas. Os relatos podem incluir contagem de quadros, códigos de verificação e dados de desempenho. |
| Torneios | Organizadores, participantes, regras, confrontos, andamento e resultados. |
| Segurança e moderação | Logs de login com horário, nome, compilação e IP, controles de conexão e de frequência, contagens dos filtros, silenciamentos, banimentos de contas, endereços ou redes e os motivos. |

Se o login compartilhado estiver ativo, o serviço de identidade do T5DR Online também pode guardar dados de acesso, recuperação e banimentos.
Trocar a senha pode afetar outros jogos da mesma conta. Classificação, histórico, amizades, bloqueios e preferências de chat deste jogo ficam neste lobby.

O lobby filtra e encaminha o chat. O banco de dados normal não guarda uma transcrição.
O destinatário pode denunciar até cinco linhas de mensagens privadas por vez. O servidor guarda as linhas selecionadas, os nomes, a conta de quem denunciou se disponível, a hora e o motivo para análise da moderação.
Outros jogadores podem salvar o que veem.

## Suas opções no PC

`online.json` guarda preferências como servidor, nome e lutador. **Lembrar de mim** salva um token de acesso nesse arquivo.
Quem tiver o token pode usar o login. Mantenha o arquivo em sigilo e deixe a opção desmarcada em PCs compartilhados.
Para apagar um login salvo, escolha **Sair da conta** e confirme que quer esquecê-lo neste PC. Fechar o launcher pode manter o login salvo. Sair não apaga registros da conta nem das partidas.

Em **Relatar um problema...**, escolha os logs. **Salvar relatório** cria um ZIP local para revisão.
Quando disponível, **Enviar ao desenvolvedor** envia o ZIP ao servidor configurado, com sua descrição, contato opcional, idioma, versões do Windows, launcher e jogo, ID da compilação e logs selecionados de compilação, jogo e rede.
O programa tenta remover dados confidenciais. Confira se ainda há senhas, tokens, códigos de recuperação, caminhos pessoais ou conversas privadas antes de enviar.
O servidor também guarda horário, lista de arquivos, tamanho e código de verificação. O operador pode encaminhar o relatório ao Discord, inclusive o ZIP se couber.

Duas conexões começam sem outro clique. Com **Lembrar de mim**, abrir **Jogar online** faz seu login no lobby. Abrir **Relatar um problema...** pergunta ao servidor se ele aceita relatórios. O relatório em si só é enviado quando você clica em **Enviar ao desenvolvedor**.

Ao clicar em **Verificar atualizações**, o GitHub recebe dados normais da conexão, como o IP.
Se a integração com o Discord estiver ativa, o programa pode compartilhar a atividade do lobby ou da partida com o aplicativo no PC.

## Por quanto tempo?

Por padrão, o login salvo vence após 30 dias de inatividade e os pedidos de amizade sem resposta vencem após 14 dias.
A moderação pode guardar até 1.000 denúncias de mensagens privadas por 30 dias.
A limpeza dos relatórios de problemas usa limites de 120 dias e 2 GiB no total, removendo primeiro os mais antigos.
A limpeza é periódica ou ocorre quando chegam novos relatórios. Esses limites podem mudar.

Não há um prazo único de exclusão automática para contas, histórico de partidas, torneios, logs, backups ou cópias encaminhadas.
Consulte o operador do lobby para saber os prazos e pedir acesso, correção ou remoção. Informe só o necessário para localizar o registro, como o horário da partida ou o ID do relatório.
