[CCode (cheader_filename = "sample_layout-vala.h")]
namespace Sample.Layout {
    [CCode (cname = "sample_layout_Packet", has_type_id = false, has_copy_function = false, has_destroy_function = false)]
    public struct Packet {
        [CCode (cname = "Bytes")]
        public uint8 bytes[3];
        [CCode (cname = "Flags")]
        public bool flags[2];
        [CCode (cname = "Weight")]
        public float weight;
    }
    [CCode (cname = "sample_layout_make_vala")]
    public Packet make_packet (uint8 seed);
}
