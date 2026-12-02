# Regras do projeto ESP32-S3 Multi-Boot Cyber-Deck

## Sistema leve

Não queremos um sistema pesado. Ao propor ou escrever código:

- Prefira soluções simples e diretas. Não adicione camadas, bibliotecas ou dependências sem necessidade clara.
- Não carregue arquivos inteiros do SD na memória. Leia linha por linha (como o `LineReader` já faz).
- Evite alocação dinâmica dentro de loops de desenho e de leitura.
- Antes de adicionar uma funcionalidade nova, confirme que ela cabe na RAM e na PSRAM do aparelho, e registre a medição quando houver.
- Se uma solução ficar mais pesada do que o necessário, proponha a versão mais leve e explique a troca.
