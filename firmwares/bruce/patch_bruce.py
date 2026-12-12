"""Ajustes do Cyber-Deck no codigo do Bruce (fora da pasta da placa).

Uso: python patch_bruce.py <pasta_do_bruce>

Idempotente: rodar de novo nao muda nada. Confere as ancoras antes de escrever;
se faltar alguma (outra versao do Bruce), para com erro e nao altera nada.
"""
import os
import sys

# "Low RAM: free WiFi/SD first" falso: o BLE Spam chama radioHasMemForBle() a cada
# rodada com o Bluetooth ja ligado. Ai o maior bloco DMA livre fica em ~32 KB (o
# controlador esta usando o resto) e a conferencia de 48 KB falha, mesmo sem precisar
# de memoria nova (o BLEDevice::init seguinte nao aloca nada). Com o controlador ja
# ligado, a conferencia passa direto.
RADIO_MEM = os.path.join("src", "core", "radio_mem.h")
BLE_OLD = (
    "static inline bool radioHasMemForBle() {\n"
    "    // return true; // uncomment to disable it\n"
)
BLE_NEW = BLE_OLD + (
    "#if defined(CONFIG_BT_ENABLED)\n"
    "    // Cyber-Deck: Bluetooth ja ligado nao precisa de memoria nova\n"
    "    if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_ENABLED) return true;\n"
    "#endif\n"
)
INC_OLD = "#include <esp_heap_caps.h>\n"
INC_NEW = INC_OLD + (
    "#if defined(CONFIG_BT_ENABLED)\n"
    "#include <esp_bt.h> // Cyber-Deck: esp_bt_controller_get_status\n"
    "#endif\n"
    "#include <esp_ota_ops.h> // Cyber-Deck: reinicio no proprio Bruce\n"
)

# "Low RAM" verdadeiro: depois de desligar o Bluetooth, a memoria interna fica picada
# (o maior bloco DMA cai de ~69 KB para ~32 KB) e o controlador precisa de ~38 KB
# seguidos. Em vez do erro, reinicia o Bruce. Todo reinicio volta ao launcher (rollback),
# entao ele se marca como proximo boot e volta no proprio Bruce com a memoria limpa.
FAIL_OLD = (
    "                  radioLargestDmaBlock(), RADIO_BLE_MIN_DMA_BLOCK);\n"
    "    return false;\n"
    "}\n"
)
FAIL_NEW = (
    "                  radioLargestDmaBlock(), RADIO_BLE_MIN_DMA_BLOCK);\n"
    "    // Cyber-Deck: memoria picada so se resolve reiniciando (volta no proprio Bruce)\n"
    "    log_e(\"cyberdeck: sem memoria para o BLE, reiniciando no Bruce\");\n"
    "    displayWarning(\"Liberando memoria: reiniciando\", false);\n"
    "    delay(1500);\n"
    "    esp_ota_set_boot_partition(esp_ota_get_running_partition());\n"
    "    esp_restart();\n"
    "    return false;\n"
    "}\n"
)
DECL_OLD = "#include <WiFi.h>\n"  # depois dele o String ja existe
DECL_NEW = DECL_OLD + (
    "void displayWarning(const String &txt, bool waitKeyPress); // Cyber-Deck (core/display.h)\n"
)

# BLE Spam: ao sair, o Bruce desligava a pilha Bluetooth (BLEDevice::deinit). Isso pica a
# memoria interna e, na proxima entrada, o controlador nao cabe: caia no reinicio acima toda
# vez (e o Bruce ficava marcado como proximo boot). Agora so para de anunciar (o stop e o
# endereco publico ja vem antes) e deixa a pilha ligada; a reentrada ve o BLE ligado e abre
# na hora. O Bluetooth fica ligado ate sair do Bruce (o launcher reinicia tudo).
BLE_SPAM = os.path.join("src", "modules", "ble", "ble_spam.cpp")
SPAM_OLD = (
    "    // FIX: Always deinit - self-contained module\n"
    "    BLEDevice::deinit();\n"
    "}\n"
)
SPAM_NEW = (
    "    // Cyber-Deck: sem deinit (picava a memoria e a reentrada reiniciava a placa)\n"
    "}\n"
)

# Teclado (ex.: senha do "Connect to Wifi"): a placa usa o modo de 5 botoes do teclado
# (HAS_5_BUTTONS no cyberdeck.ini), que anda na linha com Prev/Next e entre linhas com
# Up/Down. Fora do teclado o joystick manda so Prev/Next (varias telas aceitam os dois e
# andariam duas vezes); a marca cdKeyboardOpen diz ao cdJoystick() que o teclado esta
# aberto. A guarda apaga a marca em qualquer saida da funcao.
KEYBOARD = os.path.join("src", "core", "mykeyboard.cpp")
KBD_DECL_OLD = "template <int KeyboardHeight, int KeyboardWidth>\nString generalKeyboard(\n"
KBD_DECL_NEW = (
    "// Cyber-Deck: o joystick usa cima/baixo como Up/Down enquanto o teclado esta aberto\n"
    "extern bool cdKeyboardOpen;\n"
    "struct CdKeyboardGuard {\n"
    "    CdKeyboardGuard() { cdKeyboardOpen = true; }\n"
    "    ~CdKeyboardGuard() { cdKeyboardOpen = false; }\n"
    "};\n"
) + KBD_DECL_OLD
KBD_GUARD_OLD = "    resetTftDisplay();\n    touchPoint.Clear();\n\n    /* SUPPORT VARIABLES */\n"
KBD_GUARD_NEW = (
    "    resetTftDisplay();\n    touchPoint.Clear();\n"
    "    CdKeyboardGuard cdKbdGuard; // Cyber-Deck\n"
    "\n    /* SUPPORT VARIABLES */\n"
)

PATCHES = [
    (RADIO_MEM, INC_OLD, INC_NEW),
    (RADIO_MEM, DECL_OLD, DECL_NEW),
    (RADIO_MEM, BLE_OLD, BLE_NEW),
    (RADIO_MEM, FAIL_OLD, FAIL_NEW),
    (BLE_SPAM, SPAM_OLD, SPAM_NEW),
    (KEYBOARD, KBD_DECL_OLD, KBD_DECL_NEW),
    (KEYBOARD, KBD_GUARD_OLD, KBD_GUARD_NEW),
]


def _read(path):
    with open(path, "rb") as f:
        raw = f.read().decode("utf-8")
    crlf = "\r\n" in raw
    return raw.replace("\r\n", "\n"), crlf


def _write(path, text, crlf):
    if crlf:
        text = text.replace("\n", "\r\n")
    with open(path, "wb") as f:
        f.write(text.encode("utf-8"))


def main(bruce):
    files = {}
    for rel, old, new in PATCHES:
        path = os.path.join(bruce, rel)
        if path not in files:
            files[path] = list(_read(path))
        text = files[path][0]
        if new in text:
            continue
        if text.count(old) != 1:
            sys.exit("patch_bruce: ancora nao encontrada em %s" % rel)
        files[path][0] = text.replace(old, new)
    for path, (text, crlf) in files.items():
        _write(path, text, crlf)
    print("patch_bruce: ok (Low RAM falso do BLE, BLE Spam sem deinit, joystick no teclado)")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
