fn shift_even(fn_idx: u64, sn: u64) -> (u64, u64) {
    if (fn_idx & 1) == 0 && fn_idx != 0 {
        shift_even(fn_idx >> 1, sn >> 1)
    } else {
        (fn_idx, sn)
    }
}

fn hash_leaf(hash: fn(&[u8]) -> [u8; 32], leaf: &[u8; 4]) -> [u8; 32] {
    let buf = [0x00, leaf[0], leaf[1], leaf[2], leaf[3]];
    hash(&buf)
}

fn hash_node(hash: fn(&[u8]) -> [u8; 32], left: &[u8; 32], right: &[u8; 32]) -> [u8; 32] {
    let mut buf = [0u8; 65];
    buf[0] = 0x01;
    buf[1..33].copy_from_slice(left);
    buf[33..65].copy_from_slice(right);
    hash(&buf)
}

pub fn verify_inclusion(
    hash: fn(&[u8]) -> [u8; 32],
    root: &[u8; 32],
    index: u64,
    tree_size: u64,
    path: &[[u8; 32]],
    leaf: &[u8; 4],
) -> bool {
    if tree_size == 0 || index >= tree_size {
        false
    } else {
        let init = (hash_leaf(hash, leaf), index, tree_size - 1);
        path.iter()
            .try_fold(init, |(acc, fn_idx, sn), sib| {
                if sn == 0 {
                    None
                } else if (fn_idx & 1) == 1 || fn_idx == sn {
                    let next_acc = hash_node(hash, sib, &acc);
                    let (f2, s2) = shift_even(fn_idx, sn);
                    Some((next_acc, f2 >> 1, s2 >> 1))
                } else {
                    let next_acc = hash_node(hash, &acc, sib);
                    Some((next_acc, fn_idx >> 1, sn >> 1))
                }
            })
            .is_some_and(|(acc, _, sn)| sn == 0 && acc == *root)
    }
}
