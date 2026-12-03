fn main() {
    println!("cargo:rerun-if-changed=native");
    println!("cargo:rustc-link-search=native={}/native/lib", env!("CARGO_MANIFEST_DIR"));
    println!("cargo:rustc-link-lib=static=sample_native");
    println!("cargo:rustc-link-lib=m");
}
