# Spec F: evoluções do launcher

**Data:** 2026-12-10 · **Situação:** abordagens aprovadas pelo usuário (A na tela, X nos arquivos).

## Objetivo

Cinco melhorias pequenas no launcher. **Fora do escopo:** os firmwares, o formato dos arquivos e o log de Wi-Fi do mapa ao vivo.

## Abordagens

- **Tela:** **A) apagar só no menu (escolhida).** B) em todas menos no mapa ao vivo (pode desligar o power bank durante o REC).
- **Arquivos:** **X) apagar um por vez no Histórico, com confirmação (escolhida).** Y) só mostrar o espaço.

## 1. Apagar a tela

- No menu, 2 minutos sem toque nem joystick: apaga a luz (GPIO 21) e para a animação. O REC nunca está ligado no menu (sair da Geo já o encerra).
- O primeiro toque ou botão só acende a tela; não abre nada. O GPS continua sendo lido.

## 2. Hora de Brasília

A tela Geo mostra a hora UTC-3 com `BRT` no lugar de `UTC`. Os arquivos e os nomes deles continuam em UTC.

## 3. RADAR no arquivo mais novo

Abre o arquivo WiGLE com a data (`FirstSeen`) mais recente, lida da última linha inteira com data válida no final (até 512 B) de cada arquivo. Sem data válida em nenhum: o primeiro da lista, como hoje. `TROCA` segue a ordem da lista.

## 4. Filtro do GPS no REC

- Não grava o ponto com HDOP válido acima de 5.
- Não grava o ponto que exige mais de 250 km/h desde o último gravado. Depois de 5 saltos recusados seguidos, aceita, para não travar se o errado era o anterior.
- Um ponto recusado não é erro e o REC segue ligado.

## 5. Apagar arquivos e ver o espaço

- No mapa do Histórico, botão `APAGAR`. Abre a pergunta com o nome do arquivo, `NAO` (já selecionado) e `SIM`. Só o `SIM` apaga; `sair`, esquerda ou RST valem `NAO`.
- O arquivo em gravação pelo REC não pode ser apagado: mostra `EM GRAVACAO`.
- Falhou: `ERRO AO APAGAR`, e o arquivo continua na lista. Deu certo: volta à lista, já atualizada, na mesma página.
- O diagnóstico mostra o espaço livre: `[OK]   MICROSD 64GB, 30GB LIVRES`. Só ali, porque a conta pode demorar.

## Conferência

- **PC:** testes nativos da hora, do filtro, da data e da linha do cartão; build do launcher.
- **Aparelho:** tela apaga e acende sem abrir nada; power bank não desliga com a tela apagada (se desligar, avisar o usuário); apagar um arquivo de teste e responder `NAO` em outro; RADAR; hora; REC andando.
