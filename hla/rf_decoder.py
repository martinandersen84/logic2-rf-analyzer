# =============================================================================
# RF Decoder - High Level Analyzer for Saleae Logic 2
#
# Interpretation layer stacked on top of the "RF 24 bits + Sync (EV1527/PT2260)"
# analyzer: it takes the decoded frames and turns them into something readable
# at a glance:
#
#   - groups repeated frames of the same code into a "press" (repeat counter
#     that resets when the code changes or after a long pause)
#   - decodes which button is pressed using the remote structures in
#     rf_remotes.h from rf_library (4ch, 8ch, 6ch/iRF), or the K0-K3 button
#     bits of an EV1527 learning-code remote (20-bit chip ID + 4 buttons)
#   - includes the SYNC as part of the frame (it marks its start) and reports
#     the total frame time = SYNC + 24 pulses
#
# IMPORTANT: the underlying analyzer (LLA) must be configured with
# "Bit order" = "rf_library (first bit = LSB)", which is its default. With the
# other order the bytes do not match rf_remotes.h.
#
# Author: Martin Andersen - IDEAA Lab
# =============================================================================

from saleae.analyzers import HighLevelAnalyzer, AnalyzerFrame, ChoicesSetting, NumberSetting

# Buttons per rf_remotes.h (values are compared against the data byte/word)

# 4ch remote: Ch4.Dat (bits 16-23, Hi byte)
BTN_4CH = {
    0b00000011: 'D0',
    0b00001100: 'D1',
    0b00110000: 'D2',
    0b11000000: 'D3',
}

# 8ch remote: Ch8.Dat (bits 16-23, Hi byte), buttons 1-8
BTN_8CH = {
    0b00000011: 'button 1',
    0b00001100: 'button 2',
    0b00001111: 'button 3',
    0b00110000: 'button 4',
    0b00110011: 'button 5',
    0b00111100: 'button 6',
    0b00111111: 'button 7',
    0b11000000: 'button 8',
}

# 6ch remote / iRF mini remote: Dat12 = DatHi<<4 | DatLo (bits 12-23)
BTN_6CH = {
    0b000000000011: 'D0 (pause)',
    0b000000001100: 'D1 (play)',
    0b000000110000: 'D2 (next)',
    0b000011000000: 'D3 (prev)',
    0b001100000000: 'D4 (vol-)',
    0b110000000000: 'D5 (vol+)',
}

DEFAULT_GAP_MS = 200  # pause that ends a press when none is configured


def _to_int(value):
    # AddByte() fields from the LLA arrive as length-1 bytes; AddInteger as int
    if isinstance(value, (bytes, bytearray)):
        return int.from_bytes(value, 'big')
    return int(value)


def _format_time(seconds):
    # readable duration: us / ms / s depending on magnitude
    us = seconds * 1e6
    if us < 1000:
        return '{:.0f}us'.format(us)
    if us < 1e6:
        return '{:.2f}ms'.format(us / 1000.0)
    return '{:.3f}s'.format(seconds)


class RFDecoder(HighLevelAnalyzer):
    remote_type = ChoicesSetting(choices=('4 channel', '8 channel', '6 channel / iRF', 'EV1527 (learning)', 'raw'))
    gap_between_presses_ms = NumberSetting(min_value=0, max_value=10000)

    result_types = {
        'press': {
            'format': '{{data.summary}}'
        },
    }

    def __init__(self):
        self._prev_code = None
        self._prev_end = None
        self._count = 0
        self._sync_start = None  # start of the SYNC that opens the frame in progress
        self._sync_us = 0        # SYNC period in us

    def decode(self, frame):
        # the SYNC is part of the frame and marks its start: keep it so the press
        # begins there and so we can measure the total time
        if frame.type == 'sync':
            self._sync_start = frame.start_time
            self._sync_us = _to_int(frame.data.get('period_us', 0))
            return None

        # a frame discarded before completing invalidates the pending sync
        if frame.type == 'incomplete':
            self._sync_start = None
            return None

        if frame.type != 'frame':
            return None

        lo = _to_int(frame.data['lo'])
        mi = _to_int(frame.data['mi'])
        hi = _to_int(frame.data['hi'])
        code = (hi << 16) | (mi << 8) | lo

        # the frame spans from the SYNC (its start) to the last bit
        start = self._sync_start if self._sync_start is not None else frame.start_time
        end = frame.end_time
        duration_s = float(end - start)  # 24 pulses + sync

        # repeat counter: resets if the code changes or too much time passed since
        # the previous frame (a new button press)
        gap_s = (self.gap_between_presses_ms or DEFAULT_GAP_MS) / 1000.0
        is_new = (
            code != self._prev_code
            or self._prev_end is None
            or float(start - self._prev_end) > gap_s
        )
        self._count = 1 if is_new else self._count + 1
        self._prev_code = code
        self._prev_end = end
        self._sync_start = None  # consumed

        button, address = self._interpret(lo, mi, hi)

        duration_txt = _format_time(duration_s)
        summary = '0x{:06X}  {}  x{}  ({})'.format(code, button, self._count, duration_txt)

        return AnalyzerFrame('press', start, end, {
            'summary': summary,
            'code': '0x{:06X}'.format(code),
            'address': address,
            'button': button,
            'count': self._count,
            'ternary': str(frame.data.get('ternary', '')),
            'duration': duration_txt,
            'duration_us': round(duration_s * 1e6),
            'sync_us': self._sync_us,
        })

    def _interpret(self, lo, mi, hi):
        """Returns (button, address) for the configured remote type."""
        if self.remote_type == '4 channel':
            address = '0x{:04X}'.format((mi << 8) | lo)  # Ch4.Addr, bits 0-15
            button = BTN_4CH.get(hi, 'dat 0x{:02X} ?'.format(hi))
        elif self.remote_type == '8 channel':
            address = '0x{:04X}'.format((mi << 8) | lo)  # Ch8.Addr, bits 0-15
            button = BTN_8CH.get(hi, 'dat 0x{:02X} ?'.format(hi))
        elif self.remote_type == '6 channel / iRF':
            address = '0x{:03X}'.format(((mi & 0x0F) << 8) | lo)  # bits 0-11
            dat12 = (hi << 4) | ((mi >> 4) & 0x0F)  # Ch6: DatHi<<4 | DatLo
            button = BTN_6CH.get(dat12, 'dat 0x{:03X} ?'.format(dat12))
        elif self.remote_type == 'EV1527 (learning)':
            address = '0x{:05X}'.format(((hi & 0x0F) << 16) | (mi << 8) | lo)  # 20-bit chip ID
            key = (hi >> 4) & 0x0F  # K0-K3 button bits
            names = ['K{}'.format(i) for i in range(4) if key & (1 << i)]
            button = '+'.join(names) if names else 'none'
        else:  # raw
            address = '0x{:04X}'.format((mi << 8) | lo)
            button = 'dat 0x{:02X} [{:08b}]'.format(hi, hi)
        return button, address
