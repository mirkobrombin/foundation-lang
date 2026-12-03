#[repr(C)]
#[derive(Clone, Copy)]
pub struct FoundationString {
    pub data: *const u8,
    pub length: usize,
    pub owned: u8,
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Packet {
    pub bytes: [u8; 3],
    pub flags: [bool; 2],
    pub weight: f32,
}

#[link(name = "sample_layout", kind = "static")]
unsafe extern "C" {
    #[link_name = "sample_layout_make"]
    fn ffi_0(seed: u8) -> Packet;
}

pub fn make_packet(seed: u8) -> Packet {
    unsafe { ffi_0(seed) }
}
