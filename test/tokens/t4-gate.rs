#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct CipherBit {
    key_id: u64,
    bit: u8,
}

impl CipherBit {
    pub fn key_id(&self) -> u64 {
        self.key_id
    }

    pub fn bit(&self) -> u8 {
        self.bit
    }
}

pub fn encrypt(key_id: u64, plain: bool) -> CipherBit {
    let mask = (key_id & 1) as u8;
    let b = if plain { 1u8 } else { 0u8 };
    CipherBit {
        key_id,
        bit: b ^ mask,
    }
}

pub fn hom_xor(bk_id: u64, lhs: CipherBit, rhs: CipherBit) -> Option<CipherBit> {
    if lhs.key_id != bk_id || rhs.key_id != bk_id || lhs.bit > 1 || rhs.bit > 1 {
        None
    } else {
        let mask = (bk_id & 1) as u8;
        let plain = (lhs.bit ^ mask) ^ (rhs.bit ^ mask);
        Some(CipherBit {
            key_id: bk_id,
            bit: plain ^ mask,
        })
    }
}

pub fn decrypt(sk_id: u64, ct: CipherBit) -> Option<bool> {
    if ct.key_id != sk_id || ct.bit > 1 {
        None
    } else {
        let mask = (sk_id & 1) as u8;
        Some(((ct.bit ^ mask) & 1) == 1)
    }
}
