"""Troca o nome do binario dos testes nativos (env `native`) de program.exe para outro.

Motivo (2026-12-13): o Norton barra a criacao de `.pio/build/native/program.exe` nesta
maquina; o bloqueio segue o caminho, entao apagar ou renomear a pasta nao resolve, mas
qualquer outro nome de arquivo grava normalmente. Com isso o `pio test -e native` volta
a funcionar sem exclusao no antivirus e sem variavel de ambiente.

So afeta a env `native` (testes no PC). Nao toca no firmware.
"""
Import("env")  # noqa: F821  (o PlatformIO injeta)

env.Replace(PROGNAME="testes_cyberdeck")
