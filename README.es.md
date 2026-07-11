# Analizador RF para Saleae Logic 2

Analizador personalizado (Low Level Analyzer en C++) para **Saleae Logic 2** que decodifica
señales RF de mandos a distancia con encoders tipo **EV1527 / PT2260 / PT2262 / PT2240B**:
tramas de **24 bits + 1 sync**, igual que la libreria [rf_library](https://github.com/ideaalab/rf_library) de IDEAA Lab.

*Read it in English: [README.md](README.md)*

## Por que un LLA (C++) y no un HLA (Python)

Logic 2 permite dos tipos de analizadores propios:

| | LLA (C++, Analyzer SDK) | HLA (Python) |
|---|---|---|
| Lee la señal cruda del canal | ✅ | ❌ (solo consume frames de otro analizador) |
| Markers sobre la onda (0/1/S) | ✅ | ❌ |
| Burbujas propias + tabla de datos | ✅ | ✅ |
| Simulacion de señal (modo demo) | ✅ | ❌ |

Un HLA **no puede** leer muestras crudas, necesita si o si otro analizador debajo, y no existe
ninguno de serie que entienda pulsos RF. Por eso la unica opcion (y la mas flexible) es el LLA.
Ademas este analizador emite **FrameV2**, asi que en el futuro se le puede apilar un HLA en Python encima si se quiere.

## Que muestra

- **Markers sobre la onda**: `0` / `1` en cada pulso de dato, y flecha de inicio (`Start`) en cada SYNC.
- **Burbujas**: una por SYNC y una por cada byte (`Lo`, `Mi`, `Hi`) con su valor y su binario.
  Los 3 bytes se ven de forma independiente, igual que `rfBuffer.Bytes.Lo/Mi/Hi` en la libreria.
- **Tabla de datos (FrameV2)**:
  - `trama`: una fila por trama completa con `lo`, `mi`, `hi`, `addr` (Mi:Lo, 16 bits), `dat` (Hi, 8 bits)
    y `trinario` (12 simbolos `0`/`1`/`F` estilo PT2262, `F` = pin flotando).
  - `byte`: una fila por byte.
  - `bit`: una fila por bit con su indice (0-23) y valor (desactivable en los ajustes).
  - `sync`: una fila por sync con su periodo en µS.
- **Exportar**: CSV con `Tiempo, Lo, Mi, Hi, Addr, Dat` por trama.

## Ajustes del analizador

- **RF**: canal donde esta conectada la salida de datos del receptor RF.
- **Pulso minimo (uS)**: periodo minimo de un pulso valido (default 300, igual que `MIN_PULSE` de rf_library).
  Pulsos mas cortos se descartan como ruido y reinician la trama en curso.
- **Orden de bits**:
  - `rf_library (primer bit = LSB)` *(default)*: los bytes coinciden con `rfBuffer.Bytes.Lo/Mi/Hi` del PIC.
  - `Orden de aire (primer bit = MSB)`: util para comparar con rc-switch, Flipper Zero, etc.
- **Bits en la tabla**: activa/desactiva las filas por bit en la tabla de datos.

## Como funciona la decodificacion

Mismas reglas que `DataFrameComplete()` V2 de rf_library (sync al **inicio** de la trama):

1. Cada bit es un pulso (parte alta + baja). Se clasifica por el duty:
   - **SYNC**: `periodo/64 < duty < periodo/16` y `periodo >= 8 × pulso minimo`
   - **CERO**: `duty < periodo/2` (~25%)
   - **UNO**: `duty >= periodo/2` (~75%)
2. Un SYNC valido arranca la trama; los siguientes 24 bits la completan.
3. Pulsos con periodo menor al minimo son ruido: se descarta la trama en curso.
4. Los pulsos sin un SYNC previo se ignoran (en mandos con sync al final, tipo PT2260,
   se pierde solo la primera trama de la rafaga, igual que con la libreria).

## Compilar

Requiere Visual Studio 2019+ (el CMake incluido en VS alcanza):

```
cmake -B build -G "Visual Studio 16 2019" -A x64
cmake --build build --config Release
```

El resultado queda en `build/Release/RFAnalyzer.dll`.

## Instalar en Logic 2

1. Abrir Logic 2 → **Edit → Settings** (o `Ctrl+,`).
2. En **Custom Low Level Analyzers**, seleccionar la carpeta que contiene `RFAnalyzer.dll`
   (por ejemplo `build/Release`).
3. Reiniciar Logic 2.
4. Agregar el analizador **"RF 24 bits + Sync (EV1527/PT2260)"** y elegir el canal.

Sin hardware se puede probar en modo demo: Logic 2 usa el simulador integrado del analizador,
que genera rafagas con el codigo `Lo=0x12, Mi=0x34, Hi=0x56` y los tiempos reales de `rf_tx.c`.

## Tests

El analizador tiene tests automaticos contra el test harness oficial del SDK
(sin necesidad de Logic ni hardware): generan la señal con los tiempos reales de `rf_tx.c`
y verifican bytes decodificados, markers, orden de bits y rechazo de ruido.

```
cmake -B build -G "Visual Studio 16 2019" -A x64 -DRF_BUILD_TESTS=ON
cmake --build build --config Release --target RFAnalyzerTest
build\Release\RFAnalyzerTest.exe
```

> Nota: `AnalyzerSDK/` es un clon de [saleae/AnalyzerSDK](https://github.com/saleae/AnalyzerSDK)
> con un parche minimo en `testlib/SettingsStubs.cpp` (`#include <stdexcept>` que falta upstream).

## Estructura

```
CMakeLists.txt                  build del DLL y de los tests
src/RFAnalyzer.*                maquina de estados de decodificacion
src/RFAnalyzerSettings.*        ajustes (canal, pulso minimo, orden de bits, bits en tabla)
src/RFAnalyzerResults.*         burbujas, tabla y export CSV
src/RFSimulationDataGenerator.* señal simulada para el modo demo
tests/                          tests con el harness del SDK
docs/PROTOCOLO.md               detalle del protocolo investigado
AnalyzerSDK/                    SDK oficial de Saleae (vendored)
```
