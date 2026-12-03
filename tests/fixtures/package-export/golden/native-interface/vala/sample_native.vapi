[CCode (cheader_filename = "sample_native-vala.h")]
namespace Sample.Native {
    [CCode (cname = "sample_native_vala_callback0", has_target = false)]
    public delegate int32 Callback0 ([CCode (type = "const sample_native_NativeContext *")] NativeContext* arg0);
    [CCode (cname = "sample_native_vala_callback1", has_target = false)]
    public delegate int32 Callback1 ([CCode (type = "const sample_native_NativeScale *")] NativeScale* arg0);
    [CCode (cname = "sample_native_vala_callback2", has_target = false)]
    public delegate int32 Callback2 (int32 arg0);
    [CCode (cname = "sample_native_NativeContext", has_type_id = false, has_copy_function = false, has_destroy_function = false)]
    public struct NativeContext {
        [CCode (cname = "Value")]
        public int32 value;
    }
    [CCode (cname = "sample_native_NativeScale", has_type_id = false, has_copy_function = false, has_destroy_function = false)]
    public struct NativeScale {
        [CCode (cname = "Factor")]
        public int32 factor;
    }
    [CCode (cname = "sample_native_NativePoint", has_type_id = false, has_copy_function = false, has_destroy_function = false)]
    public struct NativePoint {
        [CCode (cname = "Context")]
        public NativeContext context;
        [CCode (cname = "X")]
        public int32 x;
        [CCode (cname = "Y")]
        public int32 y;
        [CCode (cname = "Ready")]
        public bool ready;
        [CCode (cname = "Transform")]
        public Callback2 transform;
        [CCode (cname = "Measure")]
        public Callback0 measure;
        [CCode (cname = "Scale")]
        public Callback1 scale;
    }
    [CCode (cname = "sample_apply_vala")]
    public int32 foundation_apply (int32 value);
    [CCode (cname = "sample_callback_vala")]
    public int32 foundation_callback (int32 value);
    [CCode (cname = "sample_increment_vala")]
    public int32 foundation_increment (int32 value);
    [CCode (cname = "sample_invoke_vala")]
    public int32 foundation_invoke (Callback2 callback, int32 value);
    [CCode (cname = "sample_round_trip_vala")]
    public int32 foundation_round_trip (int32 value);
    [CCode (cname = "sample_shift_vala")]
    public void foundation_shift (NativePoint* point, NativePoint* shifted, int32 delta);
    [CCode (cname = "sample_sine_vala")]
    public double foundation_sine (double value);
}
