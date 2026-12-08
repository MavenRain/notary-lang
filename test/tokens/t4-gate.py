from dataclasses import dataclass
from typing import Optional

KEY_MAX = (1 << 64) - 1


@dataclass(frozen=True)
class CipherBit:
    key_id: int
    bit: int


def encrypt(key_id: int, plain: bool) -> Optional[CipherBit]:
    if not (0 <= key_id <= KEY_MAX):
        return None
    mask = key_id & 1
    return CipherBit(key_id=key_id, bit=(1 if plain else 0) ^ mask)


def hom_xor(bk_id: int, lhs: CipherBit, rhs: CipherBit) -> Optional[CipherBit]:
    if not (0 <= bk_id <= KEY_MAX):
        return None
    if lhs.key_id != bk_id or rhs.key_id != bk_id:
        return None
    if lhs.bit not in (0, 1) or rhs.bit not in (0, 1):
        return None
    mask = bk_id & 1
    plain = (lhs.bit ^ mask) ^ (rhs.bit ^ mask)
    return CipherBit(key_id=bk_id, bit=plain ^ mask)


def decrypt(sk_id: int, ct: CipherBit) -> Optional[bool]:
    if not (0 <= sk_id <= KEY_MAX) or ct.bit not in (0, 1):
        return None
    if ct.key_id != sk_id:
        return None
    return ((ct.bit ^ (sk_id & 1)) & 1) == 1
