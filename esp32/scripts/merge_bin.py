# Gera .pio/build/<env>/merged.bin (bootloader + tabela de particoes +
# otadata + firmware) para o simulador Wokwi. A imagem unica e necessaria
# para que o simulador use a tabela de particoes OTA do projeto
# (partitions_ota.csv) em vez da tabela padrao.
Import("env")

import subprocess


def merge_bin(source, target, env):
    build_dir = env.subst("$BUILD_DIR")
    output = build_dir + "/merged.bin"
    app = env.subst("$BUILD_DIR/${PROGNAME}.bin")
    app_offset = env.subst("$ESP32_APP_OFFSET") or "0x10000"

    images = []
    for offset, path in env.get("FLASH_EXTRA_IMAGES", []):
        images += [offset, env.subst(path)]
    images += [app_offset, app]

    esptool = env.subst("$OBJCOPY")
    base = [esptool, "--chip", env.BoardConfig().get("build.mcu", "esp32")]

    # esptool v5 usa "merge-bin"; versoes antigas usam "merge_bin".
    for command in ("merge-bin", "merge_bin"):
        result = subprocess.run(
            base + [command, "-o", output, "--flash-size", "4MB"] + images,
            capture_output=True,
            text=True,
        )
        if result.returncode == 0:
            print("Wokwi: imagem unica gerada em " + output)
            return
    print(result.stdout + result.stderr)
    raise Exception("Falha ao gerar merged.bin para o Wokwi")


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", merge_bin)
