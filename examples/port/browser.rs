include!("notes.rs");

use std::cell::RefCell;

thread_local! {
    static INPUT: RefCell<[u8; 16384]> = const { RefCell::new([0; 16384]) };
    static OUTPUT: RefCell<String> = const { RefCell::new(String::new()) };
}

#[no_mangle]
pub extern "C" fn input() -> *mut u8 {
    INPUT.with(|buffer| buffer.borrow_mut().as_mut_ptr())
}

#[no_mangle]
pub extern "C" fn render(size: usize) -> *const u8 {
    INPUT.with(|buffer| {
        let bytes = buffer.borrow();
        let mut notes = Vec::new();
        let mut output = String::new();
        for line in std::str::from_utf8(&bytes[..size]).unwrap().split('\n') {
            output = command(&mut notes, line);
        }
        OUTPUT.with(|result| {
            result.replace(output);
            result.borrow().as_ptr()
        })
    })
}

#[no_mangle]
pub extern "C" fn length() -> usize {
    OUTPUT.with(|result| result.borrow().len())
}
