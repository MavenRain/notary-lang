from typing import Optional

U64_MAX = (1 << 64) - 1


def safe_add_div(a: int, b: int, c: int) -> Optional[int]:
    if not (0 <= a <= U64_MAX and 0 <= b <= U64_MAX and 0 <= c <= U64_MAX):
        return None
    total = a + b
    if total > U64_MAX:
        return None
    if c == 0:
        return None
    return total // c
