pub const BN254_R: [u64; 4] = [
    0x43e1_f593_f000_0001,
    0x2833_e848_79b9_7091,
    0xb850_45b6_8181_585d,
    0x3064_4e72_e131_a029,
];

pub fn in_field(x: &[u64; 4]) -> bool {
    x.iter()
        .rev()
        .zip(BN254_R.iter().rev())
        .find(|(a, b)| a != b)
        .is_some_and(|(a, b)| a < b)
}

pub fn prove_sq(
    mul_mod: fn(&[u64; 4], &[u64; 4]) -> [u64; 4],
    commit: fn(&[u64; 4]) -> [u8; 32],
    pub_val: &[u64; 4],
    wit: &[u64; 4],
) -> Option<[u8; 32]> {
    if in_field(pub_val) && in_field(wit) && mul_mod(wit, wit) == *pub_val {
        Some(commit(pub_val))
    } else {
        None
    }
}

pub fn verify_sq(
    commit: fn(&[u64; 4]) -> [u8; 32],
    pub_val: &[u64; 4],
    proof: &[u8; 32],
) -> bool {
    in_field(pub_val) && commit(pub_val) == *proof
}
