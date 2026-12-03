const std = @import("std");

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const module = b.addModule("sample_layout", .{
        .root_source_file = b.path("src/root.zig"),
        .target = target,
    });
    module.addObjectFile(b.path("native/lib/libsample_layout.a"));
    module.link_libc = true;
}
