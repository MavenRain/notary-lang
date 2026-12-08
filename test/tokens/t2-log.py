import hashlib
from typing import Sequence


def hash_leaf(leaf: bytes) -> bytes:
    return hashlib.sha256(b"\x00" + leaf).digest()


def hash_node(left: bytes, right: bytes) -> bytes:
    return hashlib.sha256(b"\x01" + left + right).digest()


def verify_inclusion(
    root: bytes,
    index: int,
    tree_size: int,
    path: Sequence[bytes],
    leaf: bytes,
) -> bool:
    if len(root) != 32 or len(leaf) != 4:
        return False
    if tree_size <= 0 or index < 0 or index >= tree_size:
        return False
    fn = index
    sn = tree_size - 1
    r = hash_leaf(leaf)
    for sib in path:
        if len(sib) != 32 or sn == 0:
            return False
        if (fn & 1) == 1 or fn == sn:
            r = hash_node(sib, r)
            while (fn & 1) == 0 and fn != 0:
                fn >>= 1
                sn >>= 1
        else:
            r = hash_node(r, sib)
        fn >>= 1
        sn >>= 1
    return sn == 0 and r == root
