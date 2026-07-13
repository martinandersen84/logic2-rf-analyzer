# =============================================================================
# RF Pulsaciones - High Level Analyzer para Saleae Logic 2
#
# Capa de interpretacion que se apila sobre el analizador "RF 24 bits + Sync
# (EV1527/PT2260)": toma sus tramas decodificadas y las convierte en algo
# legible de un vistazo:
#
#   - agrupa las tramas repetidas de un mismo codigo en una "pulsacion"
#     (contador de repeticiones que se reinicia al cambiar el codigo o al
#     haber una pausa larga)
#   - decodifica que boton esta pulsado segun las estructuras de mandos de
#     rf_remotes.h de rf_library (4ch, 8ch, 6ch/iRF)
#   - incluye el SYNC como parte de la trama (marca su inicio) y reporta el
#     tiempo total de la trama = SYNC + 24 pulsos
#
# IMPORTANTE: el analizador de abajo (LLA) tiene que estar configurado con
# "Orden de bits" = "rf_library (primer bit = LSB)", que es su valor por
# defecto. Con el otro orden los bytes no coinciden con rf_remotes.h.
#
# Autor: Martin Andersen - IDEAA Lab
# =============================================================================

from saleae.analyzers import HighLevelAnalyzer, AnalyzerFrame, ChoicesSetting, NumberSetting

# Botones segun rf_remotes.h (los valores se comparan contra el byte/word de datos)

# mando de 4ch: Ch4.Dat (bits 16-23, byte Hi)
BTN_4CH = {
    0b00000011: 'D0',
    0b00001100: 'D1',
    0b00110000: 'D2',
    0b11000000: 'D3',
}

# mando de 8ch: Ch8.Dat (bits 16-23, byte Hi), botones 1-8
BTN_8CH = {
    0b00000011: 'boton 1',
    0b00001100: 'boton 2',
    0b00001111: 'boton 3',
    0b00110000: 'boton 4',
    0b00110011: 'boton 5',
    0b00111100: 'boton 6',
    0b00111111: 'boton 7',
    0b11000000: 'boton 8',
}

# mando de 6ch / mini mando iRF: Dat12 = DatHi<<4 | DatLo (bits 12-23)
BTN_6CH = {
    0b000000000011: 'D0 (pause)',
    0b000000001100: 'D1 (play)',
    0b000000110000: 'D2 (next)',
    0b000011000000: 'D3 (prev)',
    0b001100000000: 'D4 (vol-)',
    0b110000000000: 'D5 (vol+)',
}

SEPARACION_DEFAULT_MS = 200  # pausa que corta una pulsacion si no se configura otra


def _entero(valor):
    # los campos AddByte() del LLA llegan como bytes de largo 1; AddInteger como int
    if isinstance(valor, (bytes, bytearray)):
        return int.from_bytes(valor, 'big')
    return int(valor)


def _formato_tiempo(segundos):
    # duracion legible: us / ms / s segun la magnitud
    us = segundos * 1e6
    if us < 1000:
        return '{:.0f}us'.format(us)
    if us < 1e6:
        return '{:.2f}ms'.format(us / 1000.0)
    return '{:.3f}s'.format(segundos)


class RFPulsaciones(HighLevelAnalyzer):
    tipo_de_mando = ChoicesSetting(choices=('4 canales', '8 canales', '6 canales / iRF', 'crudo'))
    separacion_pulsaciones_ms = NumberSetting(min_value=0, max_value=10000)

    result_types = {
        'pulsacion': {
            'format': '{{data.resumen}}'
        },
    }

    def __init__(self):
        self._codigo_previo = None
        self._fin_previo = None
        self._veces = 0
        self._inicio_sync = None  # inicio del SYNC que abre la trama en curso
        self._sync_us = 0         # periodo del SYNC en uS

    def decode(self, frame):
        # el SYNC forma parte de la trama y marca su inicio: lo guardamos para que
        # la pulsacion arranque ahi y para poder medir el tiempo total
        if frame.type == 'sync':
            self._inicio_sync = frame.start_time
            self._sync_us = _entero(frame.data.get('periodo_us', 0))
            return None

        # una trama que se descarto sin completar invalida el sync pendiente
        if frame.type == 'incompleta':
            self._inicio_sync = None
            return None

        if frame.type != 'trama':
            return None

        lo = _entero(frame.data['lo'])
        mi = _entero(frame.data['mi'])
        hi = _entero(frame.data['hi'])
        codigo = (hi << 16) | (mi << 8) | lo

        # la trama va desde el SYNC (su inicio) hasta el ultimo bit
        inicio = self._inicio_sync if self._inicio_sync is not None else frame.start_time
        fin = frame.end_time
        duracion_s = float(fin - inicio)  # 24 pulsos + sync

        # contador de repeticiones: se reinicia si cambia el codigo o si paso
        # demasiado tiempo desde la trama anterior (nueva pulsacion del boton)
        separacion_s = (self.separacion_pulsaciones_ms or SEPARACION_DEFAULT_MS) / 1000.0
        es_nueva = (
            codigo != self._codigo_previo
            or self._fin_previo is None
            or float(inicio - self._fin_previo) > separacion_s
        )
        self._veces = 1 if es_nueva else self._veces + 1
        self._codigo_previo = codigo
        self._fin_previo = fin
        self._inicio_sync = None  # ya consumido

        boton, direccion = self._interpretar(lo, mi, hi)

        duracion_txt = _formato_tiempo(duracion_s)
        resumen = '0x{:06X}  {}  x{}  ({})'.format(codigo, boton, self._veces, duracion_txt)

        return AnalyzerFrame('pulsacion', inicio, fin, {
            'resumen': resumen,
            'codigo': '0x{:06X}'.format(codigo),
            'direccion': direccion,
            'boton': boton,
            'veces': self._veces,
            'trinario': str(frame.data.get('trinario', '')),
            'duracion': duracion_txt,
            'duracion_us': round(duracion_s * 1e6),
            'sync_us': self._sync_us,
        })

    def _interpretar(self, lo, mi, hi):
        """Devuelve (boton, direccion) segun el tipo de mando configurado."""
        if self.tipo_de_mando == '4 canales':
            direccion = '0x{:04X}'.format((mi << 8) | lo)  # Ch4.Addr, bits 0-15
            boton = BTN_4CH.get(hi, 'dat 0x{:02X} ?'.format(hi))
        elif self.tipo_de_mando == '8 canales':
            direccion = '0x{:04X}'.format((mi << 8) | lo)  # Ch8.Addr, bits 0-15
            boton = BTN_8CH.get(hi, 'dat 0x{:02X} ?'.format(hi))
        elif self.tipo_de_mando == '6 canales / iRF':
            direccion = '0x{:03X}'.format(((mi & 0x0F) << 8) | lo)  # bits 0-11
            dat12 = (hi << 4) | ((mi >> 4) & 0x0F)  # Ch6: DatHi<<4 | DatLo
            boton = BTN_6CH.get(dat12, 'dat 0x{:03X} ?'.format(dat12))
        else:  # crudo
            direccion = '0x{:04X}'.format((mi << 8) | lo)
            boton = 'dat 0x{:02X} [{:08b}]'.format(hi, hi)
        return boton, direccion
