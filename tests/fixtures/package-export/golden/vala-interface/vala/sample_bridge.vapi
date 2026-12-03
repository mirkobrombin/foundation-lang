[CCode (cheader_filename = "sample_bridge-vala.h")]
namespace Sample.Bridge {
    [CCode (cname = "sample_bridge_vala_callback0", has_target = false)]
    public delegate int32 Callback0 (int32 arg0);
    [CCode (cname = "sample_bridge_Point", has_type_id = false, has_copy_function = false, has_destroy_function = false)]
    public struct Point {
        [CCode (cname = "X")]
        public int32 x;
        [CCode (cname = "Y")]
        public int32 y;
        [CCode (cname = "Ready")]
        public bool ready;
    }
    [CCode (cname = "sample_bridge_add_vala")]
    public int32 add (int32 left, int32 right);
    [CCode (cname = "sample_bridge_apply_vala")]
    public int32 apply (Callback0 callback, int32 value);
    [CCode (cname = "sample_bridge_count_vala")]
    public void count (ref int32 value);
    [CCode (cname = "sample_bridge_greeting_vala")]
    public string greeting (string name);
    [CCode (cname = "sample_bridge_label_vala")]
    public string label ();
    [CCode (cname = "sample_bridge_length_vala")]
    public uint64 length (string name);
    [CCode (cname = "sample_bridge_make_point_vala")]
    public Point make_point (int32 x, int32 y);
    [CCode (cname = "sample_bridge_move_vala")]
    public void move (ref Point point, int32 delta);
    [CCode (cname = "sample_bridge_raise_vala")]
    public bool raise (ref bool flag);
    [CCode (cname = "sample_bridge_shout_vala")]
    public void shout (ref string name);
    [CCode (cname = "sample_bridge_sum_vala")]
    public int32 sum (Point point);
}
