pub const FoundationString = extern struct {
    data: [*c]const u8,
    length: usize,
    owned: u8,
};

pub const Packet = extern struct {
    bytes: [3]u8,
    flags: [2]bool,
    weight: f32,
};

extern fn sample_layout_make(seed: u8) callconv(.c) Packet;
pub fn makePacket(seed: u8) Packet {
    return sample_layout_make(seed);
}
