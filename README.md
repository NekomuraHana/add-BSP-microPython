# add-BSP-microPython

公式MicroPythonで直接サポートされていないNordic系モジュール／基板向けのBSPを追加していくリポジトリです。

## 方針

- MicroPython本体は `micropython/` submoduleとして追従
- nRF52系はMicroPython native nrf portを使用
- nRF91系は将来的にZephyr portを使用
- BSP固有ファイルは `boards/` 側で管理し、upstream MicroPythonを直接改変しない
- ローカルとGitHub Actionsで同じ `scripts/build.py` を使用

## 対応ターゲット

| ID | Module | SoC | Backend | Status |
| --- | --- | --- | --- | --- |
| `isp1807` | Insight SiP ISP1807-LR | nRF52840 | MicroPython nrf | Initial BSP |
| `hy0020` | FDK HY0020 / Akizuki AE-HY0020-DIP | nRF52832 | MicroPython nrf | Initial BSP |

## Build

```bash
git clone --recurse-submodules https://github.com/NekomuraHana/add-BSP-microPython.git
cd add-BSP-microPython
python3 scripts/build.py isp1807
```

既にclone済みの場合は:

```bash
git submodule update --init
python3 scripts/build.py isp1807
```

生成物はMicroPython側のbuild directoryに出力されます。

```text
micropython/ports/nrf/build-ISP1807_LR-s140/
├─ firmware.hex
├─ firmware.bin
└─ firmware.elf
```

## BLE raw advertising data

HY0020 / ISP1807 の `ubluepy.Scanner.scan(timeout_ms)` が返す各 ScanEntry に
`getRawScanData()` を追加。SoftDevice から受信した広告ペイロードを AD Length / Type / Value を含む未加工の `bytes` として返します。`getScanData()` は従来どおりです。無線 PDU ヘッダや CRC は含みません。
実機確認: `tests/common/ble_raw_scan_data.py`。
