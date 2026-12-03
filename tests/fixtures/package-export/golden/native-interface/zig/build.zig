const std = @import("std");

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const module = b.addModule("sample_native", .{
        .root_source_file = b.path("src/root.zig"),
        .target = target,
    });
    module.addObjectFile(b.path("native/lib/libsample_native.a"));
    module.link_libc = true;
    module.linkSystemLibrary("m", .{ .use_pkg_config = .no });
}
