# Protocolo RF: 24 bits + 1 sync (EV1527 / PT2260 / PT2262 / PT2240B)

Resumen de la investigacion sobre la codificacion usada por los mandos a distancia
"chinos" de codigo fijo y learning code, y como la decodifica la libreria
[rf_library](https://github.com/ideaalab/rf_library) de IDEAA Lab. Este analizador
replica exactamente esas reglas.

## La trama

Una trama completa son **24 bits de datos + 1 pulso de sincronismo**. Los mandos
transmiten la trama repetida en rafagas mientras el boton este pulsado.

Cada simbolo es **un pulso** (parte alta seguida de parte baja) y se distingue por su duty cycle:

| Simbolo | Forma | Duty |
|---|---|---|
| CERO | `‾__ ` corto alto, largo bajo | ~25% |
| UNO | `‾‾_` largo alto, corto bajo | ~75% |
| SYNC | `‾___________` corto alto, muy largo bajo | ~3.125% (1/32) |

### Tiempos segun encoder (de rf_tx.c)

Con α = periodo base del oscilador del encoder:

| Encoder | Pulso corto | Pulso largo | Sync (parte baja) |
|---|---|---|---|
| PT2262 / PT2264 | 4α | 12α | 124α |
| PT2240B | 32α | 96α | 992α |
| PT2260 | 128α | 348α | 3968α |

Valores concretos que usa `rf_tx.c` actualmente (los que emite el emisor de IDEAA Lab
y los que genera el simulador de este analizador):

- pulso corto = **382 µS**
- pulso largo = **1149 µS**
- sync bajo = **11904 µS**
- → periodo de bit ≈ 1531 µS, periodo de sync ≈ 12286 µS ≈ **8× el periodo de bit**

## Reglas de decodificacion (rf_library, version V2)

De `DataFrameComplete()` en `rf_rx.c`:

- Se descartan pulsos con periodo < `MIN_PULSE` (300 µS) → ruido, reinicia la trama.
- **SYNC**: `periodo/64 < duty < periodo/16`. Ademas el sync dura al menos 8 periodos de bit.
- **CERO**: `duty < periodo/2`.
- **UNO**: `duty >= periodo/2`.
- El SYNC marca el **inicio** de la trama (V2). Los mandos learning code (EV1527) mandan
  el sync antes de los datos; en los de codigo fijo (PT2260) que lo mandan al final,
  simplemente se pierde la primera trama de la rafaga.

## Orden de los bits (importante)

`rf_rx.c` mete cada bit recibido con `shift_right(&rfBuffer, 3, bit)`: el bit entra por el
MSB del buffer de 3 bytes y se va corriendo a la derecha. Tras 24 bits, **el primer bit
recibido queda en el bit 0** (LSB del byte `Lo`).

Es decir, el bit *i* recibido = bit *i* del valor de 24 bits:

```
bits recibidos:   b0 b1 b2 ... b23
rfRemote.Bytes.Lo = b7..b0     (bits 0-7)
rfRemote.Bytes.Mi = b15..b8    (bits 8-15)
rfRemote.Bytes.Hi = b23..b16   (bits 16-23)
rfRemote.Gen.Addr = Mi:Lo      (bits 0-15)
rfRemote.Gen.Dat  = Hi         (bits 16-23)
```

El analizador usa esta convencion por defecto ("rf_library, primer bit = LSB") para que
los bytes coincidan con lo que ve el firmware del PIC. Otras herramientas (rc-switch,
Flipper Zero) muestran el primer bit como MSB; para comparar con ellas esta el ajuste
"Orden de aire (primer bit = MSB)".

## Codificacion trinaria (mandos de codigo fijo)

En los PT2260/PT2262 cada pin de direccion/dato es un "trit" que se transmite como
**pareja de bits** (en orden de recepcion):

| Pin | Pareja |
|---|---|
| a GND | `0 0` → simbolo `0` |
| a VDD | `1 1` → simbolo `1` |
| flotando | `0 1` → simbolo `F` |

La tabla de datos muestra la columna `trinario` con los 12 simbolos de cada trama
(`?` si aparece la pareja invalida `1 0`).

## Estructuras tipicas de mandos (de rf_remotes.h)

- **4ch / 8ch**: 16 bits de direccion (A0-A7) + 8 bits de datos (D3 D2 D1 D0, parejas).
- **6ch**: 12 bits de direccion + 12 bits de datos (D5..D0).
- **Especial**: 12 bits direccion + 4 bits tipo + 4 bits dato + 4 bits comando.
- **Sensor**: 12 bits direccion + 4 bits tipo + 8 bits valor.

En todos, la trama fisica es la misma (24 bits + sync); cambia solo la interpretacion,
por eso el analizador muestra los 3 bytes crudos y deja la interpretacion al usuario.
