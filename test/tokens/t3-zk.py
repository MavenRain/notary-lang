import hashlib
from typing import Optional

BN254_R = 0x30644E72E131A029B85045B68181585D2833E84879B9709143E1F593F0000001


def in_field(x: int) -> bool:
    return 0 <= x < BN254_R


def sq_rel(pub: int, wit: int) -> bool:
    if not (in_field(pub) and in_field(wit)):
        return False
    return (wit * wit) % BN254_R == pub


def prove_sq(pub: int, wit: int) -> Optional[bytes]:
    if not sq_rel(pub, wit):
        return None
    msg = b"sqRel:" + pub.to_bytes(32, "big")
    return hashlib.sha256(msg).digest()


def verify_sq(pub: int, proof: bytes) -> bool:
    if not in_field(pub) or len(proof) != 32:
        return False
    expected = hashlib.sha256(b"sqRel:" + pub.to_bytes(32, "big")).digest()
    return proof == expected
