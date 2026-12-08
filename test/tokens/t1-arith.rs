pub fn safe_add_div(a: u64, b: u64, c: u64) -> Option<u64> {
    a.checked_add(b)
        .and_then(|sum| if c == 0 { None } else { sum.checked_div(c) })
}
