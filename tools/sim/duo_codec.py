# SPDX-License-Identifier: Apache-2.0
"""Single-owner bridge to the Host-only Snap & Jump snapshot and native view functions."""

import base64
import binascii
import ctypes
import zlib


_SIZES = (63, 62, 72, 82, 92)  # SJ v3/v4 keep the per-roster sizes of grassland v1/v2.
_ENCODED = {4 * ((size + 4 + 2) // 3) for size in _SIZES}


def _decode(packet):
    if isinstance(packet, bytes):
        return _checked_body(packet)
    if not isinstance(packet, str) or len(packet) not in _ENCODED:
        raise ValueError("Invalid snapshot length")
    try:
        data = base64.b64decode(packet, validate=True)
    except (ValueError, binascii.Error) as exc:
        raise ValueError("Invalid snapshot encoding") from exc
    if len(data) - 4 not in _SIZES or base64.b64encode(data).decode("ascii") != packet:
        raise ValueError("Noncanonical snapshot")
    return _checked_body(data)


def _checked_body(data):
    if len(data) - 4 not in _SIZES:
        raise ValueError("Invalid snapshot size")
    body = data[:-4]
    if zlib.crc32(body) != int.from_bytes(data[-4:], "little"):
        raise ValueError("Snapshot checksum mismatch")
    return body


class Codec:
    """Bind one live GenericHostRuntime. Use on its simulation thread only, before close()."""

    def __init__(self, runtime):
        self.runtime = runtime
        api = runtime.api
        self.width, self.height = runtime.descriptor.width, runtime.descriptor.height
        self._buffer = ctypes.create_string_buffer(max(_SIZES))
        self._pixels = (ctypes.c_uint16 * (self.width * self.height))()
        api.sj_snapshot_size_v1.argtypes = []
        api.sj_snapshot_size_v1.restype = ctypes.c_int
        api.sj_duo_pack_v1.argtypes = [ctypes.POINTER(ctypes.c_char), ctypes.c_size_t]
        api.sj_duo_load_v1.argtypes = [ctypes.c_char_p, ctypes.c_size_t]
        api.sj_duo_smooth_v1.argtypes = [
            ctypes.c_char_p,
            ctypes.c_size_t,
            ctypes.c_double,
            ctypes.POINTER(ctypes.c_uint16),
            ctypes.c_size_t,
        ]
        for func in (api.sj_duo_pack_v1, api.sj_duo_load_v1, api.sj_duo_smooth_v1):
            func.restype = ctypes.c_int

    def _api(self):
        if not self.runtime.context:
            raise RuntimeError("Snapshot runtime has been closed")
        return self.runtime.api

    def pack(self) -> str:
        return base64.b64encode(self.pack_bytes()).decode("ascii")

    def pack_bytes(self) -> bytes:
        api = self._api()
        size = api.sj_snapshot_size_v1()
        if size not in _SIZES or api.sj_duo_pack_v1(self._buffer, size):
            raise RuntimeError("Cannot export a snapshot for the current roster")
        body = self._buffer[:size]
        return body + zlib.crc32(body).to_bytes(4, "little")

    def load(self, packet: str | bytes) -> None:
        data = _decode(packet)
        if self._api().sj_duo_load_v1(data, len(data)):
            raise ValueError("Invalid native snapshot or wrong roster")

    def smooth(self, previous: str | bytes, alpha: float) -> tuple[bytes, int, int]:
        data = _decode(previous)
        if self._api().sj_duo_smooth_v1(data, len(data), alpha, self._pixels, len(self._pixels)):
            raise ValueError("Invalid snapshot or interpolation factor")
        return bytes(self._pixels), self.width, self.height
